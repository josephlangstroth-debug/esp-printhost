# SPDX-License-Identifier: GPL-3.0-only
# Gate G0 of stage 2 "kc" (track P0): the reference harness and the comparator. Sourced by host/tools/kc_gate.sh, never run. Contract 5.4 (G0),
# 4.5, 6.2 and amendments 37, 42, 49, 50, 60, 61, 64, 65, 79, 83. Stages 1 to 8 are defined here; the stages 9 (paths) and 10 (old) are shared (lib.sh).
#
# Where things run. Every Python, Klipper and comparison step is a cluster job: kc_noble.sh (noble sandbox: Klipper, cffi, greenlet) and
# jogelab-py.sh (plain stdlib Python). The laptop runs ssh, rsync, git, the two T0 shell self-tests and text filters (sed, awk, grep, sort, cmp,
# diff, ln, find): it never computes a hash, a comparison or a reference.
#
# Work directory (the cluster): GW=/shared/home/hpc/ratos-esp/kc/work/kc-g0, the SAME for every job prefix and every track: it is deliberately not
# derived from ${GP}. run1 is the committed reference and its m.jsonl bytes cannot be regenerated (the arrival position `fo`), so the merged-tree
# gate (--track m, prefix s2-m-) must find, and keep, the run1 of the branch gate instead of making a new one that the manifest rejects. GW holds
# run1, run2, run3 (stage 3), screen, t4 (stage 4), rnd (stage 6) and sens (stage 7); only the job names carry the prefix. Controller ruling (P0.12): the references are NOT copied to the laptop (about 0.8 GB, and kc_noble.sh and jogelab-test.sh
# copy host/test/kc / host/ into a fresh directory for every new job name). Stage 3 makes host/test/kc/ref a symbolic link to $GW/run1 (it dangles
# on the laptop, where nothing reads a reference; rsync -a carries the link, so a job reads the references on the shared filesystem). The tapes
# stay real files in host/test/kc/tape/<id>.tape.jsonl (about 20 MB). Both are gitignored (host/test/kc/.gitignore).
# Output lines of a stage end in [ok] or [FAIL: <criterion>] (lib.sh protocol); the lines of a job that are not table lines are only used here.

G0_CL=/shared/home/hpc/ratos-esp/kc
G0_SSH="ssh -o BatchMode=yes -o ConnectTimeout=15 -o ServerAliveInterval=15"
G0_EXPECT=$KC_CORPUS_N               # the scenario count: lib.sh (contract 8.4, D38)

g0_gw() { printf '%s/work/kc-g0\n' "$G0_CL"; }

# the scenario ids on the laptop, sorted bytewise, from the file names only (find, sed, sort: text filters; kc_scn.py list is the checked source)
g0_ids() { find host/test/kc/scenarios -type f -name '*.json' | sed 's|.*/||; s|\.json$||' | LC_ALL=C sort; }

# g0_run <outfile> <cmd...>: print "+ <cmd>"; under --dry-run stop there, else run it with stdout and stderr in <outfile>
g0_run() {
	local out=$1; shift
	echo "+ $*"
	[ "${DRY:-0}" = 1 ] && return 0
	"$@" > "$out" 2>&1
}

# g0_nj <job name> <kc_noble.sh arguments after --name, ending in -- '<script>'>: one noble job, its output in $LOG/<job name>.out;
# a non-zero exit prints a [FAIL] line with the log tail and returns the status
g0_nj() {
	local name=$1 rc; shift
	if [ "${DRY:-0}" = 1 ]; then kc_noble --name "$name" "$@"; return 0; fi
	echo "+ job $name"
	bash host/tools/kc_ref/kc_noble.sh --name "$name" "$@" > "$LOG/$name.out" 2>&1
	rc=$?
	if [ "$rc" -ne 0 ]; then
		echo "job $name: exit $rc [FAIL: job $name exit $rc]"
		tail -n 15 "$LOG/$name.out" | sed 's/^/    /'
	fi
	return "$rc"
}

# g0_sec <file> <marker>: the lines a job printed between <marker>-begin and <marker>-end
g0_sec() { sed -n "/^$2-begin\$/,/^$2-end\$/p" "$1" | sed '1d;$d'; }

# ---- the text that runs inside the sandbox (POSIX sh = dash) --------------------------------------------------------------------------
# G0_PRE is the start of every noble script: it writes a small Python helper and shell functions below $KC_WORK and sources them. Python
# strings in it use double quotes only. Worker scripts that xargs starts re-source $KC_WORK/fn.sh (dash cannot export functions).
IFS= read -r -d '' G0_PRE <<'EOS'
export GW KC_WORK KC_INPUTS
cat > $KC_WORK/g0h.py <<'PYEOF'
import json, sys
mode, path = sys.argv[1], sys.argv[2]
d = json.load(open(path))
if mode == "channels":
    ch = list(d["channels"])
    if "e" in ch:
        ch += [c for c in ("cfg", "obj") if c not in ch]
    print(",".join(ch))
elif mode == "mchannels":
    print(",".join(c for c in d["channels"] if c in ("m", "m2")))
elif mode == "dict":
    print(d["dict"])
elif mode == "strip":
    d.get("expect", {}).pop("class_sizes", None)
    json.dump(d, open(sys.argv[3], "w"))
elif mode == "numexcl":
    for k, v in d.items():
        if isinstance(v, dict) and isinstance(v.get("numeric_exclusion"), str) and v["numeric_exclusion"]:
            print(k)
PYEOF
cat > $KC_WORK/fn.sh <<'FNEOF'
scn() { find host/test/kc/scenarios -type f -name "$1.json"; }
ids() { python host/tools/kc_ref/kc_scn.py list host/test/kc/scenarios; }
chans() { python $KC_WORK/g0h.py channels "$(scn "$1")"; }
mchans() { python $KC_WORK/g0h.py mchannels "$(scn "$1")"; }
dictof() { python $KC_WORK/g0h.py dict "$(scn "$1")"; }
FNEOF
. $KC_WORK/fn.sh
mkdir -p $KC_WORK/out
EOS

