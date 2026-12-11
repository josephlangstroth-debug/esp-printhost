# SPDX-License-Identifier: GPL-3.0-only
# Gate G2 (chelper replay, track P1) of stage 2 plan 1: the stage functions of host/tools/kc_gate.sh. Sourced by the dispatcher, never run.
# Contract 5.4 (G2 stage list, report line convention), 5.2 and 5.3 (kc_cmp, kc_replay, kc_noble), 6.3 (where jobs run) and amendments 24, 27,
# 29, 61, 62, 66, 69, 70, 71, 84, 88.
#
# The dispatcher owns the argument handling, --only/--force/--branch, GATE_PREFIX and the verdict line; this file defines stage_G2_build,
# stage_G2_replay, stage_G2_twin, stage_G2_lto and stage_G2_aarch64. The stages paths and old are T0's shared kc_stage_paths and kc_stage_old.
# Every stage prints table lines that end in [ok] or [FAIL: <criterion>]. Every compile, test, reference run, Python run and batch job is a
# cluster job; the laptop runs ssh, rsync, git, base64 (to hand a job script over as one quote-free word) and the text filters sed, awk,
# grep, wc and sha256sum over output that is already on it.
#
# Where the jobs run. The jogewindows jobs of jogelab-test.sh run inside an Alpine bwrap that has no /shared; the nodes jogelab-vm, beelink and
# macstudio run natively and see /shared as it is. So everything that reads or writes the references, the tapes of a stage or the twin shards
# (the replay jobs, the unit run with its W1 tests, the LTO twin) runs on jogelab-vm or beelink (x86-64, glibc) or macstudio (aarch64), and
# only the plain build and smoke job of stage 1 runs on jogewindows (musl). The comparisons run in the noble sandbox (kc_noble.sh), which
# binds /shared at the same path.
#
# A job script reaches kc_jt as one word: the script is base64-encoded (a run string may hold no single quote, amendment 54) and decoded
# in the job. The decoded scripts are in $LOG/g2/<job>.sh and, under --dry-run, printed.
#
# Cluster directories (all below /shared/home/hpc/ratos-esp/kc/work, names carry the job prefix GP so two runs never share them):
#   ${GP}g2-refs  the scenarios of kc_ref_all.sh but w1 (w1 is G0's own, or the hand-off): <id>/{t.tape.jsonl,m.jsonl,meta.json,...}
#   ${GP}g2-run   the stage 2 replays: <id>/m.jsonl (normalised in place by the compare job), <id>.digest, <id>.err; a64/ for stage 5
#   ${GP}g2-twin  the twin shards <kin>-<flips>-<seed>.{tape.jsonl,ref.m.jsonl,ref.digest,got.digest,err}, rep/ (replay output), a64/
#
# Job layout: stage 1 ${GP}g2-dict ${GP}g2-hexf ${GP}g2-build ${GP}g2-lto; stage 2 ${GP}ref-<id>-g2 (kc_ref_all.sh), ${GP}g2-units ${GP}g2-san
# ${GP}g2-cmp ${GP}g2-manifest (merged tree) or ${GP}g2-norm (hand-off); stage 3 ${GP}g2-twin-self ${GP}g2-twin-gen-<kin>-<flips>
# ${GP}g2-rep-<kin>-<flips> ${GP}g2-twin-cmp-<kin>-<flips>; stage 4 ${GP}g2-lto (rerun); stage 5 ${GP}g2-a64-tapes ${GP}g2-a64-<kin>-<flips>.
#
# Test knobs (honoured only with KC_GATE_TEST=1): KC_G2_MIN_SCENARIOS=<n> (with --branch) replaces the 20 M-class scenarios the replay stage needs;
# KC_G2_REUSE_REFS=1 reuses the references an earlier run with the same prefix left in ${GP}g2-refs (never in a verdict run).

G2_CL=/shared/home/hpc/ratos-esp/kc
G2_HAND=$G2_CL/handoff
G2_KINS="cartesian extruder extruder_pa"
G2_FLIPS="on off"
G2_SHARDS=20            # shards (seeds 1..20) per (kin, flips)
G2_CASES=2500           # cases per shard: 50,000 per (kin, flips), 100,000 per kinematics
G2_MIN_M=20             # SPEC 5.8.4 G2: W1 and at least 20 M/H scenarios
G2_UNITS="replay_ chelper_ shim_ digest_ chanm_"
G2_LTO_SHARDS="cartesian-on-1 cartesian-off-2 extruder-on-3 extruder_pa-on-4 extruder_pa-off-5"
declare -gA G2_Q=()

# ------------------------------------------------------------------------------------------------------------------------ helpers

g2_init() {
	G2D=$LOG/g2
	mkdir -p "$G2D"
	G2_Q=()
	G2_REFS=$G2_CL/work/${GP}g2-refs
	G2_RUN=$G2_CL/work/${GP}g2-run
	G2_TW=$G2_CL/work/${GP}g2-twin
}

# the scenario ids on the laptop, sorted bytewise, from the file names only (the checked list is kc_scn.py list inside the noble jobs)
g2_ids() { find host/test/kc/scenarios -type f -name '*.json' | sed 's|.*/||; s|\.json$||' | LC_ALL=C sort; }