# stage 3, the 56 comparisons (one sandbox start)
IFS= read -r -d '' G0_VCMP <<'EOS'
rm -f $KC_WORK/out/vc.* ; mkdir -p $KC_WORK/out/vc ; rm -f $KC_WORK/out/vc/*
cat > $KC_WORK/w.sh <<'WEOF'
. $KC_WORK/fn.sh
id=$1; n=$2
python host/tools/kc_cmp/kc_cmp.py compare --ref $GW/run1/$id --got $GW/run$n/$id --channels $(chans $id) > $KC_WORK/out/vc/$id.$n.txt 2>&1
echo $? > $KC_WORK/out/vc/$id.$n.rc
WEOF
for id in $(ids); do echo $id 2; echo $id 3; done | xargs -P 4 -L 1 sh $KC_WORK/w.sh
echo vcmp-begin
for f in $KC_WORK/out/vc/*.rc; do b=${f##*/}; b=${b%.rc}; rc=$(cat $f); echo "vcmp $b rc=$rc"; [ "$rc" = 0 ] || tail -n 4 $KC_WORK/out/vc/$b.txt | sed "s/^/vcmpdetail $b /"; done
echo vcmp-end
EOS

# stage 4, one screening job: $SEL is the grep that selects the ids (the M scenarios, the H and P scenarios, or the others)
IFS= read -r -d '' G0_REAL <<'EOS'
[ -n "${RESET:-}" ] && rm -rf $GW/screen
mkdir -p $GW/screen
rm -f $KC_WORK/out/screen-* $KC_WORK/out/screen.rc
cat > $KC_WORK/w.sh <<'WEOF'
. $KC_WORK/fn.sh
id=$1
python host/tools/kc_ref/screen.py --scenario $(scn $id) --ref $GW/run1/$id --seeds 1-5 --jitter-ms 30 --out $GW/screen/$id > $KC_WORK/out/screen-$id.log 2>&1
echo "$id $?" >> $KC_WORK/out/screen.rc
WEOF
# one at a time: kc_ref rebuilds the private /home/pi of the job on every run, so two screens in one job would delete each other's files
ids | grep $SEL | xargs -P 1 -n 1 sh $KC_WORK/w.sh
echo real-begin
for f in $KC_WORK/out/screen-*.log; do cat $f; done
sed 's/^/screen-rc /' $KC_WORK/out/screen.rc
echo real-end
EOS

# stage 4, the R4 comparison
IFS= read -r -d '' G0_R4 <<'EOS'
set -e
D=$KC_INPUTS/dict/skr2.dict
rm -rf $GW/t4 && mkdir -p $GW/t4 && PYTHONPATH=$KC_INPUTS/klipper/klippy python host/tools/kc_ref/deframe.py --serial $KC_INPUTS/baseline/t4.serial --dict $D --out $GW/t4/m.jsonl --as-m --first-c 45
python host/tools/kc_cmp/kc_chan.py normalise --dir $GW/t4 --dict $D
set +e
python host/tools/kc_cmp/kc_cmp.py compare --ref $GW/run1/w1 --got $GW/t4 --p1-only --channels m > $KC_WORK/out/r4.txt 2>&1
echo "r4 rc=$?"
echo r4-begin
cat $KC_WORK/out/r4.txt
echo r4-end
EOS

# stage 5, the round trip of every scenario
IFS= read -r -d '' G0_RT <<'EOS'
rm -f $KC_WORK/out/rt-*
cat > $KC_WORK/w.sh <<'WEOF'
id=$1
python host/tools/kc_ref/roundtrip.py --ref $GW/run1/$id --dict $KC_INPUTS/dict/skr2.dict --rpi-dict $KC_INPUTS/dict/linux.dict > $KC_WORK/out/rt-$id.log 2>&1
echo "$id $?" >> $KC_WORK/out/rt-all.rc
WEOF
rm -f $KC_WORK/out/rt-all.rc
ids | xargs -P 4 -n 1 sh $KC_WORK/w.sh
echo rt-begin
for f in $KC_WORK/out/rt-*.log; do cat $f; done
sed 's/^/rt-rc /' $KC_WORK/out/rt-all.rc
echo rt-end
EOS

# stage 6, the rounding rules against the real baselines. A copy of every scenario without expect.class_sizes is run (a flag-overridden run is
# otherwise held to the sizes of the default run, P0.4), with the G-code file of W1 beside it.
IFS= read -r -d '' G0_RND <<'EOS'
set -e
D=$KC_INPUTS/dict/skr2.dict
R=$GW/rnd
rm -rf $R && mkdir -p $R/scn
cp host/test/kc/scenarios/w/w1.gcode $R/scn/
for b in t4 gap0.02 gap0.5 gap2.0; do
  mkdir -p $R/base-$b
  PYTHONPATH=$KC_INPUTS/klipper/klippy python host/tools/kc_ref/deframe.py --serial $KC_INPUTS/baseline/$b.serial --dict $D --out $R/base-$b/m.jsonl --as-m --first-c 45
  python host/tools/kc_cmp/kc_chan.py normalise --dir $R/base-$b --dict $D
done
set +e
echo rnd-begin
for pair in w1:t4 w1_r2f0.5:t4 w1_r2f2.5:t4 w1_gap0.02:gap0.02 w1_gap0.5:gap0.5 w1_gap2.0:gap2.0; do
  id=${pair%%:*}; b=${pair#*:}
  python $KC_WORK/g0h.py strip "$(scn $id)" $R/scn/$id.json
  for rule in exact ms; do
    python host/tools/kc_ref/kc_ref.py --scenario $R/scn/$id.json --out $R/$rule --channels m --feed-rounding $rule > $R/$rule-$id.log 2>&1 \
      && python host/tools/kc_cmp/kc_chan.py normalise --dir $R/$rule/$id --dict $D >> $R/$rule-$id.log 2>&1 \
      && python host/tools/kc_cmp/kc_cmp.py compare --ref $R/$rule/$id --got $R/base-$b --p1-only --channels m --diff-count > $R/$rule-$id.cmp 2>&1
    n=$(sed -n 's/^diff-lines \([0-9][0-9]*\)$/\1/p' $R/$rule-$id.cmp 2>/dev/null | head -n 1)
    echo "rnd $id $b $rule ${n:-ERR}"
    [ -n "$n" ] || tail -n 3 $R/$rule-$id.log | sed "s/^/rnddetail $id $rule /"
  done
done
echo rnd-end
EOS

# stage 7, one variant: the first scenario (w1) alone builds the variant tree, then the rest run four at a time
IFS= read -r -d '' G0_SENS <<'EOS'
O=$GW/sens/$V
rm -rf $O && mkdir -p $O && rm -f $KC_WORK/out/sens-*
cat > $KC_WORK/w.sh <<'WEOF'
. $KC_WORK/fn.sh
id=$1
f=$(scn $id); ch=$(mchans $id); d=$(dictof $id)
python host/tools/kc_ref/kc_ref.py --scenario $f --out $O --channels $ch --variant $V > $KC_WORK/out/sens-$id.txt 2>&1
rr=$?
cr=-
if [ $rr -eq 0 ]; then
  python host/tools/kc_cmp/kc_chan.py normalise --dir $O/$id --dict $KC_INPUTS/dict/$d.dict >> $KC_WORK/out/sens-$id.txt 2>&1 \
    && python host/tools/kc_cmp/kc_cmp.py compare --ref $GW/run1/$id --got $O/$id --channels $ch >> $KC_WORK/out/sens-$id.txt 2>&1
  cr=$?
fi
echo "$id run=$rr cmp=$cr" > $KC_WORK/out/sens-$id.res
WEOF
export O V
sh $KC_WORK/w.sh w1
# one at a time: kc_ref rebuilds the private /home/pi of the job on every run, so two runs in one job would delete each other's files
ids | grep -vx w1 | xargs -P 1 -n 1 sh $KC_WORK/w.sh
python host/tools/kc_ref/screen.py summarize --committed host/test/kc/acceptance.json > $KC_WORK/out/status.txt
# the ids whose acceptance.json entry carries a numeric_exclusion note (contract 5.5, D33): their variant differences are informational
python $KC_WORK/g0h.py numexcl host/test/kc/acceptance.json > $KC_WORK/out/numexcl.txt
echo sens-begin
for id in $(ids); do
  r=$(cat $KC_WORK/out/sens-$id.res 2>/dev/null || echo "$id run=missing cmp=-")
  s=$(sed -n "s/^committed $id //p" $KC_WORK/out/status.txt)
  grep -qxF "$id" $KC_WORK/out/numexcl.txt && s=excluded
  echo "sens $V $r ${s:-unknown}"
  case $r in *run=0\ cmp=0) ;; *) tail -n 3 $KC_WORK/out/sens-$id.txt 2>/dev/null | sed "s/^/sensdetail $V $id /" ;; esac
done
echo sens-end
EOS

# ---- stage 1: inputs --------------------------------------------------------------------------------------------------------------------
stage_G0_inputs() {
	local out rc last log=$LOG/${GP}g0-inputs.out n
	echo "+ bash host/tools/kc_ref/setup_inputs.sh --check"
	if [ "${DRY:-0}" != 1 ]; then
		out=$(bash host/tools/kc_ref/setup_inputs.sh --check 2>&1); rc=$?
		last=$(printf '%s\n' "$out" | tail -n 1)
		if [ "$rc" -eq 0 ] && printf '%s\n' "$last" | grep -q '^setup_inputs: ok'; then
			echo "inputs setup_inputs --check: $last [ok]"
		else
			printf '%s\n' "$out" | tail -n 10 | sed 's/^/    /'
			echo "inputs setup_inputs --check [FAIL: exit $rc]"
		fi
	fi
	g0_nj "${GP}g0-inputs" --sync host/third_party/klipper_chelper --sync host/third_party/klipper_libm -- "$G0_PRE
echo manifest-begin
python host/tools/kc_cmp/kc_cmp.py manifest --check --inputs \$KC_INPUTS
echo \"manifest rc=\$?\"
echo manifest-end
echo ids-begin
python host/tools/kc_ref/kc_scn.py list host/test/kc/scenarios
echo ids-end"
	rc=$?
	[ "${DRY:-0}" = 1 ] && return 0
	[ "$rc" -eq 0 ] || return 0
	g0_sec "$log" manifest | sed -n '/^manifest rc=/!p' | grep -v '^manifest: ok' | head -n 10 | sed 's/^/    /'
	last=$(g0_sec "$log" manifest | grep '^manifest: ' | tail -n 1)
	# a manifest line "ok" passes only with 0 unchecked keys (kc_manifest_unchecked, contract Changes 26): a key that cannot be checked is not a pass
	if g0_sec "$log" manifest | grep -qx 'manifest rc=0' && printf '%s\n' "$last" | grep -q '^manifest: ok' && kc_manifest_unchecked "$last" > /dev/null; then
		echo "inputs $last [ok]"
	else
		echo "inputs manifest --check [FAIL: ${last:-no manifest line}]"
	fi
	kc_corpus_check inputs
	n=$(g0_sec "$log" ids | grep -c .)
	if [ "$n" -eq "$G0_EXPECT" ]; then
		echo "inputs kc_scn list: $n scenario ids [ok]"
	else
		echo "inputs kc_scn list [FAIL: $n scenario ids, expected $G0_EXPECT]"
	fi
}

# ---- stage 2: selftest ------------------------------------------------------------------------------------------------------------------
# g0_selftest_one <test_*.py>: one noble job for one kc_ref test file; the verdict goes to $LOG/<job>.verdict ("ok" or the last line)
g0_selftest_one() {
	local f=$1 stem job last
	stem=${f%.py}; stem=${stem#test_}
	job=${GP}g0-self-$stem
	bash host/tools/kc_ref/kc_noble.sh --name "$job" --cpus 2 --time 25 -- "python -m unittest discover -s host/tools/kc_ref -p \"$f\"" > "$LOG/$job.out" 2>&1
	last=$(grep -v '^[[:space:]]*$' "$LOG/$job.out" | tail -n 1)
	printf '%s\n' "$last" > "$LOG/$job.verdict"
}

# The verdicts of the T0 safety-net runs (T0.12). Pure: they read a file and print one line that ends in [ok] or [FAIL: ...]. The label is the short
# name of the check; an [ok] line prints the wanted line after "g0 selftest" (prefixed by "<label>: " when the wanted line does not start with the label).
g0_ok_line() {  # <label> <wanted line>
	case $2 in
		"$1"*) echo "g0 selftest $2 [ok]" ;;
		*) echo "g0 selftest $1: $2 [ok]" ;;
	esac
}
# g0_verdict_last <label> <file> <wanted last line>: [ok] when the last non-blank line of <file> is exactly the wanted line
g0_verdict_last() {
	local last
	last=$(grep -v '^[[:space:]]*$' "$2" 2>/dev/null | tail -n 1)
	if [ "$last" = "$3" ]; then
		g0_ok_line "$1" "$3"
	else
		echo "g0 selftest $1 [FAIL: last line '$last']"
	fi
}
# g0_verdict_has <label> <file> <wanted line>: [ok] when <file> holds the wanted line exactly (a missing file holds none)
g0_verdict_has() {
	if [ -f "$2" ] && grep -Fxq -e "$3" "$2"; then
		g0_ok_line "$1" "$3"
	else
		echo "g0 selftest $1 [FAIL: no line '$3']"
	fi
}
# g0_exes_verdict <file>: the last line "test-exes: <names>" of <file> (the names of the test executables the build wrote to kc_test_exes.txt) must
# list at least one name (an absent line or an empty list fails), every name must be a key of KC_EXE_GATES (lib.sh), and every key must be listed
# (contract 9 T0.12 item 5, Changes 51; the checks run in this order).
g0_exes_verdict() {
	local line names n e k found list=
	line=$(grep '^test-exes:' "$1" 2>/dev/null | tail -n 1)
	names=$(printf '%s\n' "${line#test-exes:}" | tr -s ' \t' '\n' | grep -v '^$')
	if [ -z "$line" ] || [ -z "$names" ]; then
		echo "g0 selftest test executables [FAIL: no test-exes line or no names]"
		return 0
	fi
	for n in $names; do
		found=0
		for e in $KC_EXE_GATES; do [ "${e%%=*}" = "$n" ] && found=1; done
		if [ "$found" -eq 0 ]; then
			echo "g0 selftest test executables [FAIL: $n is named by no gate]"
			return 0
		fi
		list="$list${list:+ }$n"
	done
	for e in $KC_EXE_GATES; do
		k=${e%%=*}
		found=0
		for n in $names; do [ "$n" = "$k" ] && found=1; done
		if [ "$found" -eq 0 ]; then
			echo "g0 selftest test executables [FAIL: $k is named by a gate but not built]"
			return 0
		fi
	done
	echo "g0 selftest test executables: $list each named by a gate [ok]"
}
# g0_local_test <label> <wanted last line> <command...>: runs a laptop self-test script (bash, compiles nothing) and judges its last line
g0_local_test() {
	local label=$1 want=$2 out rc f
	shift 2
	f=$LOG/${GP}g0-local-$(printf '%s' "$label" | tr -c 'A-Za-z0-9' '-').out
	out=$("$@" 2>&1); rc=$?
	printf '%s\n' "$out" > "$f"
	if [ "$rc" -ne 0 ]; then
		printf '%s\n' "$out" | tail -n 8 | sed 's/^/    /'
		echo "g0 selftest $label [FAIL: exit $rc, last line '$(grep -v '^[[:space:]]*$' "$f" | tail -n 1)']"
		return 0
	fi
	g0_verdict_last "$label" "$f" "$want"
}