# g2_sub <template> KEY=VALUE...: the template with every @KEY@ replaced
g2_sub() {
	local t=$1 kv
	shift
	for kv in "$@"; do t=${t//@${kv%%=*}@/${kv#*=}}; done
	printf '%s' "$t"
}

# g2_spawn <class> <limit> <name> <cmd...>: start <cmd...> in the background once fewer than <limit> jobs of <class> are running; its output goes to
# $G2D/<name>.stdout, its status to <name>.rc, its seconds to <name>.sec. Under --dry-run the command only prints itself, in line.
g2_spawn() {
	local class=$1 limit=$2 name=$3
	shift 3
	if [ "${DRY:-0}" = 1 ]; then "$@"; return 0; fi
	while [ "$(g2_live "$class")" -ge "$limit" ]; do sleep 3; done
	G2_Q[$class]="${G2_Q[$class]:-} $name"
	rm -f "$G2D/$name.rc" "$G2D/$name.sec"
	(
		t0=$SECONDS
		"$@" > "$G2D/$name.stdout" 2>&1
		echo $? > "$G2D/$name.rc.tmp"
		echo $((SECONDS - t0)) > "$G2D/$name.sec"
		mv "$G2D/$name.rc.tmp" "$G2D/$name.rc"
	) &
}
g2_live() {
	local n k=0
	for n in ${G2_Q[$1]:-}; do [ -e "$G2D/$n.rc" ] || k=$((k + 1)); done
	echo "$k"
}
g2_wait_all() { [ "${DRY:-0}" = 1 ] || wait; }
g2_secs() { cat "$G2D/$1.sec" 2> /dev/null || echo "?"; }

# g2_job_ok <name> <label>: prints a [FAIL] line and returns 1 unless job <name> exited 0 (a killed job, a Slurm timeout: non-zero)
g2_job_ok() {
	local rc
	rc=$(cat "$G2D/$1.rc" 2> /dev/null || echo missing)
	[ "$rc" = 0 ] && return 0
	echo "$2 [FAIL: job $1 exit $rc]"
	grep -E '^(job|kc_jt|kc_noble) ' "$G2D/$1.stdout" 2> /dev/null | head -n 3 | sed 's/^/    /'
	tail -n 8 "$G2D/$1.stdout" 2> /dev/null | sed 's/^/    /'
	return 1
}

# g2_jt <node> <name> "<targets>" <script>: one jogelab-test.sh job (kc_jt) that decodes and runs <script> in the build directory; stdout of the
# job goes to the caller's stdout. Node triples come from kc_jt's table (jogelab-vm 4/3000, beelink 4/5000, macstudio 5/6000, jogewindows 8/9000).
g2_jt() {
	local node=$1 name=$2 targets=$3 script=$4 run
	printf '%s\n' "$script" > "$G2D/$name.sh"
	if [ "${DRY:-0}" = 1 ]; then
		echo "+ [node $node] $name targets: ${targets:-<none>}; run (decoded):"
		printf '%s\n' "$script" | sed 's/^/    | /'
		return 0
	fi
	run="echo $(printf '%s\n' "$script" | base64 -w0) | base64 -d > g2job.sh && sh g2job.sh"
	JOGELAB_NODE=$node kc_jt "$name" "$targets" "$run" "$LOG/$name.out"
}

# g2_nj <name> <kc_noble.sh arguments after --name, ending in -- '<script>'>: one noble job
g2_nj() {
	local name=$1
	shift
	printf '%s\n' "${*: -1}" > "$G2D/$name.sh"
	if [ "${DRY:-0}" = 1 ]; then
		kc_noble --name "$name" "$@"
		return 0
	fi
	bash host/tools/kc_ref/kc_noble.sh --name "$name" "$@" 2>&1
}

# the number after "<key>=" in a line, empty when absent
g2_field() { printf '%s\n' "$1" | sed -n "s/.* $2=\([^ ]*\).*/\1/p" | head -n 1; }

# ---- the job scripts. POSIX sh; the placeholders @X@ are filled by g2_sub on the laptop; $-variables are the job's own.

# the build job of stage 1 on jogewindows (musl): smoke runs of the three built tools
IFS= read -r -d '' G2_T_BUILD <<'EOS'
t=$HOSTSRC/test/kc/tape/c00.tape.jsonl
./kc_replay --tape $t --digest > smoke.digest 2> smoke.err; r=$?
echo "smoke kc_replay rc=$r digest_lines=$(wc -l < smoke.digest) $(tail -n 1 smoke.err) $(grep '^dict_sha256=' smoke.err | head -n 1)"
./kc_replay --tape $t --out smoke.out > /dev/null 2>&1
./kc_digest --m smoke.out/m.jsonl > smoke.kd 2> smoke.kd.err; r=$?
echo "smoke kc_digest rc=$r $(head -n 1 smoke.kd)"
./kc_p1_tests --list | wc -l | sed "s/^/smoke kc_p1_tests tests=/"
EOS

# the LTO twin: the default kc_replay is built by the job itself (--target kc_replay), the twin and the compile-command counts here
IFS= read -r -d '' G2_T_LTO_BUILD <<'EOS'
set -u
fail() { echo "lto-build FAIL: $1"; tail -n 12 "$2"; exit 1; }
cmake -S $HOSTSRC -B ../lto -DKC_CHELPER_LTO=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -G Ninja > ../lto.cfg.log 2>&1 || fail "configure ../lto" ../lto.cfg.log
ninja -C ../lto kc_replay > ../lto.ninja.log 2>&1 || fail "build ../lto" ../lto.ninja.log
cmake -S $HOSTSRC -B ../def-cc -G Ninja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON > ../def.cfg.log 2>&1 || fail "configure ../def-cc" ../def.cfg.log
for w in lto:../lto def:../def-cc; do
	k=${w%%:*}; d=${w#*:}
	n=$(grep command $d/compile_commands.json | grep -c ph_kc_chelper.dir || true)
	m=$(grep command $d/compile_commands.json | grep ph_kc_chelper.dir | grep -c -- -flto || true)
	echo "$k chelper-commands=$n flto-commands=$m"
done
echo "sha256 default=$(sha256sum kc_replay | cut -d" " -f1) lto=$(sha256sum ../lto/kc_replay | cut -d" " -f1)"
EOS

# stage 4: the same, then W1 and five twin shards through both binaries
IFS= read -r -d '' G2_T_LTO_RUN <<'EOS'
chk() { # id tape expected-lines
	./kc_replay --tape "$2" --digest > d.$1 2> d.$1.err; r1=$?
	../lto/kc_replay --tape "$2" --digest > l.$1 2> l.$1.err; r2=$?
	cmp -s d.$1 l.$1; c=$?
	echo "lto-check $1 rc=$r1/$r2 default=$(wc -l < d.$1) lto=$(wc -l < l.$1) expect=$3 cmp=$c $(tail -n 1 l.$1.err)"
}
chk w1 $HOSTSRC/test/kc/tape/w1.tape.jsonl 1
for s in @SHARDS@; do chk $s @TW@/$s.tape.jsonl @CASES@; done
EOS

# stage 2: the unit run and every tape replayed with its digest and m.jsonl
IFS= read -r -d '' G2_T_UNITS <<'EOS'
RUN=@RUN@; REFS=@REFS@; TD=$HOSTSRC/test/kc/tape
rm -rf "$RUN"; mkdir -p "$RUN"
for p in @UNITS@; do
	./kc_p1_tests $p > u.$p.out 2>&1; r=$?
	echo "unit $p rc=$r $(tail -n 1 u.$p.out)"
	grep -E "^(FAIL|SKIP)" u.$p.out | head -n 6 | sed "s/^/unit-detail $p /"
done
for id in @IDS@; do
	if [ "$id" = w1 ]; then t=$TD/w1.tape.jsonl; else t=$REFS/$id/t.tape.jsonl; fi
	a=$(date +%s%N)
	./kc_replay --tape "$t" --digest --out "$RUN/$id" > "$RUN/$id.digest" 2> "$RUN/$id.err"; r=$?
	b=$(date +%s%N)
	echo "replay $id rc=$r ms=$(( (b - a) / 1000000 )) tape_rows=$(wc -l < "$t") m_rows=$(wc -l 2> /dev/null < "$RUN/$id/m.jsonl") digest_lines=$(wc -l < "$RUN/$id.digest") $(tail -n 1 "$RUN/$id.err") $(grep '^dict_sha256=' "$RUN/$id.err" | head -n 1)"
done
EOS

# stage 2: the sanitizer pass (controller ruling: it covers the shim_ ownership tests and everything else of the stage's units) and W1 once more
IFS= read -r -d '' G2_T_SAN <<'EOS'
cmake -S $HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON > ../san.cfg.log 2>&1 && ninja -C ../san kc_p1_tests kc_replay > ../san.ninja.log 2>&1 || { echo "san-build FAIL"; tail -n 12 ../san.ninja.log; exit 1; }
cd ../san
for e in kc_p1_tests kc_replay; do echo "asan-init $e $(nm $e | grep -c __asan_init)"; done
for p in @UNITS@; do
	./kc_p1_tests $p > u.$p.out 2>&1; r=$?
	echo "san $p rc=$r $(tail -n 1 u.$p.out)"
	grep -E "^(FAIL|SKIP)|Sanitizer|runtime error" u.$p.out | head -n 6 | sed "s/^/san-detail $p /"
done
./kc_replay --tape $HOSTSRC/test/kc/tape/w1.tape.jsonl --digest > w1.digest 2> w1.err; r=$?
echo "san replay w1 rc=$r digest_lines=$(wc -l < w1.digest) $(tail -n 1 w1.err) reports=$(grep -c -E "Sanitizer|runtime error" w1.err)"
EOS

# stage 2: normalise the replays in place and compare with the references (noble); W1 and m01..m20 only, the others replayed with exit 0 above
IFS= read -r -d '' G2_T_CMP <<'EOS'
RUN=@RUN@; REFS=@REFS@; D=$KC_INPUTS/dict/skr2.dict; O=$KC_WORK/out
rm -rf $O/*; mkdir -p $O
for id in @IDS@; do
	if [ "$id" = w1 ]; then REF=@W1REF@; else REF=$REFS/$id; fi
	[ -f "$REF/m.jsonl" ] || { echo "ref $id missing $REF/m.jsonl"; continue; }
	# a replay merges every serialqueue into one sink, so the records of the rpi guard MCU (allocate_oids count=0 bytes 0800, finalize_config
	# crc=3912464276 bytes 068ec9cdef14) are in its m.jsonl, which the reference keeps in m2.jsonl: they move to the replay's m2.jsonl
	# (exactly those two byte strings, not by queue number), so that class C is the main MCU's alone; m2 is compared as a channel of its own
	# The move happens whenever the replay holds the records, with or without an m2 in the reference: the G0 hand-off (a branch without P0's
	# corpus) carries only the main MCU's m.jsonl (5339 lines) and no m2.jsonl, so there class C must be the main MCU's alone as well and m2 is
	# not compared (no reference for it; the shell side counts the two moved records and says so).
	if [ ! -f $RUN/$id/m2.jsonl ]; then
		grep -E '"name":"(allocate_oids|finalize_config)"' $RUN/$id/m.jsonl | grep -E '"bytes":"(0800|068ec9cdef14)"' > $O/rpi.$id
		if [ -s $O/rpi.$id ] || [ -f "$REF/m2.jsonl" ]; then
			grep -v -F -x -f $O/rpi.$id $RUN/$id/m.jsonl > $O/m.rest.$id
			cp $O/m.rest.$id $RUN/$id/m.jsonl; cp $O/rpi.$id $RUN/$id/m2.jsonl
		fi
	fi
	if [ -f $RUN/$id/m2.jsonl ]; then
		echo "rpi $id m2_lines=$(wc -l < $RUN/$id/m2.jsonl) m_lines=$(wc -l < $RUN/$id/m.jsonl) ref_m2=$([ -f "$REF/m2.jsonl" ] && echo yes || echo no)"
	fi
	python host/tools/kc_cmp/kc_cmp.py normalise --dir $RUN/$id --dict $D > $O/n.$id 2>&1; echo "norm $id rc=$?"
	sed "s/^/norm-line $id /" $O/n.$id | tail -n 2
	if [ -f "$REF/meta.json" ]; then
		echo "meta $id $(python -c "import json,sys; print(' '.join('%s=%s' % kv for kv in json.load(open(sys.argv[1]))['class_sizes'].items()))" $REF/meta.json)"
		NS=$(python -c "import json,sys; print(','.join(k for k in json.load(open(sys.argv[1]))['class_sizes'] if k != 'S'))" $REF/meta.json)
		RS=$(python -c "import json,sys; print(json.load(open(sys.argv[1]))['class_sizes'].get('S', 0))" $REF/meta.json)
	else
		echo "meta $id none"; NS=""; RS=none
	fi
	# the class-S records of the reference (meta.json, 0 when it names no S) and of the normalised replay (Changes 147); class S is compared
	# when the reference holds some (always for W1), and the shell side judges an id whose reference holds none from these two counts alone
	GS=$(python -c "import json,sys; print(sum(1 for l in open(sys.argv[1]) if l.strip() and json.loads(l).get('cls') == 'S'))" $RUN/$id/m.jsonl)
	echo "scount $id ref=$RS got=$GS"
	if [ "$RS" != 0 ] || [ "$id" = w1 ]; then
		python host/tools/kc_cmp/kc_cmp.py compare --ref $REF --got $RUN/$id --channels m --classes S > $O/s.$id 2>&1; echo "cmpS $id rc=$?"
		sed "s/^/cmpS-line $id /" $O/s.$id | head -n 40
	fi
	python host/tools/kc_cmp/kc_cmp.py compare --ref $REF --got $RUN/$id --channels m --classes $NS --p1-only > $O/c.$id 2>&1; echo "cmpN $id rc=$? classes=$NS"
	sed "s/^/cmpN-line $id /" $O/c.$id | head -n 40
	if [ -f "$REF/m2.jsonl" ]; then
		python host/tools/kc_cmp/kc_cmp.py compare --ref $REF --got $RUN/$id --channels m2 > $O/m2.$id 2>&1; echo "cmpM2 $id rc=$?"
		sed "s/^/cmpM2-line $id /" $O/m2.$id | head -n 20
	fi
done
EOS

# stage 2, merged tree: the whole-manifest check
G2_T_MANIFEST='python host/tools/kc_cmp/kc_cmp.py manifest --check --manifest host/test/kc/refs.sha256; echo "manifest rc=$?"'

# stage 3
IFS= read -r -d '' G2_T_TWSELF <<'EOS'
python3 host/tools/kc_twin/twin_gen.py --self-test; echo "twin_gen rc=$?"
python3 host/tools/kc_twin/twin_cmp.py --self-test; echo "twin_cmp rc=$?"
EOS

IFS= read -r -d '' G2_T_TWGEN <<'EOS'
T=@TW@; K=@KIN@; F=@FLIPS@; N=@CASES@
export T K F N
mkdir -p "$T"
a=$(date +%s)
seq 1 @SHARDS@ | xargs -P 8 -I{} sh -c 'python3 host/tools/kc_twin/twin_gen.py --kin $K --flips $F --cases $N --seed {} --out $T > $KC_WORK/out/gen.{}.log 2>&1; echo "gen $K $F {} rc=$?"'
echo "gen-secs $K $F $(( $(date +%s) - a ))"
for s in $(seq 1 @SHARDS@); do grep -h "^twin_gen:" $KC_WORK/out/gen.$s.log | sed "s/^/genline $s /"; done
echo "gen-bytes $K $F tape=$(du -cb $T/$K-$F-*.tape.jsonl | tail -n 1 | cut -f1) refm=$(du -cb $T/$K-$F-*.ref.m.jsonl | tail -n 1 | cut -f1)"
EOS

IFS= read -r -d '' G2_T_TWREP <<'EOS'
T=@TW@; K=@KIN@; F=@FLIPS@
export T K F
mkdir -p "$T/rep"
a=$(date +%s)
seq 1 @SHARDS@ | xargs -P 4 -I{} sh -c './kc_replay --tape $T/$K-$F-{}.tape.jsonl --digest --out $T/rep/$K-$F-{} > $T/$K-$F-{}.got.digest 2> $T/$K-$F-{}.err; r=$?; echo "rep $K $F {} rc=$r lines=$(wc -l < $T/$K-$F-{}.got.digest) $(tail -n 1 $T/$K-$F-{}.err) dictok=$(grep -c ^dict_sha256=ok $T/$K-$F-{}.err)"'
echo "rep-secs $K $F $(( $(date +%s) - a ))"
EOS

IFS= read -r -d '' G2_T_TWCMP <<'EOS'
T=@TW@; K=@KIN@; F=@FLIPS@
export T K F
O=$KC_WORK/out; rm -rf $O/*; mkdir -p $O
seq 1 @SHARDS@ | xargs -P 4 -I{} sh -c 'python3 host/tools/kc_twin/twin_cmp.py --ref-m $T/$K-$F-{}.ref.m.jsonl --got-m $T/rep/$K-$F-{}/m.jsonl --ref-digest $T/$K-$F-{}.ref.digest --got-digest $T/$K-$F-{}.got.digest > $KC_WORK/out/cmp.{}.txt 2>&1; echo "cmprc {} $?" >> $KC_WORK/out/cmp.rc'
good=0
for s in $(seq 1 @SHARDS@); do
	l=$(tail -n 1 $O/cmp.$s.txt); rc=$(sed -n "s/^cmprc $s //p" $O/cmp.rc)
	echo "twincmp $K $F $s rc=$rc $l"
	[ "$rc" = 0 ] && [ "$l" = "twin_cmp: @CASES@ cases equal" ] && good=$((good + 1))
done
# the M files are the bulk of the volume (15-50 KB per case): dropped once the shard passed, tapes and digests stay for stages 4 and 5
if [ "$good" = @SHARDS@ ]; then rm -f $T/$K-$F-*.ref.m.jsonl; rm -rf $T/rep/$K-$F-*; echo "twin-m-files $K $F removed"; fi
EOS

# stage 5
IFS= read -r -d '' G2_T_A64TAPES <<'EOS'
RUN=@RUN@; REFS=@REFS@; TD=$HOSTSRC/test/kc/tape
export RUN REFS TD
mkdir -p "$RUN/a64"
a=$(date +%s)
echo @IDS@ | tr " " "\n" | xargs -P 5 -I{} sh -c 'if [ {} = w1 ]; then t=$TD/w1.tape.jsonl; else t=$REFS/{}/t.tape.jsonl; fi; ./kc_replay --tape $t --digest > $RUN/a64/{}.digest 2> $RUN/a64/{}.err; r=$?; cmp -s $RUN/a64/{}.digest $RUN/{}.digest; c=$?; echo "a64 {} rc=$r lines=$(wc -l < $RUN/a64/{}.digest) expect=$(wc -l < $RUN/{}.digest) cmp=$c $(tail -n 1 $RUN/a64/{}.err) $(grep ^dict_sha256= $RUN/a64/{}.err | head -n 1)"'
echo "a64-secs tapes $(( $(date +%s) - a ))"
echo "arch $(uname -m)"
EOS

IFS= read -r -d '' G2_T_A64TWIN <<'EOS'
T=@TW@; K=@KIN@; F=@FLIPS@
export T K F
mkdir -p "$T/a64"
a=$(date +%s)
seq 1 @SHARDS@ | xargs -P 5 -I{} sh -c './kc_replay --tape $T/$K-$F-{}.tape.jsonl --digest > $T/a64/$K-$F-{}.digest 2> $T/a64/$K-$F-{}.err; r=$?; cmp -s $T/a64/$K-$F-{}.digest $T/$K-$F-{}.got.digest; c=$?; echo "a64 $K $F {} rc=$r lines=$(wc -l < $T/a64/$K-$F-{}.digest) expect=@CASES@ cmp=$c $(tail -n 1 $T/a64/$K-$F-{}.err)"'
echo "a64-secs $K $F $(( $(date +%s) - a ))"
echo "arch $(uname -m)"
EOS

# ------------------------------------------------------------------------------------------------------------------------ stage 1

stage_G2_build() {
	g2_init
	local skr2 rc dict=host/test/kc/golden/skr2_dict.h hexf=host/test/kc/golden/num/hexfloat-1.sha out
	skr2=$(cd "$ROOT/.." && pwd)/skr2-firmware
	# 1. the dictionary header (gitignored; kc_replay has an #error without it), through the plain Python job that copies the file back
	if [ "${DRY:-0}" = 1 ]; then
		kc_run "$TOOLS/jogelab-py.sh" --name "${GP}g2-dict" --also "$skr2" -- python3 -I host/tools/kc_gen_dict.py "$skr2/klipper.dict"
	else
		kc_run "$TOOLS/jogelab-py.sh" --name "${GP}g2-dict" --also "$skr2" -- python3 -I host/tools/kc_gen_dict.py "$skr2/klipper.dict" > "$LOG/g2-dict.out" 2>&1
		rc=$?
		if [ "$rc" -eq 0 ] && [ -s "$dict" ]; then
			echo "build dictionary header [ok]"
		else
			tail -n 8 "$LOG/g2-dict.out" | sed 's/^/    /'
			echo "build dictionary header [FAIL: kc_gen_dict.py exit $rc or $dict missing]"
			return 0
		fi
	fi
	# 2. the CPython hex-float golden that chanm_hexfloat_matches_cpython needs and nothing else generates (a missing file is a skip, exit 77,
	# which is a failure here); removed first so that the file that is there afterwards is the job's
	[ "${DRY:-0}" = 1 ] || rm -f "$hexf"
	g2_spawn nb 1 hexf g2_nj "${GP}g2-hexf" --time 5 --fetch "golden-num:$ROOT/host/test/kc/golden/num" -- \
		'python3 host/tools/kc_num/gen_streams.py hexfloat --seed 1 --n 100000 --out host/test/kc/golden/num/hexfloat-1.sha && rm -rf $KC_WORK/golden-num && cp -r host/test/kc/golden/num $KC_WORK/golden-num'
	# 3. the plain build on jogewindows (musl) and the LTO twin on jogelab-vm (glibc; it reads /shared in stage 4)
	g2_spawn bw 1 build g2_jt jogewindows "${GP}g2-build" "kc_replay kc_digest kc_p1_tests" "$G2_T_BUILD"
	g2_spawn bv 1 lto g2_jt jogelab-vm "${GP}g2-lto" "kc_replay" "$G2_T_LTO_BUILD"
	g2_wait_all
	[ "${DRY:-0}" = 1 ] && return 0
	if g2_job_ok hexf "build hexfloat golden" && [ -s "$hexf" ] && [ "$(wc -w < "$hexf")" = 1 ]; then
		echo "build hexfloat golden $(cut -c1-16 "$hexf")... [ok]"
	else
		echo "build hexfloat golden [FAIL: $hexf missing or malformed after job ${GP}g2-hexf]"
	fi
	local f=$G2D/build.stdout smoke
	if g2_job_ok build "build jogewindows kc_replay kc_digest kc_p1_tests"; then
		smoke=$(grep '^smoke kc_replay' "$f" | head -n 1)
		if printf '%s\n' "$smoke" | grep -q ' rc=0 ' && printf '%s\n' "$smoke" | grep -q 'errorf=0' && printf '%s\n' "$smoke" | grep -q 'dict_sha256=ok' \
			&& grep -q '^smoke kc_digest rc=0 ' "$f" && grep -Eq '^smoke kc_p1_tests tests=[1-9]' "$f"; then
			echo "build jogewindows kc_replay kc_digest kc_p1_tests smoke ok ($(g2_secs build) s) [ok]"
		else
			grep '^smoke' "$f" | sed 's/^/    /'
			echo "build jogewindows [FAIL: smoke run of kc_replay, kc_digest or kc_p1_tests]"
		fi
	fi
	f=$G2D/lto.stdout
	if g2_job_ok lto "build lto twin (jogelab-vm)"; then
		local l d s
		l=$(grep '^lto chelper-commands=' "$f" | head -n 1); d=$(grep '^def chelper-commands=' "$f" | head -n 1); s=$(grep '^sha256 default=' "$f" | head -n 1)
		if [ -n "$l" ] && [ -n "$d" ] && [ -n "$s" ]; then
			echo "build lto twin: $l; $d; $s ($(g2_secs lto) s) [ok]"
		else
			echo "build lto twin [FAIL: the job did not print the lto, def and sha256 lines]"
		fi
	fi
	return 0
}

# ------------------------------------------------------------------------------------------------------------------------ stage 2

# the W1 inputs: G0's own tape and reference when the tree holds them (the merged tree, and a branch that merged P0), otherwise the hand-off
# copied into the gitignored host/test/kc/{tape,ref/w1}. Sets G2_W1MODE (g0|handoff) and G2_W1REF (the reference directory as the noble job sees it).
g2_w1_inputs() {
	local h rc
	if [ "${DRY:-0}" = 1 ]; then
		G2_W1MODE=g0; G2_W1REF=host/test/kc/ref/w1
		echo "+ w1 inputs: host/test/kc/tape/w1.tape.jsonl and host/test/kc/ref/w1 when present, else the hand-off $G2_HAND (sha256sum -c HANDOFF.sha256, rsync, JP normalise)"
		return 0
	fi
	if [ -f host/test/kc/tape/w1.tape.jsonl ] && { [ -L host/test/kc/ref ] || [ -d host/test/kc/ref/w1 ]; }; then
		# a tree that already holds the hand-off copy of an earlier run is still the hand-off (the marker file), not G0's own reference
		if [ -f host/test/kc/ref/w1/.handoff ]; then G2_W1MODE=handoff; else G2_W1MODE=g0; fi; G2_W1REF=host/test/kc/ref/w1
		if [ "$G2_W1MODE" = handoff ] && [ "${BRANCH:-0}" != 1 ]; then
			echo "g2 replay w1 inputs [FAIL: host/test/kc/ref/w1 is a hand-off copy (marker .handoff), which a merged-tree verdict never accepts]"
			return 1
		fi
		if [ "$G2_W1MODE" = handoff ]; then
			echo "g2 replay w1 inputs the hand-off copy of an earlier run: host/test/kc/tape/w1.tape.jsonl and host/test/kc/ref/w1 (marker .handoff) [ok]"
		else
			echo "g2 replay w1 inputs G0's host/test/kc/tape/w1.tape.jsonl and host/test/kc/ref/w1 [ok]"
		fi
		return 0
	fi
	if [ "${BRANCH:-0}" != 1 ]; then
		echo "g2 replay w1 inputs [FAIL: no G0 w1 tape (host/test/kc/tape/w1.tape.jsonl) or reference (host/test/kc/ref/w1) on the merged tree]"
		return 1
	fi
	if [ -L host/test/kc/ref ]; then
		echo "g2 replay w1 inputs [FAIL: host/test/kc/ref is a link but there is no G0 w1 tape; the hand-off copy would write through the link]"
		return 1
	fi
	# a track branch without P0's G0 output: the hand-off, verified first
	h=$(ssh -o BatchMode=yes jogelab "cd $G2_HAND && sha256sum -c HANDOFF.sha256" 2>&1); rc=$?
	if [ "$rc" -ne 0 ]; then
		printf '%s\n' "$h" | tail -n 6 | sed 's/^/    /'
		echo "g2 replay w1 inputs [FAIL: no G0 w1 tape and the hand-off $G2_HAND does not verify (sha256sum -c exit $rc)]"
		return 1
	fi
	echo "g2 replay hand-off $G2_HAND verified, $(printf '%s\n' "$h" | grep -c ': OK$') files OK [ok]"
	mkdir -p host/test/kc/tape host/test/kc/ref/w1
	rsync -a --chmod=u+w -e "ssh -o BatchMode=yes" "jogelab:$G2_HAND/w1.tape.jsonl" host/test/kc/tape/w1.tape.jsonl \
		&& rsync -a --chmod=u+w -e "ssh -o BatchMode=yes" "jogelab:$G2_HAND/w1.m.jsonl" host/test/kc/ref/w1/m.jsonl || {
		echo "g2 replay w1 inputs [FAIL: cannot copy the hand-off files]"
		return 1
	}
	# the raw hand-off M file becomes the reference: normalised in place by a cluster job (amendment 24), copied back
	"$TOOLS/jogelab-py.sh" --name "${GP}g2-norm" -- python3 -I host/tools/kc_cmp/kc_cmp.py normalise --dir host/test/kc/ref/w1 --dict "$G2_HAND/skr2.dict" > "$LOG/g2-norm.out" 2>&1
	rc=$?
	if [ "$rc" -ne 0 ] || [ ! -f host/test/kc/ref/w1/meta.json ]; then
		tail -n 6 "$LOG/g2-norm.out" | sed 's/^/    /'
		echo "g2 replay w1 inputs [FAIL: normalising the hand-off reference exit $rc]"
		return 1
	fi
	: > host/test/kc/ref/w1/.handoff   # marks the copy as the hand-off for later runs on this tree (gitignored directory)
	G2_W1MODE=handoff; G2_W1REF=host/test/kc/ref/w1
	echo "g2 replay w1 inputs the hand-off (tape as is, m.jsonl normalised in place) [ok]"
}

stage_G2_replay() {
	g2_init
	local ids mids id n units rc out f line nm
	local min=$G2_MIN_M
	if [ "${KC_GATE_TEST:-}" = 1 ] && [ "${BRANCH:-0}" = 1 ] && [ -n "${KC_G2_MIN_SCENARIOS:-}" ]; then
		case $KC_G2_MIN_SCENARIOS in *[!0-9]* | 0*) echo "g2 replay [FAIL: KC_G2_MIN_SCENARIOS='$KC_G2_MIN_SCENARIOS' is not a positive integer]"; return 0 ;; esac
		min=$KC_G2_MIN_SCENARIOS
		echo "g2 replay scenario minimum $min by KC_G2_MIN_SCENARIOS (test run, not a verdict) [ok]"
	fi
	g2_w1_inputs || return 0
	ids=$(g2_ids | tr '\n' ' ')
	ids=${ids% }
	case " $ids " in *" w1 "*) ;; *) [ "${DRY:-0}" = 1 ] || { echo "g2 replay [FAIL: no scenario w1 below host/test/kc/scenarios]"; return 0; } ;; esac
	mids=$(printf '%s\n' $ids | grep -E '^m[0-9][0-9]$' | tr '\n' ' '); mids=${mids% }
	[ "${DRY:-0}" = 1 ] || echo "g2 replay scenarios ($(printf '%s\n' $ids | wc -l)): $ids [ok]"

	# 1. the whole-manifest check (merged tree) or the hand-off hash check (done in g2_w1_inputs, branch)
	if [ "${BRANCH:-0}" = 1 ]; then
		echo "g2 replay manifest skipped (branch) [ok]"
	else
		g2_spawn nm 1 manifest g2_nj "${GP}g2-manifest" --sync host/third_party/klipper_chelper --sync host/third_party/klipper_libm -- "$G2_T_MANIFEST"
	fi
	# 2. the reference runs of every scenario but w1: tapes and normalised reference channels (a fresh Klipper run, one job per scenario of kc_ref_all.sh)
	if [ "${DRY:-0}" = 1 ]; then
		kc_run bash host/tools/kc_ref/kc_ref_all.sh host/test/kc/scenarios "$G2_REFS" --skip w1 --jobs 4 --tag g2
	elif [ "${KC_GATE_TEST:-}" = 1 ] && [ "${KC_G2_REUSE_REFS:-}" = 1 ]; then
		# test knob: the references of an earlier run with the same prefix, to iterate on the later steps
		ssh -o BatchMode=yes jogelab "rm -rf ${G2_RUN:?} && mkdir -p $G2_RUN && [ -f $G2_REFS/m20/t.tape.jsonl ]" || { echo "g2 replay references [FAIL: no earlier references in $G2_REFS to reuse]"; return 0; }
		echo "g2 replay references reused from $G2_REFS by KC_G2_REUSE_REFS (test run, not a verdict) [ok]"
	else
		ssh -o BatchMode=yes jogelab "rm -rf ${G2_REFS:?} ${G2_RUN:?} && mkdir -p $G2_RUN" || { echo "g2 replay [FAIL: cannot prepare $G2_REFS on the cluster]"; return 0; }
		echo "+ kc_ref_all.sh host/test/kc/scenarios $G2_REFS --skip w1 --jobs 4 --tag g2"
		bash host/tools/kc_ref/kc_ref_all.sh host/test/kc/scenarios "$G2_REFS" --skip w1 --jobs 4 --tag g2 > "$G2D/refs.stdout" 2> "$G2D/refs.stderr"
		rc=$?
		grep -E '^kc_ref_all: (FAIL|[0-9]+ ok)' "$G2D/refs.stdout" | head -n 8
		if [ "$rc" -ne 0 ] || ! grep -Eq "^kc_ref_all: $(printf '%s\n' $ids | grep -vc '^w1$') ok, 0 failed" "$G2D/refs.stdout"; then
			tail -n 10 "$G2D/refs.stderr" | sed 's/^/    /'
			echo "g2 replay references [FAIL: kc_ref_all.sh exit $rc, want '<n> ok, 0 failed' for every scenario but w1]"
			g2_wait_all
			return 0
		fi
		echo "g2 replay references $(grep -E '^kc_ref_all: [0-9]+ ok' "$G2D/refs.stdout" | tail -n 1 | sed 's/^kc_ref_all: //') [ok]"
	fi
	# 3. the unit run, every tape replayed (jogelab-vm), the sanitizer pass (beelink)
	units=$G2_UNITS
	g2_spawn nu 1 units g2_jt jogelab-vm "${GP}g2-units" "kc_replay kc_digest kc_p1_tests" \
		"$(g2_sub "$G2_T_UNITS" "RUN=$G2_RUN" "REFS=$G2_REFS" "UNITS=$units" "IDS=$ids")"
	g2_spawn ns 1 san g2_jt beelink "${GP}g2-san" "kc_replay kc_p1_tests" "$(g2_sub "$G2_T_SAN" "UNITS=$units")"
	g2_wait_all
	[ "${DRY:-0}" = 1 ] && { g2_nj "${GP}g2-cmp" --time 15 -- "$(g2_sub "$G2_T_CMP" "RUN=$G2_RUN" "REFS=$G2_REFS" "IDS=w1 $mids" "W1REF=$G2_W1REF")"; return 0; }
	if [ "${BRANCH:-0}" != 1 ]; then
		if g2_job_ok manifest "g2 replay manifest"; then
			line=$(grep '^manifest: ' "$G2D/manifest.stdout" | tail -n 1)
			if grep -qx 'manifest rc=0' "$G2D/manifest.stdout" && printf '%s\n' "$line" | grep -q '^manifest: ok'; then
				echo "g2 replay manifest --check ${line#manifest: } [ok]"
			else
				grep -E '^(MISSING|UNKEYED|STALE|MISMATCH|UNKNOWN)' "$G2D/manifest.stdout" | head -n 8 | sed 's/^/    /'
				echo "g2 replay manifest --check [FAIL: ${line:-no manifest line}]"
			fi
		fi
	fi

	# units
	f=$G2D/units.stdout
	if g2_job_ok units "g2 replay units"; then
		for n in $units; do
			line=$(grep "^unit $n rc=" "$f" | head -n 1)
			if printf '%s\n' "$line" | grep -Eq "^unit $n rc=0 [1-9][0-9]* passed, 0 failed, 0 skipped$"; then
				echo "g2 replay unit $n ${line#unit $n rc=0 } [ok]"
			else
				grep "^unit-detail $n " "$f" | head -n 4 | sed 's/^/    /'
				echo "g2 replay unit $n [FAIL: '${line:-no line}' (want N passed, 0 failed, 0 skipped with N > 0 and exit 0)]"
			fi
		done
	fi
	# the sanitizer pass
	f=$G2D/san.stdout
	if g2_job_ok san "g2 replay sanitizers"; then
		for n in $units; do
			line=$(grep "^san $n rc=" "$f" | head -n 1)
			nm=$(grep "^san-detail $n " "$f" | grep -cE 'Sanitizer|runtime error')   # a count read to the end, never grep -q (Changes 79): its early exit could hide a report
			if printf '%s\n' "$line" | grep -Eq "^san $n rc=0 [1-9][0-9]* passed, 0 failed, 0 skipped$" && [ "${nm:-0}" -eq 0 ]; then
				echo "g2 replay sanitizers $n ${line#san $n rc=0 } [ok]"
			else
				grep "^san-detail $n " "$f" | head -n 4 | sed 's/^/    /'
				echo "g2 replay sanitizers $n [FAIL: '${line:-no line}']"
			fi
		done
		for e in kc_p1_tests kc_replay; do   # GM12: a build without the ASan runtime would pass with clean output
			if kc_asan_count_ok "$f" "$e"; then
				echo "g2 replay sanitizers asan-init $e [ok]"
			else
				echo "g2 replay sanitizers $e [FAIL: no __asan_init in $e]"
			fi
		done
		line=$(grep '^san replay w1 ' "$f" | head -n 1)
		if printf '%s\n' "$line" | grep -q ' rc=0 ' && printf '%s\n' "$line" | grep -q 'errorf=0' && printf '%s\n' "$line" | grep -q 'reports=0$'; then
			echo "g2 replay sanitizers w1 replay clean (ASan+UBSan+LSan, errorf=0) [ok]"
		else
			echo "g2 replay sanitizers w1 replay [FAIL: '${line:-no line}']"
		fi
	fi
	# every tape: replay exit 0, errorf=0, dict_sha256=ok, at least one digest line
	f=$G2D/units.stdout
	if [ "$(cat "$G2D/units.rc" 2> /dev/null)" = 0 ]; then
		for id in $ids; do
			line=$(grep "^replay $id rc=" "$f" | head -n 1)
			if printf '%s\n' "$line" | grep -q "^replay $id rc=0 " && printf '%s\n' "$line" | grep -q ' errorf=0 ' && printf '%s\n' "$line" | grep -q ' dict_sha256=ok$' \
				&& [ "$(g2_field "$line" digest_lines)" -ge 1 ] 2> /dev/null; then
				echo "g2 replay $id exit 0, errorf=0, dict_sha256=ok, $(g2_field "$line" tape_rows) tape rows, $(g2_field "$line" m_rows) M records, $(g2_field "$line" digest_lines) digest line(s), $(g2_field "$line" ms) ms [ok]"
			else
				echo "g2 replay $id [FAIL: '${line:-no replay line}']"
			fi
		done
	fi

	# the comparison: normalise the replay directories in place, compare class S, then every other class of the reference
	g2_nj "${GP}g2-cmp" --time 15 -- "$(g2_sub "$G2_T_CMP" "RUN=$G2_RUN" "REFS=$G2_REFS" "IDS=w1 $mids" "W1REF=$G2_W1REF")" > "$G2D/cmp.stdout" 2>&1
	rc=$?
	if [ "$rc" -ne 0 ]; then
		tail -n 12 "$G2D/cmp.stdout" | sed 's/^/    /'
		echo "g2 replay compare job ${GP}g2-cmp [FAIL: kc_noble exit $rc]"
		return 0
	fi
	g2_judge_cmp "$G2D/cmp.stdout" "$min" $mids
	return 0
}

# g2_judge_cmp <compare job output> <minimum M-class tapes> <m ids...>: the table lines of the comparison (W1 first, then each m id) and
# the M-class count line, from the output of the compare job G2_T_CMP.
g2_judge_cmp() {
	local f=$1 min=$2
	shift 2
	local mids="$*" id line
	local nm=0 sn tot cl a b k bad gs
	for id in w1 $mids; do
		if ! grep -q "^norm $id rc=0$" "$f"; then
			echo "g2 replay $id [FAIL: normalising the replay directory: $(grep "^norm-line $id " "$f" | tail -n 1)]"
			continue
		fi
		# class S (Changes 147): an m id whose reference holds no class-S record passes only when the replay holds none either (b) and fails
		# when the replay holds some (c); every other id, W1 always, needs the class-S compare (a)
		line=$(grep "^scount $id " "$f" | head -n 1)
		if [ "$id" != w1 ] && [ -n "$line" ] && [ "$(g2_field "$line" ref)" = 0 ]; then
			gs=$(g2_field "$line" got)
			case $gs in
				0) echo "g2 replay $id S: none in the reference or the replay [ok]" ;;
				'' | *[!0-9]* | 0*) echo "g2 replay $id S [FAIL: no class-S count of the replay: '$line']"; continue ;;
				*) echo "g2 replay $id S [FAIL: the replay has $gs class-S records, the reference none]"; continue ;;
			esac
		else
			line=$(grep "^cmpS $id rc=" "$f" | head -n 1)
			sn=$(sed -n "s/^cmpS-line $id kc_cmp m S  *\([0-9][0-9]*\)\/\([0-9][0-9]*\) \[ok\]$/\1 \2/p" "$f" | head -n 1)
			a=${sn% *}; b=${sn#* }
			if [ "$line" = "cmpS $id rc=0" ] && [ -n "$sn" ] && [ "$a" = "$b" ] && grep -q "^cmpS-line $id kc_cmp: PASS" "$f"; then
				if [ "$id" = w1 ] && [ "$a" != 5124 ]; then
					echo "g2 replay w1 S [FAIL: kc_cmp m S $a/$b, W1 has 5124]"
					continue
				fi
				echo "g2 replay $id kc_cmp m S $a/$b, kc_cmp: PASS [ok]"
			else
				grep "^cmpS-line $id " "$f" | head -n 6 | sed 's/^/    /'
				echo "g2 replay $id S [FAIL: kc_cmp --classes S: '${line:-no line}']"
				continue
			fi
		fi
		# the non-S classes, payload bytes and counts only (a pass-through check of Python-sent messages in file mode)
		line=$(grep "^cmpN $id rc=" "$f" | head -n 1)
		cl=$(sed -n "s/^cmpN $id rc=[0-9]* classes=//p" "$f" | head -n 1)
		tot=$(sed -n "s/^cmpN-line $id kc_cmp m [A-Za-z0-9]*  *\([0-9][0-9]*\)\/[0-9][0-9]* \[ok\]$/\1/p" "$f" | awk '{ s += $1 } END { printf "%d", s }')
		bad=$(grep "^cmpN-line $id kc_cmp m " "$f" | grep -vc '\[ok\]$')
		k=$(grep -c "^cmpN-line $id kc_cmp m .*\[ok\]$" "$f")
		if [ "$line" = "cmpN $id rc=0 classes=$cl" ] && [ "$bad" = 0 ] && grep -q "^cmpN-line $id kc_cmp: PASS" "$f"; then
			echo "g2 replay $id non-S records compared=$tot"
			if [ "$tot" = 0 ] || [ "$k" = 0 ]; then
				echo "g2 replay $id non-S [FAIL: no non-S class compared]"
				continue
			fi
			if [ "$id" = w1 ]; then
				if grep -q "^cmpN-line w1 kc_cmp m T7  *135/135 \[ok\]" "$f" && grep -q "^cmpN-line w1 kc_cmp m T10  *10/10 \[ok\]" "$f" && grep -q "^cmpN-line w1 kc_cmp m T13  *10/10 \[ok\]" "$f"; then
					echo "g2 replay w1 kc_cmp m T7 135/135, T10 10/10, T13 10/10 (pass-through of Python-sent T messages) [ok]"
				else
					grep "^cmpN-line w1 " "$f" | head -n 14 | sed 's/^/    /'
					echo "g2 replay w1 non-S [FAIL: T7 135/135, T10 10/10 and T13 10/10 are not all [ok]]"
					continue
				fi
			fi
			echo "g2 replay $id classes $cl --p1-only: $k class lines, kc_cmp: PASS [ok]"
		else
			grep "^cmpN-line $id " "$f" | head -n 8 | sed 's/^/    /'
			echo "g2 replay $id non-S [FAIL: kc_cmp --classes $cl --p1-only: '${line:-no line}']"
			continue
		fi
		# the second MCU's records (W1 only): moved out of m.jsonl by the compare job, compared as channel m2 with rule P6
		line=$(grep "^rpi $id " "$f" | head -n 1)
		if [ -n "$line" ] && [ "$(g2_field "$line" ref_m2)" = no ]; then
			# the hand-off reference has no m2: the two guard records were moved out so class C compared the main MCU's alone (checked above)
			if [ "$id" = w1 ] && [ "${G2_W1MODE:-}" = handoff ] && [ "$(g2_field "$line" m2_lines)" = 2 ] && ! grep -q "^cmpM2 $id " "$f"; then
				echo "g2 replay $id rpi guard records: 2 moved from the replay's m.jsonl, class C is the main MCU's alone; m2 not compared (the hand-off has no m2 reference) [ok]"
			else
				echo "g2 replay $id rpi [FAIL: '$line' with no reference m2 (only the W1 hand-off may lack one)]"
				continue
			fi
		elif [ -n "$line" ]; then
			sn=$(sed -n "s/^cmpM2-line $id kc_cmp m2 [A-Za-z0-9]*  *\([0-9][0-9]*\)\/\([0-9][0-9]*\) \[ok\]$/\1 \2/p" "$f" | head -n 1)
			if [ "$(g2_field "$line" m2_lines)" = 2 ] && grep -q "^cmpM2 $id rc=0$" "$f" && [ "$sn" = "2 2" ] && grep -q "^cmpM2-line $id kc_cmp: PASS" "$f"; then
				echo "g2 replay $id rpi guard records: 2 moved from the replay's m.jsonl to m2.jsonl, kc_cmp m2 2/2 and rule P6 [ok]"
			else
				grep "^cmpM2-line $id " "$f" | head -n 6 | sed 's/^/    /'
				echo "g2 replay $id rpi [FAIL: '$line' / m2 compare '$(grep "^cmpM2 $id " "$f" | head -n 1)']"
				continue
			fi
		fi
		[ "$id" = w1 ] || nm=$((nm + 1))
	done
	# the M-class tapes replayed and compared
	if [ "$nm" -ge "$min" ]; then
		echo "g2 replay M-class tapes compared $nm (minimum $min) [ok]"
	elif [ "$(printf '%s\n' $mids | grep -c .)" -gt "$nm" ]; then
		echo "g2 replay M-class tapes compared $nm of $(printf '%s\n' $mids | grep -c .) [FAIL: a tape above did not compare]"
	elif [ "${BRANCH:-0}" = 1 ]; then
		kc_partial "$nm of $min scenarios"
	else
		echo "g2 replay M-class tapes [FAIL: $nm of $min M-class scenarios]"
	fi
	return 0
}

# ------------------------------------------------------------------------------------------------------------------------ stage 3

stage_G2_twin() {
	g2_init
	local kin flips node i=0 rc f line n sum mode good
	local modes=""
	for kin in $G2_KINS; do for flips in $G2_FLIPS; do modes="$modes $kin:$flips"; done; done
	modes=${modes# }
	# the self-tests of the generator and the comparator
	g2_nj "${GP}g2-twin-self" --time 10 -- "$G2_T_TWSELF" > "$G2D/twself.stdout" 2>&1
	rc=$?
	if [ "${DRY:-0}" != 1 ]; then
		if [ "$rc" -eq 0 ] && grep -qx 'twin_gen: self-test ok' "$G2D/twself.stdout" && grep -qx 'twin_cmp: self-test ok' "$G2D/twself.stdout" \
			&& grep -qx 'twin_gen rc=0' "$G2D/twself.stdout" && grep -qx 'twin_cmp rc=0' "$G2D/twself.stdout"; then
			echo "g2 twin self-tests twin_gen: self-test ok, twin_cmp: self-test ok [ok]"
		else
			tail -n 10 "$G2D/twself.stdout" | sed 's/^/    /'
			echo "g2 twin self-tests [FAIL: twin_gen.py or twin_cmp.py --self-test (kc_noble exit $rc)]"
			return 0
		fi
		ssh -o BatchMode=yes jogelab "rm -rf ${G2_TW:?} && mkdir -p $G2_TW" || { echo "g2 twin [FAIL: cannot prepare $G2_TW]"; return 0; }
	fi
	# generation: six noble jobs (one per kinematics and flips mode), two at a time (noble jobs run on jogewindows, 8 cpus each)
	for mode in $modes; do
		kin=${mode%:*}; flips=${mode#*:}
		g2_spawn gen 2 "gen-$kin-$flips" g2_nj "${GP}g2-twin-gen-$kin-$flips" --cpus 8 --mem 6000 --time 25 -- \
			"$(g2_sub "$G2_T_TWGEN" "TW=$G2_TW" "KIN=$kin" "FLIPS=$flips" "CASES=$G2_CASES" "SHARDS=$G2_SHARDS")"
	done
	g2_wait_all
	# replay: six jobs, one per mode, alternating jogelab-vm and beelink (x86-64 glibc, /shared visible), one at a time per node
	for mode in $modes; do
		kin=${mode%:*}; flips=${mode#*:}
		i=$((i + 1)); if [ $((i % 2)) = 1 ]; then node=jogelab-vm; else node=beelink; fi
		if [ "${DRY:-0}" != 1 ]; then
			g2_job_ok "gen-$kin-$flips" "g2 twin generation $kin $flips" || continue
		fi
		g2_spawn "rep-$node" 1 "rep-$kin-$flips" g2_jt "$node" "${GP}g2-rep-$kin-$flips" "kc_replay" \
			"$(g2_sub "$G2_T_TWREP" "TW=$G2_TW" "KIN=$kin" "FLIPS=$flips" "SHARDS=$G2_SHARDS")"
	done
	g2_wait_all
	for mode in $modes; do
		kin=${mode%:*}; flips=${mode#*:}
		[ "${DRY:-0}" = 1 ] || [ "$(cat "$G2D/rep-$kin-$flips.rc" 2> /dev/null)" = 0 ] || { g2_job_ok "rep-$kin-$flips" "g2 twin replay $kin $flips"; continue; }
		g2_spawn cmp 2 "cmp-$kin-$flips" g2_nj "${GP}g2-twin-cmp-$kin-$flips" --time 20 -- \
			"$(g2_sub "$G2_T_TWCMP" "TW=$G2_TW" "KIN=$kin" "FLIPS=$flips" "CASES=$G2_CASES" "SHARDS=$G2_SHARDS")"
	done
	g2_wait_all
	[ "${DRY:-0}" = 1 ] && return 0
	for mode in $modes; do
		kin=${mode%:*}; flips=${mode#*:}
		g2_job_ok "gen-$kin-$flips" "g2 twin $kin $flips generation" || continue
		f=$G2D/gen-$kin-$flips.stdout
		n=$(grep -c "^gen $kin $flips [0-9]* rc=0$" "$f")
		if [ "$n" != "$G2_SHARDS" ] || [ "$(grep -c "^genline [0-9]* twin_gen: kin=$kin flips=$flips cases=$G2_CASES rows=[0-9]* sha256=" "$f")" != "$G2_SHARDS" ]; then
			grep -E '^gen ' "$f" | grep -v ' rc=0$' | head -n 4 | sed 's/^/    /'
			echo "g2 twin $kin $flips [FAIL: $n of $G2_SHARDS shards generated (twin_gen exit non-zero or no summary line per shard)]"
			continue
		fi
		g2_job_ok "rep-$kin-$flips" "g2 twin $kin $flips replay" || continue
		f=$G2D/rep-$kin-$flips.stdout
		n=$(grep -c "^rep $kin $flips [0-9]* rc=0 lines=$G2_CASES errorf=0 dictok=1$" "$f")
		if [ "$n" != "$G2_SHARDS" ]; then
			grep -E '^rep ' "$f" | grep -v " lines=$G2_CASES errorf=0 dictok=1$" | head -n 4 | sed 's/^/    /'
			echo "g2 twin $kin $flips [FAIL: $n of $G2_SHARDS shards replayed with exit 0, $G2_CASES digest lines, errorf=0 and dict_sha256=ok]"
			continue
		fi
		g2_job_ok "cmp-$kin-$flips" "g2 twin $kin $flips twin_cmp" || continue
		f=$G2D/cmp-$kin-$flips.stdout
		good=$(grep -c "^twincmp $kin $flips [0-9]* rc=0 twin_cmp: $G2_CASES cases equal$" "$f")
		if [ "$good" = "$G2_SHARDS" ]; then
			sum=$((good * G2_CASES))
			echo "g2 twin $kin $flips cases=$sum mismatches=0 [ok]"
			echo "g2 twin $kin $flips $G2_SHARDS x 'twin_cmp: $G2_CASES cases equal'; $(grep -h "^gen-bytes $kin $flips " "$G2D/gen-$kin-$flips.stdout" | sed "s/^gen-bytes $kin $flips //; s/tape=/tape bytes /; s/refm=/reference M bytes /"); wall times: gen $(sed -n "s/^gen-secs $kin $flips //p" "$G2D/gen-$kin-$flips.stdout") s (job $(g2_secs "gen-$kin-$flips")), replay $(sed -n "s/^rep-secs $kin $flips //p" "$G2D/rep-$kin-$flips.stdout") s (job $(g2_secs "rep-$kin-$flips") incl. build), compare job $(g2_secs "cmp-$kin-$flips") s [ok]"
		else
			grep "^twincmp $kin $flips " "$f" | grep -v " twin_cmp: $G2_CASES cases equal$" | head -n 4 | sed 's/^/    /'
			echo "g2 twin $kin $flips [FAIL: $good of $G2_SHARDS shards print 'twin_cmp: $G2_CASES cases equal']"
		fi
	done
	return 0
}

# ------------------------------------------------------------------------------------------------------------------------ stage 4

# g2_lto_report <job stdout file>: table lines for the compile-command counts and the two hashes; sets G2_LTO_BAD to 1 when one is wrong
g2_lto_report() {
	local f=$1 l d s n m h1 h2
	G2_LTO_BAD=0
	l=$(grep '^lto chelper-commands=' "$f" | tail -n 1); d=$(grep '^def chelper-commands=' "$f" | tail -n 1); s=$(grep '^sha256 default=' "$f" | tail -n 1)
	n=$(g2_field " $l" chelper-commands); m=$(g2_field " $l" flto-commands)
	if [ "$n" = 8 ] && [ "$m" = 8 ]; then
		echo "g2 lto lto chelper-commands=8 flto-commands=8 [ok]"
	else
		G2_LTO_BAD=1; echo "g2 lto [FAIL: lto twin has ${m:-?} of ${n:-?} flto commands (want 8 of 8)]"
	fi
	n=$(g2_field " $d" chelper-commands); m=$(g2_field " $d" flto-commands)
	if [ "$n" = 8 ] && [ "$m" = 0 ]; then
		echo "g2 lto def chelper-commands=8 flto-commands=0 [ok]"
	else
		G2_LTO_BAD=1; echo "g2 lto [FAIL: default build has ${m:-?} of ${n:-?} flto commands (want 0 of 8)]"
	fi
	h1=$(g2_field " $s" default); h2=$(g2_field " $s" lto)
	if [ -n "$h1" ] && [ -n "$h2" ] && [ "$h1" != "$h2" ]; then
		echo "g2 lto sha256 default=${h1%"${h1#????????????}"} lto=${h2%"${h2#????????????}"} differ [ok]"
	else
		G2_LTO_BAD=1; echo "g2 lto [FAIL: lto twin is the default build (sha256 default=${h1:-none} lto=${h2:-none})]"
	fi
}

stage_G2_lto() {
	g2_init
	local f id exp line cnt=0 sh
	local script
	script="$G2_T_LTO_BUILD
$(g2_sub "$G2_T_LTO_RUN" "TW=$G2_TW" "CASES=$G2_CASES" "SHARDS=$G2_LTO_SHARDS")"
	# the job of stage 1 by its name: its build directory holds both binaries, so nothing is rebuilt
	g2_jt jogelab-vm "${GP}g2-lto" "kc_replay" "$script" > "$G2D/lto4.stdout" 2>&1
	local rc=$?
	[ "${DRY:-0}" = 1 ] && { cat "$G2D/lto4.stdout"; return 0; }
	f=$G2D/lto4.stdout
	if [ "$rc" -ne 0 ]; then
		tail -n 12 "$f" | sed 's/^/    /'
		echo "g2 lto [FAIL: job ${GP}g2-lto exit $rc]"
		return 0
	fi
	g2_lto_report "$f"
	[ "$G2_LTO_BAD" = 0 ] || return 0
	for id in w1 $G2_LTO_SHARDS; do
		if [ "$id" = w1 ]; then exp=1; else exp=$G2_CASES; fi
		line=$(grep "^lto-check $id " "$f" | head -n 1)
		if [ "$(g2_field "$line" default)" != "$exp" ] || [ "$(g2_field "$line" lto)" != "$exp" ]; then
			echo "g2 lto $id [FAIL: $(g2_field "$line" default) digest lines (default) and $(g2_field "$line" lto) (lto), expected $exp]"
		elif [ "$(g2_field "$line" cmp)" != 0 ] || [ "$(g2_field "$line" rc)" != "0/0" ] || ! printf '%s\n' "$line" | grep -q 'errorf=0$'; then
			echo "g2 lto $id [FAIL: '$line']"
		else
			echo "g2 lto $id digest lines equal ($exp lines, default and lto) [ok]"
			cnt=$((cnt + 1))
		fi
	done
	[ "$cnt" = 6 ] && echo "g2 lto digest lines of W1 and 5 twin shards equal the default build's [ok]"
	return 0
}

# ------------------------------------------------------------------------------------------------------------------------ stage 5

stage_G2_aarch64() {
	g2_init
	local ids kin flips mode f id line n bad=0 a64=0
	ids=$(g2_ids | tr '\n' ' '); ids=${ids% }
	g2_spawn a64 1 tapes g2_jt macstudio "${GP}g2-a64-tapes" "kc_replay" "$(g2_sub "$G2_T_A64TAPES" "RUN=$G2_RUN" "REFS=$G2_REFS" "IDS=$ids")"
	for kin in $G2_KINS; do
		for flips in $G2_FLIPS; do
			g2_spawn a64 1 "twin-$kin-$flips" g2_jt macstudio "${GP}g2-a64-$kin-$flips" "kc_replay" \
				"$(g2_sub "$G2_T_A64TWIN" "TW=$G2_TW" "KIN=$kin" "FLIPS=$flips" "CASES=$G2_CASES" "SHARDS=$G2_SHARDS")"
		done
	done
	g2_wait_all
	[ "${DRY:-0}" = 1 ] && return 0
	f=$G2D/tapes.stdout
	if g2_job_ok tapes "g2 aarch64 tapes"; then
		n=0
		for id in $ids; do
			line=$(grep "^a64 $id rc=" "$f" | head -n 1)
			if printf '%s\n' "$line" | grep -q "^a64 $id rc=0 " && [ "$(g2_field "$line" cmp)" = 0 ] && [ "$(g2_field "$line" lines)" = "$(g2_field "$line" expect)" ] \
				&& [ "$(g2_field "$line" lines)" -ge 1 ] 2> /dev/null && printf '%s\n' "$line" | grep -q 'errorf=0 dict_sha256=ok$'; then
				n=$((n + 1))
			else
				echo "g2 aarch64 $id [FAIL: '${line:-no line}' (want exit 0, equal non-empty digest files, errorf=0, dict_sha256=ok)]"
				bad=1
			fi
		done
		if grep -qx 'arch aarch64' "$f" && [ "$n" = "$(printf '%s\n' $ids | grep -c .)" ]; then
			echo "g2 aarch64 $n tapes replayed on macstudio (aarch64), digest files equal x86-64's ($(g2_secs tapes) s) [ok]"
		else
			[ "$bad" = 1 ] || echo "g2 aarch64 tapes [FAIL: $n tapes equal, job not on aarch64?]"
			bad=1
		fi
	else
		bad=1
	fi
	for kin in $G2_KINS; do
		for flips in $G2_FLIPS; do
			g2_job_ok "twin-$kin-$flips" "g2 aarch64 twin $kin $flips" || { bad=1; continue; }
			f=$G2D/twin-$kin-$flips.stdout
			n=$(grep -c "^a64 $kin $flips [0-9]* rc=0 lines=$G2_CASES expect=$G2_CASES cmp=0 errorf=0$" "$f")
			if [ "$n" = "$G2_SHARDS" ] && grep -qx 'arch aarch64' "$f"; then
				echo "g2 aarch64 twin $kin $flips $G2_SHARDS shards, $((G2_SHARDS * G2_CASES)) digest lines equal x86-64's ($(g2_secs "twin-$kin-$flips") s) [ok]"
			else
				grep '^a64 ' "$f" | grep -v " lines=$G2_CASES expect=$G2_CASES cmp=0 errorf=0$" | head -n 4 | sed 's/^/    /'
				echo "g2 aarch64 twin $kin $flips [FAIL: $n of $G2_SHARDS shards equal (exit 0, $G2_CASES lines, cmp 0, errorf=0)]"
				bad=1
			fi
		done
	done
	[ "$bad" = 0 ] && echo "g2 aarch64 digests identical [ok]"
	return 0
}