stage_G0_selftest() {
	local f files nfiles job last out rc skr2 t0pid dictpid
	files=$(cd host/tools/kc_ref && ls test_*.py | LC_ALL=C sort)
	nfiles=$(printf '%s\n' "$files" | grep -c .)
	skr2=$(cd "$ROOT/.." && pwd)/skr2-firmware   # the firmware directory beside the worktrees, as g1.sh computes it
	if [ "${DRY:-0}" = 1 ]; then
		echo "+ jogelab-py.sh --name ${GP}g0-self-cmp --no-back -- python3 -I -m unittest discover -s host/tools/kc_cmp -p test_*.py"
		echo "+ jogelab-py.sh --name ${GP}g0-self-neg --no-back -- python3 -I host/tools/kc_cmp/kc_cmp.py neg-suite"
		for f in $files; do echo "+ kc_noble.sh --name ${GP}g0-self-$(printf %s "${f%.py}" | sed s/^test_//) --cpus 2 --time 25 -- python -m unittest discover -s host/tools/kc_ref -p $f"; done
		echo "+ bash host/tools/kc_gate/test_check_paths.sh"
		echo "+ bash host/tools/kc_gate/test_gate.sh"
		kc_jt "${GP}g0-t0" kc_t0_tests 'sh $HOSTSRC/test/kc/t0/run_registry_checks.sh ./kc_t0_tests; echo "test-exes: $(tr "\n" " " < kc_test_exes.txt)"' "$LOG/${GP}g0-t0.out"
		echo "+ bash host/tools/kc_gate/test_paths_lint.sh"
		echo "+ jogelab-py.sh --name ${GP}g0-self-dict --also $skr2 -- python3 -I -m unittest discover -s host/tools/kc_gate -p test_gen_dict.py"
		echo "+ bash host/tools/kc_gate/test_cc_check.sh"
		return 0
	fi
	if [ "$nfiles" -ne "$KC_REF_TEST_FILES_N" ]; then
		echo "selftest kc_ref [FAIL: $nfiles test files in host/tools/kc_ref, expected $KC_REF_TEST_FILES_N]"
		return 0
	fi
	# the kc_ref sandbox jobs, one per test file, four at a time, in the background; the other checks run meanwhile
	export -f g0_selftest_one
	export LOG GP
	( printf '%s\n' "$files" | xargs -P 4 -n 1 bash -c 'g0_selftest_one "$0"' ) &
	local bgpid=$!

	# T0.12: the registry job (a C++ build and run on the default node) and the dictionary generator test run in the background as well
	( kc_jt "${GP}g0-t0" kc_t0_tests 'sh $HOSTSRC/test/kc/t0/run_registry_checks.sh ./kc_t0_tests; echo "test-exes: $(tr "\n" " " < kc_test_exes.txt)"' "$LOG/${GP}g0-t0.out" > "$LOG/${GP}g0-t0.run" 2>&1 ) &
	t0pid=$!
	( "$TOOLS/jogelab-py.sh" --name "${GP}g0-self-dict" --also "$skr2" -- python3 -I -m unittest discover -s host/tools/kc_gate -p 'test_gen_dict.py' > "$LOG/${GP}g0-self-dict.out" 2> "$LOG/${GP}g0-self-dict.err"; echo $? > "$LOG/${GP}g0-self-dict.rc" ) &
	dictpid=$!

	job=${GP}g0-self-cmp
	"$TOOLS/jogelab-py.sh" --name "$job" --no-back -- python3 -I -m unittest discover -s host/tools/kc_cmp -p 'test_*.py' > "$LOG/$job.out" 2> "$LOG/$job.err"
	rc=$?
	last=$(grep -v '^[[:space:]]*$' "$LOG/$job.out" | tail -n 1)
	if [ "$rc" -eq 0 ] && [ "$last" = OK ]; then
		echo "selftest kc_cmp unit tests: $(grep -h '^Ran ' "$LOG/$job.out" | tail -n 1) OK [ok]"
	else
		tail -n 12 "$LOG/$job.out" | sed 's/^/    /'
		echo "selftest kc_cmp unit tests [FAIL: exit $rc, last line '$last']"
	fi

	job=${GP}g0-self-neg
	"$TOOLS/jogelab-py.sh" --name "$job" --no-back -- python3 -I host/tools/kc_cmp/kc_cmp.py neg-suite > "$LOG/$job.out" 2> "$LOG/$job.err"
	rc=$?
	last=$(grep -v '^[[:space:]]*$' "$LOG/$job.out" | tail -n 1)
	if [ "$rc" -eq 0 ] && [ "$last" = "neg-suite: ok ($KC_NEG_N mutations rejected, self-compare pass)" ]; then
		echo "selftest $last [ok]"
	else
		tail -n 12 "$LOG/$job.out" | sed 's/^/    /'
		echo "selftest neg-suite [FAIL: exit $rc, last line '$last']"
	fi

	out=$(bash host/tools/kc_gate/test_check_paths.sh 2>&1); rc=$?
	last=$(printf '%s\n' "$out" | tail -n 1)
	if [ "$rc" -eq 0 ] && printf '%s\n' "$last" | grep -q '^check_paths tests: ok ('; then
		echo "selftest $last [ok]"
	else
		printf '%s\n' "$out" | tail -n 8 | sed 's/^/    /'
		echo "selftest test_check_paths.sh [FAIL: exit $rc, last line '$last']"
	fi
	out=$(bash host/tools/kc_gate/test_gate.sh 2>&1); rc=$?
	last=$(printf '%s\n' "$out" | tail -n 1)
	if [ "$rc" -eq 0 ] && printf '%s\n' "$last" | grep -q '^gate tests: ok ('; then
		echo "selftest $last [ok]"
	else
		printf '%s\n' "$out" | tail -n 8 | sed 's/^/    /'
		echo "selftest test_gate.sh [FAIL: exit $rc, last line '$last']"
	fi

	# T0.12: the safety nets of T0 as standing runs (registry checks and the test executables, paths lint, gen_dict, cc_check)
	g0_local_test "paths lint tests" "paths lint tests: ok (7 checks)" bash host/tools/kc_gate/test_paths_lint.sh
	g0_local_test "cc_check tests" "cc_check tests: ok (4 cases)" bash host/tools/kc_gate/test_cc_check.sh
	wait "$t0pid"
	g0_verdict_has registry "$LOG/${GP}g0-t0.run" "registry checks: ok (5)"
	g0_exes_verdict "$LOG/${GP}g0-t0.run"
	wait "$dictpid"
	rc=$(cat "$LOG/${GP}g0-self-dict.rc" 2>/dev/null || echo "none")
	if [ "$rc" = 0 ]; then
		g0_verdict_last test_gen_dict.py "$LOG/${GP}g0-self-dict.out" OK
	else
		tail -n 12 "$LOG/${GP}g0-self-dict.out" 2>/dev/null | sed 's/^/    /'
		echo "g0 selftest test_gen_dict.py [FAIL: job exit $rc]"
	fi

	wait "$bgpid"
	for f in $files; do
		job=${GP}g0-self-$(printf '%s' "${f%.py}" | sed 's/^test_//')
		last=$(cat "$LOG/$job.verdict" 2>/dev/null || echo "no verdict")
		if [ "$last" = OK ]; then
			echo "selftest kc_ref $f: $(grep -h '^Ran ' "$LOG/$job.out" | tail -n 1) OK [ok]"
		else
			tail -n 12 "$LOG/$job.out" 2>/dev/null | sed 's/^/    /'
			echo "selftest kc_ref $f [FAIL: last line '$last']"
		fi
	done
}

# ---- stage 3: virtual ---------------------------------------------------------------------------------------------------------------------
# g0_run1_probe_text <GW>: the remote snippet of g0_run1_state on one line (POSIX sh, text tests only). It prints one of: absent, complete,
# incomplete <ids>, missing <ids>; a run1 that exists but is not a directory ends with status 3 (unreadable for the caller).
g0_run1_probe_text() {
	local ids t
	ids=$(g0_ids | tr '\n' ' ')
	t="d=$1/run1; if [ ! -e \"\$d\" ] && [ ! -L \"\$d\" ]; then echo absent; exit 0; fi; [ -d \"\$d\" ] || exit 3; inc=; mis=; "
	t="${t}for id in $ids; do if [ -d \"\$d/\$id\" ]; then "
	t="${t}[ -f \"\$d/\$id/m.jsonl\" ] && [ -f \"\$d/\$id/meta.json\" ] && [ -f \"\$d/\$id/t.tape.jsonl\" ] || inc=\"\$inc \$id\"; "
	t="${t}else mis=\"\$mis \$id\"; fi; done; "
	t="${t}if [ -n \"\$inc\" ]; then echo \"incomplete\$inc\"; elif [ -n \"\$mis\" ]; then echo \"missing\$mis\"; else echo complete; fi"
	printf '%s' "$t"
}

# g0_run1_state <GW>: the state of <GW>/run1 against the scenario ids on the laptop, one ssh, printed as exactly one of
#   complete | absent | missing <ids> | incomplete <ids> | unreadable
# complete: every id has m.jsonl, meta.json and t.tape.jsonl below run1; absent: there is no run1; missing: run1 exists, every directory of an id is
# complete and some ids have no directory; incomplete: an id directory lacks a file; unreadable: the ssh status was not 0 (or the answer is none of
# the above), so nothing can be said about run1.
g0_run1_state() {
	local out rc
	out=$($G0_SSH jogelab "$(g0_run1_probe_text "$1")" 2> /dev/null < /dev/null)
	rc=$?
	if [ "$rc" -ne 0 ]; then echo unreadable; return 0; fi
	case $out in
		complete | absent | "missing "* | "incomplete "*) printf '%s\n' "$out" ;;
		*) echo unreadable ;;
	esac
}

# g0_run1_move_text <GW>: the remote snippet that sets run1 aside: it prints the name it chose (the first free run1.prev.<date>, then -2, -3, ...) and
# then moves run1 to it; its status is that of mv
g0_run1_move_text() {
	local t
	t="cd $1 || exit 1; b=run1.prev.\$(date +%Y%m%d); n=\$b; i=2; "
	t="${t}while [ -e \"\$n\" ] || [ -L \"\$n\" ]; do n=\$b-\$i; i=\$((i + 1)); done; echo \"\$n\"; mv run1 \"\$n\""
	printf '%s' "$t"
}

# g0_run1_prepare <GW>: the run-1 decision of stage 3; prints the stage's run-1 line. Returns 0 = run 1 must now be generated, 10 = the existing run1
# is kept, 1 = a [FAIL line was printed.
# run1 is the committed reference (host/test/kc/ref links to it and refs.sha256 hashes its files), and its m.jsonl is not byte-reproducible: the raw
# arrival position `fo` of a record across the queues is thread timing, so a regenerated run1 can never equal the committed hash and stage 8 would
# fail. A complete run1 is therefore kept (runs 2 and 3 are compared with it); --force (FORCE=1) sets it aside as run1.prev.<date> first and then
# regenerates it, after which the controller re-keys. Any state but complete or absent is a FAIL without --force, and an unreadable cluster is a FAIL
# whatever FORCE is: nothing is moved or regenerated then. Under DRY the probe command (with FORCE=1 also the move command) is printed instead of
# run, and 0 is returned.
g0_run1_prepare() {
	local GW=$1 st mvout n rc
	if [ "${DRY:-0}" = 1 ]; then
		echo "+ $G0_SSH jogelab $(g0_run1_probe_text "$GW")"
		[ "${FORCE:-0}" = 1 ] && echo "+ $G0_SSH jogelab $(g0_run1_move_text "$GW")"
		return 0
	fi
	st=$(g0_run1_state "$GW")
	case $st in
		unreadable)
			echo "virtual run 1 [FAIL: run1 is unreadable: the ssh probe of $GW/run1 failed or gave no usable answer; nothing was moved or regenerated]"
			return 1 ;;
		absent) return 0 ;;
		complete)
			if [ "${FORCE:-0}" != 1 ]; then
				echo "virtual run 1: the $G0_EXPECT references of $GW/run1 are kept (--force regenerates them) [ok]"
				return 10
			fi ;;
		*)
			if [ "${FORCE:-0}" != 1 ]; then
				echo "virtual run 1 [FAIL: run1 is $st: repair it, add the ids with kc_ref_all.sh --only, or pass --force]"
				return 1
			fi ;;
	esac
	# --force and a run1 that exists: set it aside on the cluster before anything replaces a directory of it
	mvout=$($G0_SSH jogelab "$(g0_run1_move_text "$GW")" 2> /dev/null < /dev/null)
	rc=$?
	n=$(printf '%s\n' "$mvout" | sed -n '1p')
	case $n in run1.prev.*) ;; *) n=run1.prev.$(date +%Y%m%d) ;; esac
	if [ "$rc" -ne 0 ]; then
		echo "virtual run 1 [FAIL: cannot move run1 to $n]"
		return 1
	fi
	echo "virtual run 1: previous run1 kept as $n [ok]"
	return 0
}

stage_G0_virtual() {
	local GW r log id total=0 s last n bad fl batches=0 rc
	GW=$(g0_gw)
	for r in 1 2 3; do
		log=$LOG/virtual-r$r.out
		if [ "$r" = 1 ]; then
			g0_run1_prepare "$GW"
			rc=$?
			case $rc in
				10) continue ;;
				1) return 0 ;;
			esac
		fi
		g0_run "$log" bash host/tools/kc_ref/kc_ref_all.sh host/test/kc/scenarios "$GW/run$r" --jobs 4 --tag "r$r"
		batches=$((batches + 1))
		[ "${DRY:-0}" = 1 ] && continue
		last=$(tail -n 1 "$log")
		if [ "$(printf '%s\n' "$last" | sed -n "s/^kc_ref_all: $G0_EXPECT ok, 0 failed, [0-9]* s\$/yes/p")" = yes ]; then
			s=$(printf '%s\n' "$last" | sed 's/.*, \([0-9]*\) s$/\1/')
			total=$((total + s))
			echo "virtual run $r: $last [ok]"
		else
			grep 'FAIL' "$log" | head -n 8 | sed 's/^/    /'
			echo "virtual run $r [FAIL: batch runner ended '$last']"
			return 0
		fi
	done
	g0_nj "${GP}g0-vcmp" --cpus 4 --mem 6000 --time 15 -- "GW=$GW
$G0_PRE
$G0_VCMP"
	[ "${DRY:-0}" = 1 ] && { echo "+ ln -sfn $GW/run1 host/test/kc/ref"; echo "+ rsync of every t.tape.jsonl into host/test/kc/tape/<id>.tape.jsonl"; return 0; }
	log=$LOG/${GP}g0-vcmp.out
	bad=0
	for id in $(g0_ids); do
		fl=0
		for n in 2 3; do
			if ! g0_sec "$log" vcmp | grep -qx "vcmp $id.$n rc=0"; then
				fl=1
				g0_sec "$log" vcmp | grep "^vcmpdetail $id.$n " | sed 's/^vcmpdetail /    /'
				echo "virtual $id [FAIL: run $n differs from run 1 ($(g0_sec "$log" vcmp | grep "^vcmp $id.$n " | sed 's/^vcmp [^ ]* //' | head -n 1))]"
			fi
		done
		[ "$fl" = 0 ] && echo "virtual $id 3 runs identical [ok]"
	done
	# the throughput line (Q9): one batch of G0_EXPECT jobs per run that was made
	echo "virtual throughput: $((batches * G0_EXPECT)) runs in $total s at jobs=4 [ok]"
	# the references stay on the cluster: host/test/kc/ref is a link to run1 (it dangles on the laptop); the tapes come back as real files
	if [ -d host/test/kc/ref ] && [ ! -L host/test/kc/ref ]; then
		echo "virtual refs [FAIL: host/test/kc/ref is a directory, not a link; remove it]"
		return 0
	fi
	ln -sfn "$GW/run1" host/test/kc/ref
	echo "virtual host/test/kc/ref -> $GW/run1 [ok]"
	mkdir -p host/test/kc/tape
	n=0
	for id in $(g0_ids); do
		if $G0_SSH jogelab test -f "$GW/run1/$id/t.tape.jsonl" && rsync -a -e "$G0_SSH" "jogelab:$GW/run1/$id/t.tape.jsonl" "host/test/kc/tape/$id.tape.jsonl"; then
			n=$((n + 1))
		else
			echo "virtual tape $id [FAIL: cannot copy $GW/run1/$id/t.tape.jsonl]"
		fi
	done
	if [ "$n" -eq "$G0_EXPECT" ]; then
		echo "virtual $n tapes in host/test/kc/tape [ok]"
	else
		echo "virtual tapes [FAIL: $n of $G0_EXPECT tapes copied]"
	fi
}

# ---- stage 4: real ------------------------------------------------------------------------------------------------------------------------
# g0_acc_compare <acc dir>: the acceptance comparison of stage 4 over the fetched output of the acc job (<acc dir>/ids.txt, acc.lines,
# committed.lines, acceptance.json); returns 1 after a FAIL line that ends the stage (contract Changes 13)
g0_acc_compare() {
	local ACC=$1 pairs n ids_sorted bad id w1
	# the acceptance summary must cover exactly the ids of kc_scn.py list (first-run and compare path alike)
	pairs=$(sed -n 's/^acceptance \([^ ]*\) \(accepted\|excluded\) \[ok\]$/\1 \2/p' "$ACC/acc.lines" 2>/dev/null | LC_ALL=C sort)
	n=$(printf '%s\n' "$pairs" | grep -c .)
	ids_sorted=$(LC_ALL=C sort "$ACC/ids.txt" 2>/dev/null)
	if [ "$n" -ne "$G0_EXPECT" ] || [ "$(printf '%s\n' "$pairs" | cut -d' ' -f1)" != "$ids_sorted" ]; then
		echo "real acceptance [FAIL: $n of $G0_EXPECT scenarios screened]"
		return 1
	fi
	if [ ! -f host/test/kc/acceptance.json ]; then
		cp "$ACC/acceptance.json" host/test/kc/acceptance.json
		echo "real host/test/kc/acceptance.json written from this run (first run) [ok]"
	else
		bad=$(diff <(sed -n 's/^committed \(.*\)$/\1/p' "$ACC/committed.lines" | LC_ALL=C sort) <(printf '%s\n' "$pairs") | sed -n 's/^[<>] \([^ ]*\) .*/\1/p' | LC_ALL=C sort -u)
		if [ -n "$bad" ]; then
			for id in $bad; do echo "real acceptance [FAIL: acceptance verdict differs: $id]"; done
			return 1
		fi
		echo "real committed acceptance.json verdicts equal this run's [ok]"
	fi
	sed -n 's/^acceptance \([^ ]*\) \(accepted\|excluded\) \[ok\]$/acceptance \1 \2 [ok]/p' "$ACC/acc.lines"
	w1=$(printf '%s\n' "$pairs" | sed -n 's/^w1 //p')
	if [ "$w1" = accepted ]; then
		echo "real w1 accepted [ok]"
	else
		echo "real w1 [FAIL: w1 not accepted]"
	fi
	return 0
}

stage_G0_real() {
	local GW job log id k ACC d
	GW=$(g0_gw)
	# three screening jobs (contract 8.5): m (40 ids), hp (22 ids) and cw (the 12 others), so that no job comes near its 25 minutes
	for job in m hp cw; do
		local sel='^m[0-9]' reset=1    # the first job clears the screens of an earlier run: a stale screen.json must never stand in for a dead job
		[ "$job" = hp ] && { sel='^[hp][0-9]'; reset=; }
		[ "$job" = cw ] && { sel='-v ^[mhp][0-9]'; reset=; }
		g0_nj "${GP}g0-real-$job" --cpus 4 --time 25 -- "GW=$GW
SEL='$sel'
RESET='$reset'
$G0_PRE
$G0_REAL" || return 0
		[ "${DRY:-0}" = 1 ] && continue
		log=$LOG/${GP}g0-real-$job.out
		g0_sec "$log" real | grep '^screen '
		for id in $(g0_sec "$log" real | sed -n 's/^screen-rc \([^ ]*\) .*/\1/p'); do
			k=$(g0_sec "$log" real | grep -c "^screen $id seed [0-9]* ")
			d=$(g0_sec "$log" real | sed -n "s/^screen-rc $id //p")
			[ "$d" = 0 ] || echo "real $id [FAIL: screen.py exit $d]"
			[ "$k" -eq 5 ] || echo "real $id [FAIL: $k of 5 seeds screened]"
		done
	done
	ACC=host/test/kc/out/${GP}g0-acc
	if [ "${DRY:-0}" != 1 ]; then rm -rf "$ACC"; fi
	g0_nj "${GP}g0-acc" --fetch "out:$ROOT/$ACC" -- "GW=$GW
rm -rf \$KC_WORK/out/*
mkdir -p \$KC_WORK/out
python host/tools/kc_ref/kc_scn.py list host/test/kc/scenarios > \$KC_WORK/out/ids.txt && python host/tools/kc_ref/screen.py summarize --screens \$GW/screen --out \$KC_WORK/out/acceptance.json > \$KC_WORK/out/acc.lines && cat \$KC_WORK/out/acc.lines
rc=\$?
if [ -f host/test/kc/acceptance.json ]; then python host/tools/kc_ref/screen.py summarize --committed host/test/kc/acceptance.json > \$KC_WORK/out/committed.lines || rc=1; fi
exit \$rc" || return 0
	g0_nj "${GP}g0-r4" -- "GW=$GW
$G0_PRE
$G0_R4" || return 0
	[ "${DRY:-0}" = 1 ] && return 0

	g0_acc_compare "$ACC" || return 0
	log=$LOG/${GP}g0-r4.out
	if g0_sec "$log" r4 | grep -q '^kc_cmp: PASS' && grep -q '^r4 rc=0$' "$log"; then
		echo "real w1 vs R4 t4.serial class-equal [ok]"
	else
		g0_sec "$log" r4 | head -n 12 | sed 's/^/    /'
		echo "real w1 vs R4 t4.serial [FAIL: not class-equal, SPEC 11 call 4 applies]"
	fi
}

# ---- stage 5: roundtrip -----------------------------------------------------------------------------------------------------------------
stage_G0_roundtrip() {
	local GW log id n nm
	GW=$(g0_gw)
	g0_nj "${GP}g0-rt" --cpus 4 --time 10 -- "GW=$GW
$G0_PRE
$G0_RT" || return 0
	[ "${DRY:-0}" = 1 ] && return 0
	log=$LOG/${GP}g0-rt.out
	g0_sec "$log" rt | grep '^roundtrip '
	n=$(g0_sec "$log" rt | grep -c '^roundtrip .* \[ok\]$')
	if [ "$n" -ne "$G0_EXPECT" ]; then
		echo "roundtrip [FAIL: $n of $G0_EXPECT scenarios round-tripped]"
	fi
	nm=$(g0_sec "$log" rt | grep -c '^roundtrip w1: 215 + 2 python messages')   # a count read to the end, never grep -q (Changes 79): its early exit can kill sed (141)
	if ! [ "${nm:-0}" -gt 0 ]; then
		echo "roundtrip w1 [FAIL: the line '215 + 2 python messages' is missing]"
	fi
}

# ---- stage 6: rounding ------------------------------------------------------------------------------------------------------------------
stage_G0_rounding() {
	local GW log pair id b e m k=0 worse="" better="" f2 flag=0
	GW=$(g0_gw)
	g0_nj "${GP}g0-rnd" --cpus 4 --time 15 -- "GW=$GW
$G0_PRE
$G0_RND" || return 0
	[ "${DRY:-0}" = 1 ] && return 0
	log=$LOG/${GP}g0-rnd.out
	for pair in w1:t4 w1_r2f0.5:t4 w1_r2f2.5:t4 w1_gap0.02:gap0.02 w1_gap0.5:gap0.5 w1_gap2.0:gap2.0; do
		id=${pair%%:*}; b=${pair#*:}
		e=$(g0_sec "$log" rnd | sed -n "s/^rnd $id $b exact \(.*\)\$/\1/p" | head -n 1)
		m=$(g0_sec "$log" rnd | sed -n "s/^rnd $id $b ms \(.*\)\$/\1/p" | head -n 1)
		case $e$m in
			*ERR* | "")
				g0_sec "$log" rnd | grep "^rnddetail $id " | sed 's/^rnddetail /    /'
				echo "rounding $id [FAIL: no diff-lines value (exact '${e:-none}', ms '${m:-none}') against $b.serial]"
				flag=1; continue ;;
		esac
		k=$((k + 1))
		echo "rounding $id exact: $e differing lines, ms: $m differing lines [ok]"
		[ "$m" -lt "$e" ] && [ -z "$better" ] && better=$id
		case $id in w1_gap0.5) f2=3 ;; *) f2=0 ;; esac
		[ "$e" -gt "$f2" ] && [ -z "$worse" ] && worse=$id
	done
	[ "$flag" = 1 ] && return 0
	if [ -n "$better" ]; then
		echo "rounding verdict [FAIL: ms better on $better]"
	elif [ "$k" -ne 6 ]; then
		echo "rounding verdict [FAIL: $k of 6 baselines]"
	elif [ -n "$worse" ]; then
		echo "rounding verdict [FAIL: exact rule worse than F2 on $worse]"
	else
		echo "rounding verdict: exact <= ms on $k of 6 baselines [ok]"
	fi
}

# ---- stage 7: sensitivity ---------------------------------------------------------------------------------------------------------------
# g0_sens_one <variant>: one noble job
g0_sens_one() {
	local v=$1 GW
	GW=$(g0_gw)
	bash host/tools/kc_ref/kc_noble.sh --name "${GP}g0-sens-$v" --cpus 4 --time 25 -- "GW=$GW
V=$v
$G0_PRE
$G0_SENS" > "$LOG/${GP}g0-sens-$v.out" 2>&1
	echo $? > "$LOG/${GP}g0-sens-$v.rc"
}

# g0_sens_judge <variant> <log>: the verdict lines of one variant from the sens section of its job log; an id whose word is "excluded" (accepted
# false, or a numeric_exclusion note: G0_SENS) is informational (contract Changes 13)
g0_sens_judge() {
	local v=$1 log=$2 id r1 r2 s kind
	g0_sec "$log" sens | grep "^sens $v " | while read -r _ _ id r1 r2 s; do
		case "$r1 $r2" in
			"run=0 cmp=0") kind=equals ;;
			*) kind="differs ($r1 $r2)" ;;
		esac
		if [ "$kind" = equals ]; then
			if [ "$s" = excluded ]; then echo "sensitivity $id $v equals base (excluded, informational) [ok]"; else echo "sensitivity $id $v equals base [ok]"; fi
		elif [ "$s" = excluded ]; then
			echo "sensitivity $id $v $kind from base (excluded, informational) [ok]"
		else
			g0_sec "$log" sens | grep "^sensdetail $v $id " | sed 's/^sensdetail [^ ]* /    /'
			echo "sensitivity $id $v [FAIL: $v $kind from base on $id ($s)]"
		fi
	done
}

stage_G0_sensitivity() {
	local v log n
	local variants="fma pow2mul sumnaive all record"
	if [ "${DRY:-0}" = 1 ]; then
		for v in $variants; do echo "+ kc_noble.sh --name ${GP}g0-sens-$v --cpus 4 --time 25 -- <variant $v, every scenario, compare m and m2 against run1>"; done
		return 0
	fi
	if [ ! -f host/test/kc/acceptance.json ]; then
		echo "sensitivity [FAIL: host/test/kc/acceptance.json is missing (stage 4 writes it)]"
		return 0
	fi
	export -f g0_sens_one g0_gw
	export LOG GP G0_CL G0_PRE G0_SENS
	rm -f "$LOG"/${GP}g0-sens-*.rc
	printf '%s\n' $variants | xargs -P 2 -n 1 bash -c 'g0_sens_one "$0"'
	for v in $variants; do
		log=$LOG/${GP}g0-sens-$v.out
		if [ "$(cat "$LOG/${GP}g0-sens-$v.rc" 2>/dev/null)" != 0 ]; then
			tail -n 12 "$log" | sed 's/^/    /'
			echo "sensitivity $v [FAIL: job ${GP}g0-sens-$v exit $(cat "$LOG/${GP}g0-sens-$v.rc" 2>/dev/null || echo none)]"
			continue
		fi
		n=$(g0_sec "$log" sens | grep -c "^sens $v ")
		if [ "$n" -ne "$G0_EXPECT" ]; then
			echo "sensitivity $v [FAIL: $n of $G0_EXPECT scenarios ran]"
			continue
		fi
		g0_sens_judge "$v" "$log"
	done
}

# ---- stage 8: manifest --------------------------------------------------------------------------------------------------------------------
# The manifest operation runs on the job's own copy of host/test/kc/refs.sha256 (the layout of a manifest is derived from its path:
# <host>/test/kc/refs.sha256; a copy below $KC_WORK/out would look for ref/, tape/ and scenarios/ there), and the result is copied to
# $KC_WORK/out for --fetch; the committed file on the laptop is never touched.
stage_G0_manifest() {
	local M=host/test/kc/out/${GP}g0-manifest
	if [ "${DRY:-0}" != 1 ]; then rm -rf "$M"; fi
	g0_nj "${GP}g0-manifest" --sync host/third_party/klipper_chelper --sync host/third_party/klipper_libm --fetch "out:$ROOT/$M" -- "rm -rf \$KC_WORK/out/*
mkdir -p \$KC_WORK/out
python host/tools/kc_cmp/kc_cmp.py manifest --update --inputs \$KC_INPUTS && cp host/test/kc/refs.sha256 \$KC_WORK/out/refs.sha256" || return 0
	[ "${DRY:-0}" = 1 ] && { echo "+ cmp host/test/kc/refs.sha256 $M/refs.sha256"; return 0; }
	if cmp -s host/test/kc/refs.sha256 "$M/refs.sha256"; then
		echo "manifest update byte-identical [ok]"
	else
		diff host/test/kc/refs.sha256 "$M/refs.sha256" | head -n 10 | sed 's/^/    /'
		echo "manifest update [FAIL: refs.sha256 differs after --update]"
	fi
}
