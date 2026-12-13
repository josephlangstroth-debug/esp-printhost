# SPDX-License-Identifier: GPL-3.0-only
# Gate G1 (numerics, track P1) of stage 2 plan 1: the stage functions of host/tools/kc_gate.sh. Sourced by the dispatcher, never run. Contract 5.4
# (G1 stage list, report line convention), 4.7 (vectors, streams, recorded inputs), 6.3 (where jobs run) and amendments 3, 56, 67.
#
# The dispatcher owns the argument handling, --only/--force/--branch, GATE_PREFIX and the verdict line; this file defines stage_G1_build,
# stage_G1_unit, stage_G1_vectors, stage_G1_sweep, stage_G1_recorded, stage_G1_aarch64 and stage_G1_lint. The stages paths and old are T0's
# shared kc_stage_paths and kc_stage_old. Every stage prints table lines that end in [ok] or [FAIL: <criterion>] and calls kc_jt, kc_noble, kc_run
# and kc_partial of kc_gate/lib.sh. Every compile, test, reference run and generator is a cluster job; the laptop runs ssh, rsync, git and the text
# filters awk, sed, grep, cmp, wc and sha256sum over files that are already on it.
#
# Test knobs (honoured only with KC_GATE_TEST=1, which the dispatcher checks for KC_SWEEP_SCALE and this file checks again):
#   KC_SWEEP_SCALE=<n>  replaces the sweep sizes of stages 4 and 6 by n inputs, one seed and one dist, and the expected totals with them
#   GATE_BREAK=1        stage 4 flips one hex digit of the first reference line in a temp copy (the comparison must then say mismatch)
#
# Job layout (names start with the prefix GP of the dispatcher): stage 1 ${GP}g1-dict, ${GP}g1-build, ${GP}g1-a64; stage 2 ${GP}g1-build;
# stage 3 ${GP}g1-vec-<section>; stage 4 ${GP}g1-sw-<fn>-a|b (C++; <fn> one of $G1_LIBM_FNS: pow exp log pow2 tan acos), ${GP}g1-swr-<fn>-a|b (glibc 2.39
# reference), ${GP}g1-sw-<pyfn> and ${GP}g1-swp-<pyfn> (CPython shards; <pyfn> one of $G1_PY_FNS), ${GP}g1-sw-pow2cpy; stage 5 ${GP}g1-rec,
# ${GP}g1-rec-ref; stage 6 ${GP}g1-a64, ${GP}g1-a64-<fn>-<variant> (<fn> of $G1_LIBM_FNS);
# stage 7 ${GP}g1-lint. Jobs of one stage run side by side (a small pool per kind of job) and their output goes to $LOG/g1/<job>.stdout.

G1_UNITS="pynum_ libm_ pyvlq_ dict_ cmdenc_ mcusink_ sha256_ numstream_"
G1_VEC_SECTIONS="libm pynum sum round vlq cmd"
G1_LIBM_FNS="pow exp log pow2 tan acos"   # the fma|sse2 streams of stages 4 and 6 (num NU.9 adds tan and acos)
G1_PY_FNS="sum round degrees radians"   # the variant-none streams of stage 4 (C++ against CPython shards; num NU.4 adds degrees and radians)
G1_REC_KINDS="pow2 pow3 sum round log exp mathpow int sqrt radians tan acos degrees"   # num NU.12 adds tan, acos and degrees (all recorded by p12)
declare -gA G1_Q=()   # job class -> names of the jobs started in it (the pool limit counts those that have no .rc file yet)

# ------------------------------------------------------------------------------------------------------------------------ helpers

g1_init() {
	G1D=$LOG/g1
	mkdir -p "$G1D"
	G1_Q=()
}

# a double-quoted copy of $1 for a run string that holds no single quote: backslash, dollar, double quote and backquote get a backslash
g1_dq() {
	local s=$1
	s=${s//\\/\\\\}; s=${s//\$/\\\$}; s=${s//\"/\\\"}; s=${s//\`/\\\`}
	printf '%s' "$s"
}

# g1_spawn <class> <limit> <name> <cmd...>: start <cmd...> in the background once fewer than <limit> jobs of <class> are running; its output goes
# to $G1D/<name>.stdout, its status to <name>.rc, its seconds to <name>.sec. Under --dry-run the command only prints itself, in line.
g1_spawn() {
	local class=$1 limit=$2 name=$3
	shift 3
	if [ "${DRY:-0}" = 1 ]; then "$@"; return 0; fi
	while [ "$(g1_live "$class")" -ge "$limit" ]; do sleep 3; done
	G1_Q[$class]="${G1_Q[$class]:-} $name"
	rm -f "$G1D/$name.rc" "$G1D/$name.sec"
	(
		t0=$SECONDS
		"$@" > "$G1D/$name.stdout" 2>&1
		echo $? > "$G1D/$name.rc.tmp"
		echo $((SECONDS - t0)) > "$G1D/$name.sec"
		mv "$G1D/$name.rc.tmp" "$G1D/$name.rc"
	) &
}
g1_live() {
	local n k=0
	for n in ${G1_Q[$1]:-}; do [ -e "$G1D/$n.rc" ] || k=$((k + 1)); done
	echo "$k"
}
g1_wait_all() { [ "${DRY:-0}" = 1 ] || wait; }

# g1_job_check <name> [<needle>]: a failure line and status 1 unless job <name> exited 0 and its output holds a line starting with <needle>
# (default "stream "): a killed job, a Slurm timeout and a silent job all fail
g1_job_check() {
	local n=$1 needle=${2:-"stream "} rc
	rc=$(cat "$G1D/$n.rc" 2>/dev/null || echo missing)
	if [ "$rc" != 0 ]; then
		echo "g1 job $n [FAIL: exit $rc]"
		tail -n 6 "$G1D/$n.stdout" 2>/dev/null | sed 's/^/    /'
		return 1
	fi
	if ! grep -q "^$needle" "$G1D/$n.stdout"; then
		echo "g1 job $n [FAIL: no output line starting '$needle']"
		return 1
	fi
	return 0
}

# kc_jt on a node, through the environment the helper reads (CPUS and MEM come from its table)
g1_jt_on() { # <node> <name> "<targets>" "<run string>"
	JOGELAB_NODE=$1 kc_jt "$2" "$3" "$4" "$LOG/$2.out"
}

# the test knob: prints the scale (a positive integer) or nothing; status 2 for a bad value
g1_scale() {
	[ "${KC_GATE_TEST:-}" = 1 ] && [ -n "${KC_SWEEP_SCALE:-}" ] || return 0
	case $KC_SWEEP_SCALE in *[!0-9]* | 0*) return 2 ;; esac
	printf '%s' "$KC_SWEEP_SCALE"
}

# the sizes of stages 4 and 6 (contract 4.7, 6.3): the libm functions 25 seeds x 4 dists x 1e7 inputs per function and variant, the $G1_PY_FNS
# 5 seeds x 4 dists x 5e6; KC_SWEEP_SCALE=n makes both one seed, one dist, n inputs. Sets SW_*; status 2 for a bad scale.
g1_sizes() {
	local s
	s=$(g1_scale) || { echo "g1 sizes [FAIL: KC_SWEEP_SCALE='$KC_SWEEP_SCALE' is not a positive integer]"; return 2; }
	if [ -n "$s" ]; then
		SW_N=$s; SW_EXP=$s; SW_DISTS="D0"; SW_RANGES="1-1"
		SW_PN=$s; SW_PEXP=$s; SW_PRANGE="1-1"; SW_SCALED=$s
		echo "g1 sizes scaled down by KC_SWEEP_SCALE=$s (test run, not a verdict) [ok]"
	else
		SW_N=10000000; SW_EXP=1000000000; SW_DISTS="D0 D1 D2 D3"; SW_RANGES="1-13 14-25"
		SW_PN=5000000; SW_PEXP=100000000; SW_PRANGE="1-5"; SW_SCALED=""
	fi
	SW_PDISTS=$SW_DISTS
}

# shell fragment that prints one "<fn> <variant> <dist> <seed>" line per combination
g1_combos() { # <fn> "<variants>" "<dists>" <first>-<last>
	printf 'for v in %s; do for d in %s; do for s in $(seq %s %s); do echo %s $v $d $s; done; done; done' "$2" "$3" "${4%-*}" "${4#*-}" "$1"
}

# The run string (no single quote) of a C++ sweep job: kc_num_stream per combination under xargs -P <par>, every output line prefixed
# "stream <fn> <variant> <dist> <seed> ", the files collected in o/ and printed once at the end.
g1_cpp_run() { # <par> <n> <fn> "<variants>" "<dists>" <range>...
	local par=$1 n=$2 fn=$3 vs=$4 ds=$5 range body r
	shift 5
	body=$(printf './kc_num_stream --fn $1 --variant $2 --dist $3 --seed $4 --n %s --block 1000000 > o/$1.$2.$3.$4.raw && sed s/^/stream\\ $1\\ $2\\ $3\\ $4\\ / o/$1.$2.$3.$4.raw > o/$1.$2.$3.$4.out' "$n")
	r="rm -rf o; mkdir o"
	for range in "$@"; do
		r+="; $(g1_combos "$fn" "$vs" "$ds" "$range") | xargs -r -P $par -n 4 sh -c \"$(g1_dq "$body")\" sh || { echo sweep worker failed; exit 1; }"
	done
	printf '%s; cat o/*.out' "$r"
}

# The command (for kc_noble.sh) of a reference sweep job: kc_libm_ref built once, then run_ref.sh stream per combination under xargs -P 8.
g1_ref_cmd() { # <n> <fn> "<variants>" "<dists>" <range>...
	local n=$1 fn=$2 vs=$3 ds=$4 range body r
	shift 4
	body=$(printf 'sh host/tools/kc_num/run_ref.sh stream --fn $1 --variant $2 --dist $3 --seed $4 --n %s --block 1000000 > $KC_WORK/o/$1.$2.$3.$4.raw && sed s/^/stream\\ $1\\ $2\\ $3\\ $4\\ / $KC_WORK/o/$1.$2.$3.$4.raw > $KC_WORK/o/$1.$2.$3.$4.out' "$n")
	r='sh host/tools/kc_num/run_ref.sh build && rm -rf $KC_WORK/o && mkdir $KC_WORK/o'
	for range in "$@"; do
		r+=" && { $(g1_combos "$fn" "$vs" "$ds" "$range"); } | xargs -r -P 8 -n 4 sh -c '$body' sh"
	done
	printf '%s && cat $KC_WORK/o/*.out' "$r"
}

# ---- set comparison of two files of stream lines on the laptop (awk and wc only; no sort: every line is unique, it carries dist, seed and block)
# lines of file $1 that start with "stream <fn> <variant> "
g1_lines() { awk -v p="stream $2 $3 " 'index($0, p) == 1' "$1"; }
# the sum of the count column (field 7 of "stream <fn> <variant> <dist> <seed> <block-index> <count> <sha256>")
g1_inputs() { awk '{ s += $7 } END { printf "%d\n", s }' "$1"; }
g1_malformed() { awk 'NF != 8 || $7 !~ /^[0-9]+$/ || $8 !~ /^[0-9a-f]+$/ { b++ } END { print b + 0 }' "$1"; }
g1_dups() { awk 'seen[$0]++ { d++ } END { print d + 0 }' "$1"; }
# number of lines of $2 that are not lines of $1 (the first file is told by name, not by NR == FNR: an empty first file would otherwise be read as the second)
g1_missing() { awk 'FILENAME == ARGV[1] { a[$0] = 1; next } !($0 in a) { bad++ } END { print bad + 0 }' "$1" "$2"; }

# g1_compare <what> <fn> <variant> <file A> <file B> <expected inputs> [subset]: the lines of <fn> <variant> in the two files (A = reference or
# x86-64, B = C++ or macstudio) are the same set, every line is unique and well formed, and the summed counts on both sides are the designed
# total (an empty or short side cannot be "equal" to a short other side). With "subset" every line of B must be a line of A (the pow2cpy
# check: CPython's five blocks per combination are the first five of the C++ run's ten) and only B's total is checked against the expectation.
g1_compare() {
	local what=$1 fn=$2 variant=$3 a=$4 b=$5 exp=$6 mode=${7:-} la lb ia ib ma mb lbl bl dup bad t=$G1D/cmp.$$
	case $fn in sum) lbl=py_sum ;; round) lbl=py_round ;; degrees) lbl=py_degrees ;; radians) lbl=py_radians ;; *) lbl=$fn ;; esac
	g1_lines "$a" "$fn" "$variant" > "$t.a"; g1_lines "$b" "$fn" "$variant" > "$t.b"
	la=$(wc -l < "$t.a"); lb=$(wc -l < "$t.b")
	ia=$(g1_inputs "$t.a"); ib=$(g1_inputs "$t.b")
	bl=$lb
	if [ "$ib" != "$exp" ]; then echo "g1 $what $lbl $variant [FAIL: inputs=$ib expected $exp]"; rm -f "$t.a" "$t.b"; return 0; fi
	if [ "$mode" != subset ] && [ "$ia" != "$exp" ]; then echo "g1 $what $lbl $variant [FAIL: inputs=$ia expected $exp (other side)]"; rm -f "$t.a" "$t.b"; return 0; fi
	bad=$(( $(g1_malformed "$t.a") + $(g1_malformed "$t.b") ))
	dup=$(( $(g1_dups "$t.a") + $(g1_dups "$t.b") ))
	if [ "$bad" != 0 ]; then echo "g1 $what $lbl $variant [FAIL: $bad malformed lines]"; rm -f "$t.a" "$t.b"; return 0; fi
	if [ "$dup" != 0 ]; then echo "g1 $what $lbl $variant [FAIL: $dup duplicate lines]"; rm -f "$t.a" "$t.b"; return 0; fi
	mb=$(g1_missing "$t.a" "$t.b")               # lines of B that A does not have
	if [ "$mode" = subset ]; then
		ma=0
	else
		ma=$(g1_missing "$t.b" "$t.a")           # and the other way round
		[ "$la" = "$lb" ] || ma=$((ma + 1))
	fi
	if [ $((ma + mb)) != 0 ]; then
		echo "g1 $what $lbl $variant [FAIL: mismatch $mb lines of the second side are not in the first, $ma the other way ($la and $lb lines)]"
	else
		echo "g1 $what $lbl $variant inputs=$ib blocks=$bl mismatches=0 [ok]"
	fi
	rm -f "$t.a" "$t.b"
}

# an id of the tree under test: HEAD plus the hash of the uncommitted diff (tracked files)
g1_tree_id() { printf '%s %s' "$(git rev-parse HEAD)" "$(git diff HEAD | sha256sum | cut -c1-64)"; }
G1_CACHE=host/test/kc/out/g1   # gitignored (nested host/test/kc/.gitignore): stage 4's C++ lines for a later stage 6 on its own

# ------------------------------------------------------------------------------------------------------------------------ stage 1

stage_G1_build() {
	g1_init
	local skr2 rc dict=host/test/kc/golden/skr2_dict.h
	skr2=$(cd "$ROOT/.." && pwd)/skr2-firmware
	# the dictionary header first (a gitignored file the build and the dict_ and cmdenc_ tests read): a cluster job copies it back
	if [ "${DRY:-0}" = 1 ]; then
		kc_run "$TOOLS/jogelab-py.sh" --name "${GP}g1-dict" --also "$skr2" -- python3 -I host/tools/kc_gen_dict.py "$skr2/klipper.dict"
	else
		kc_run "$TOOLS/jogelab-py.sh" --name "${GP}g1-dict" --also "$skr2" -- python3 -I host/tools/kc_gen_dict.py "$skr2/klipper.dict" > "$LOG/g1-dict.out" 2>&1
		rc=$?
		if [ "$rc" -eq 0 ] && [ -s "$dict" ]; then
			echo "build dictionary header [ok]"
		else
			tail -n 8 "$LOG/g1-dict.out" | sed 's/^/    /'
			echo "build dictionary header [FAIL: kc_gen_dict.py exit $rc or $dict missing]"
			return 0
		fi
	fi
	# then kc_p1_tests and kc_num_stream on jogewindows (musl) and on macstudio (aarch64); the run is a smoke test of the built tool
	g1_spawn w 1 build-x64 g1_jt_on jogewindows "${GP}g1-build" "kc_p1_tests kc_num_stream" "./kc_num_stream --fn fmacheck --n 1000000"
	g1_spawn m 1 build-a64 g1_jt_on macstudio "${GP}g1-a64" "kc_p1_tests kc_num_stream" "./kc_num_stream --fn fmacheck --n 1000000"
	g1_wait_all
	[ "${DRY:-0}" = 1 ] && return 0
	local n label
	for n in build-x64:jogewindows build-a64:macstudio; do
		label=${n#*:}; n=${n%%:*}
		if g1_job_check "$n" fmacheck && grep -qx 'fmacheck n=1000000 mismatches=0' "$G1D/$n.stdout"; then
			echo "build $label kc_p1_tests kc_num_stream [ok]"
		else
			echo "build $label kc_p1_tests kc_num_stream [FAIL: build or smoke test of the job $n]"
		fi
	done
	return 0
}

# ------------------------------------------------------------------------------------------------------------------------ stage 2

stage_G1_unit() {
	g1_init
	local run='for p in '"$G1_UNITS"'; do ./kc_p1_tests $p > u.$p.out 2>&1; r=$?; echo "unit $p rc=$r $(tail -n 1 u.$p.out)"; done'
	if [ "${DRY:-0}" = 1 ]; then g1_jt_on jogewindows "${GP}g1-build" "kc_p1_tests kc_num_stream" "$run"; return 0; fi
	local rc p line
	g1_jt_on jogewindows "${GP}g1-build" "kc_p1_tests kc_num_stream" "$run" > "$G1D/unit.stdout" 2>&1
	rc=$?
	if [ "$rc" -ne 0 ]; then
		grep -E '^(job|kc_jt) .*\[FAIL' "$G1D/unit.stdout"
		echo "unit jogewindows [FAIL: job exit $rc]"
	fi
	for p in $G1_UNITS; do
		line=$(grep "^unit $p rc=" "$G1D/unit.stdout" | head -n 1)
		if printf '%s\n' "$line" | grep -Eq "^unit $p rc=0 [1-9][0-9]* passed, 0 failed, 0 skipped$"; then
			echo "unit $p ${line#unit $p rc=0 } [ok]"
		else
			echo "unit $p [FAIL: '${line:-no line}' (want N passed, 0 failed, 0 skipped with N > 0 and exit 0)]"
		fi
	done
	return 0
}

# ------------------------------------------------------------------------------------------------------------------------ stage 3

stage_G1_vectors() {
	g1_init
	local s cmd
	# the libm section regenerates a discriminator scan (2e7 draws per function, five functions in parallel: five CPUs): its own long job, started
	# first; the others at most 4 at a time
	cmd='sh host/tools/kc_num/run_ref.sh build && python3 host/tools/kc_num/gen_vectors.py --section libm --check'
	g1_spawn vec 4 vec-libm kc_noble --name "${GP}g1-vec-libm" --cpus 5 --time 28 -- "$cmd"
	for s in $G1_VEC_SECTIONS; do
		[ "$s" = libm ] && continue
		g1_spawn vec 4 "vec-$s" kc_noble --name "${GP}g1-vec-$s" --cpus 2 --time 15 -- "python3 host/tools/kc_num/gen_vectors.py --section $s --check"
	done
	g1_wait_all
	if [ "${DRY:-0}" = 1 ]; then kc_run git diff --quiet -- 'host/test/kc/vectors/*.sha256'; return 0; fi
	local okline secs
	for s in $G1_VEC_SECTIONS; do
		secs=$(cat "$G1D/vec-$s.sec" 2>/dev/null || echo "?")
		if g1_job_check "vec-$s" "ok:"; then
			okline=$(grep -m1 '^ok:' "$G1D/vec-$s.stdout")
			echo "g1 vectors $s $okline ($secs s) [ok]"
		else
			echo "g1 vectors $s [FAIL: --check of section $s did not print an ok: line]"
		fi
	done
	# --check regenerates and compares, it never writes: the manifests must be exactly as committed
	if git diff --quiet -- 'host/test/kc/vectors/*.sha256'; then
		echo "g1 vectors manifests unchanged [ok]"
	else
		git diff --stat -- 'host/test/kc/vectors/*.sha256' | sed 's/^/    /'
		echo "g1 vectors manifests [FAIL: vectors/*.sha256 differ from HEAD]"
	fi
	return 0
}

# ------------------------------------------------------------------------------------------------------------------------ stage 4

# One CPython shard run of the task list of <fn> (one of $G1_PY_FNS): jogelab-shard.sh over gen_streams.py batch. The task list and the joined output
# are files of the worktree (the shard tool wants both inside it); host/test/kc/out is gitignored.
g1_shard_run() { # <fn> "<dists>" <first>-<last> <n> <shards>
	local fn=$1 ds=$2 range=$3 n=$4 shards=$5 in out d s
	in=$G1_CACHE/$GP$fn.tasks; out=$G1_CACHE/$GP$fn.out
	if [ "${DRY:-0}" != 1 ]; then
		mkdir -p "$G1_CACHE"
		: > "$in"
		for d in $ds; do
			for s in $(seq "${range%-*}" "${range#*-}"); do printf '%s %s %s %s %s\n' "$fn" "$d" "$s" "$n" 1000000 >> "$in"; done
		done
		rm -f "$out"
	fi
	kc_run "$TOOLS/jogelab-shard.sh" --name "${GP}g1-swp-$fn" --shards "$shards" "$in" "$out" -- python3 host/tools/kc_num/gen_streams.py batch --in '{in}' --out '{out}' || return 1
	[ "${DRY:-0}" = 1 ] || cat "$out"
}

stage_G1_sweep() {
	g1_init
	g1_sizes || return 0
	local fn node r range i=0 shards cpy_body cpy_cmd j bad=0 cpp ref v first=1 tbl=$G1D/sweep.cmp
	# 1. start every job: the C++ halves on jogewindows and jogelab-vm in turn, the glibc 2.39 references and CPython's x**2 in noble, the CPython
	# references of $G1_PY_FNS as shards (contract 6.3: C++ 2, noble 2 and shards 2 at a time; every job is far below the 30-minute cap)
	for fn in $G1_LIBM_FNS; do
		for r in a b; do
			if [ $r = a ]; then range=${SW_RANGES%% *}; else range=${SW_RANGES#* }; [ "$SW_RANGES" = "$range" ] && continue; fi
			i=$((i + 1)); if [ $((i % 2)) = 1 ]; then node=jogewindows; else node=jogelab-vm; fi
			g1_spawn ref 2 "swr-$fn-$r" kc_noble --name "${GP}g1-swr-$fn-$r" --cpus 8 --time 28 -- "$(g1_ref_cmd "$SW_N" "$fn" "fma sse2" "$SW_DISTS" "$range")"
			g1_spawn cpp 2 "sw-$fn-$r" g1_jt_on "$node" "${GP}g1-sw-$fn-$r" kc_num_stream "$(g1_cpp_run '$(nproc)' "$SW_N" "$fn" "fma sse2" "$SW_DISTS" "$range")"
		done
	done
	shards=$(( $(echo $SW_DISTS | wc -w) * (${SW_PRANGE#*-} - ${SW_PRANGE%-*} + 1) ))
	for fn in $G1_PY_FNS; do
		i=$((i + 1)); if [ $((i % 2)) = 1 ]; then node=jogewindows; else node=jogelab-vm; fi
		g1_spawn cpp 2 "sw-$fn" g1_jt_on "$node" "${GP}g1-sw-$fn" kc_num_stream "$(g1_cpp_run '$(nproc)' "$SW_PN" "$fn" none "$SW_DISTS" "$SW_PRANGE")"
		g1_spawn shard 2 "swp-$fn" g1_shard_run "$fn" "$SW_DISTS" "$SW_PRANGE" "$SW_PN" "$shards"
	done
	# CPython's own x**2 against the C++ pow2 fma stream: the noble CPython runs on glibc 2.39 and the node's FMA hardware, so the fma stream is the one
	# it must equal. Its 5e6 inputs per combination are the first five blocks of the C++ run's ten (same seed and dist), so the C++ lines of the
	# pow2 sweep are the reference and no further C++ job is needed.
	cpy_body=$(printf 'python3 host/tools/kc_num/gen_streams.py pow2cpy --dist $1 --seed $2 --n %s --block 1000000 --variant fma > $KC_WORK/o/$1.$2.raw && sed s/^/stream\\ pow2\\ fma\\ $1\\ $2\\ / $KC_WORK/o/$1.$2.raw > $KC_WORK/o/$1.$2.out' "$SW_PN")
	cpy_cmd="rm -rf \$KC_WORK/o && mkdir \$KC_WORK/o && { for d in $SW_DISTS; do for s in \$(seq ${SW_PRANGE%-*} ${SW_PRANGE#*-}); do echo \$d \$s; done; done; } | xargs -r -P 4 -n 2 sh -c '$cpy_body' sh && cat \$KC_WORK/o/*.out"
	g1_spawn ref 2 sw-pow2cpy kc_noble --name "${GP}g1-sw-pow2cpy" --cpus 4 --time 20 -- "$cpy_cmd"
	g1_wait_all
	[ "${DRY:-0}" = 1 ] && return 0

	# 2. every job exited 0 with output (a timeout or a silent job fails), then the lines of each function and variant side by side
	for fn in $G1_LIBM_FNS; do
		for r in a b; do
			[ -e "$G1D/sw-$fn-$r.rc" ] || continue
			g1_job_check "sw-$fn-$r" || bad=1
			g1_job_check "swr-$fn-$r" || bad=1
		done
	done
	for fn in $G1_PY_FNS; do for j in "sw-$fn" "swp-$fn"; do g1_job_check "$j" || bad=1; done; done
	g1_job_check sw-pow2cpy || bad=1
	[ "$bad" = 0 ] || { echo "g1 sweep jobs [FAIL: a job did not exit 0 with output (see above)]"; return 0; }
	echo "g1 sweep jobs: $(ls "$G1D"/sw*.rc | wc -l) jobs exited 0 with output [ok]"
	: > "$tbl"
	for fn in $G1_LIBM_FNS $G1_PY_FNS; do
		cpp=$G1D/cpp.$fn.txt; ref=$G1D/ref.$fn.txt
		case " $G1_PY_FNS " in
			*" $fn "*) grep -h '^stream ' "$G1D/sw-$fn.stdout" > "$cpp"; grep -h '^stream ' "$G1D/swp-$fn.stdout" > "$ref" ;;
			*) : > "$cpp"; : > "$ref"
			   for r in a b; do
				   [ -e "$G1D/sw-$fn-$r.stdout" ] || continue
				   grep -h '^stream ' "$G1D/sw-$fn-$r.stdout" >> "$cpp"
				   grep -h '^stream ' "$G1D/swr-$fn-$r.stdout" >> "$ref"
			   done ;;
		esac
		if [ "${GATE_BREAK:-}" = 1 ] && [ "${KC_GATE_TEST:-}" = 1 ] && [ $first = 1 ]; then
			# a temp copy of the first reference file with one hex digit of its first line flipped: the comparison below must fail
			sed -e '1s/0$/1/' -e t -e '1s/.$/0/' "$ref" > "$ref.broken" && mv "$ref.broken" "$ref"
			echo "g1 sweep GATE_BREAK: one hex digit of the first reference line of $fn flipped (test) [ok]" >> "$tbl"
		fi
		first=0
		case " $G1_PY_FNS " in
			*" $fn "*) g1_compare sweep "$fn" none "$ref" "$cpp" "$SW_PEXP" >> "$tbl" ;;
			*) for v in fma sse2; do g1_compare sweep "$fn" "$v" "$ref" "$cpp" "$SW_EXP" >> "$tbl"; done ;;
		esac
	done
	grep -h '^stream ' "$G1D/sw-pow2cpy.stdout" > "$G1D/cpy.pow2.txt"
	g1_compare sweep pow2 fma "$G1D/cpp.pow2.txt" "$G1D/cpy.pow2.txt" "$SW_PEXP" subset | sed 's/ pow2 fma / pow2cpy fma /' >> "$tbl"
	cat "$tbl"
	# 3. a passed stage keeps its C++ lines for a stage 6 run on its own (the stamp names the tree and the scale)
	if ! grep -q '\[FAIL' "$tbl"; then
		mkdir -p "$G1_CACHE"
		for fn in $G1_LIBM_FNS; do cp "$G1D/cpp.$fn.txt" "$G1_CACHE/cpp.$fn.txt"; done
		printf '%s scale=%s\n' "$(g1_tree_id)" "$SW_SCALED" > "$G1_CACHE/cpp.stamp"
	fi
	return 0
}

# ------------------------------------------------------------------------------------------------------------------------ stage 5

# one kind name per record of a V3 file (blank and # lines skipped, as both tools do); a record without a readable "fn" prints an empty name
g1_kinds() {
	awk 'NF && $0 !~ /^[ \t]*#/ { k = ""; if (match($0, /"fn": *"[a-z0-9]+"/)) { k = substr($0, RSTART, RLENGTH); sub(/^"fn": *"/, "", k); sub(/"$/, "", k) } print k }' "$1"
}
# the lines of section <name> of a job output that is cut by "=== <name> rc=<n>" marker lines
g1_section() { awk -v n="=== $2 " 'index($0, "=== ") == 1 { on = (index($0, n) == 1); next } on' "$1"; }
g1_section_rc() { sed -n "s/^=== $2 rc=//p" "$1" | head -n 1; }

# g1_recorded_compare <recorded jsonl> <its log, exp and mathpow lines> "<extra kinds that must have lines>" [<its tan and acos lines>]: kc_num_stream
# --recorded (C++) and gen_streams.py recorded (CPython 3.12.3 and kc_libm_ref in noble) print one line per record, equal under cmp for every kind of
# the file; the three libm kinds are also checked in the sse2 variant of both (contract 4.7 V3 names both variants), and so are tan and acos when the
# fourth argument names their file (num NU.12: a third section "=== sse2t rc=" in both jobs and the line "g1 recorded sse2 tan acos n=<m>"). The paths
# are relative to the worktree, below host/.
# Every kind of G1_REC_KINDS must have records, whatever the files hold (contract 4.7 V3 checks every kind): the recorded file is produced by the
# code under test, so a record variant that stops patching a site must not be able to turn that kind into "n=0 [ok]" (final review I2). The extra
# kinds of the third argument (the kinds that W1 recorded, which the caller derives) are required on top of the list and are compared like the rest.
g1_recorded_compare() {
	local rec=$1 libm=$2 extra=$3 trig=${4:-} crun nrun k n m t side sec secs="fma sse2" rc nrec kinds
	crun='./kc_num_stream --recorded $HOSTSRC/'"${rec#host/}"' --variant fma > rec.fma 2> rec.err; echo "=== fma rc=$?"; cat rec.fma; '
	crun+='./kc_num_stream --recorded $HOSTSRC/'"${libm#host/}"' --variant sse2 > rec.sse2 2>> rec.err; echo "=== sse2 rc=$?"; cat rec.sse2; '
	nrun='python3 host/tools/kc_num/gen_streams.py recorded --in '"$rec"' > $KC_WORK/r.fma 2> $KC_WORK/r.err; echo "=== fma rc=$?"; cat $KC_WORK/r.fma; '
	nrun+='python3 host/tools/kc_num/gen_streams.py recorded --in '"$libm"' --variant sse2 > $KC_WORK/r.sse2 2>> $KC_WORK/r.err; echo "=== sse2 rc=$?"; cat $KC_WORK/r.sse2; '
	if [ -n "$trig" ]; then
		secs="$secs sse2t"
		crun+='./kc_num_stream --recorded $HOSTSRC/'"${trig#host/}"' --variant sse2 > rec.sse2t 2>> rec.err; echo "=== sse2t rc=$?"; cat rec.sse2t; '
		nrun+='python3 host/tools/kc_num/gen_streams.py recorded --in '"$trig"' --variant sse2 > $KC_WORK/r.sse2t 2>> $KC_WORK/r.err; echo "=== sse2t rc=$?"; cat $KC_WORK/r.sse2t; '
	fi
	crun+='echo "=== err"; cat rec.err'
	nrun+='echo "=== err"; cat $KC_WORK/r.err'
	g1_spawn cpp 1 rec-cpp g1_jt_on jogewindows "${GP}g1-rec" kc_num_stream "$crun"
	g1_spawn ref 1 rec-ref kc_noble --name "${GP}g1-rec-ref" --time 20 -- "$nrun"
	g1_wait_all
	[ "${DRY:-0}" = 1 ] && return 0
	g1_job_check rec-cpp "=== fma rc=" || return 0
	g1_job_check rec-ref "=== fma rc=" || return 0
	g1_kinds "$rec" > "$G1D/rec.kinds"
	g1_kinds "$libm" > "$G1D/rec.kinds.libm"
	nrec=$(wc -l < "$G1D/rec.kinds")
	if [ "$(awk '$0 == "" { b++ } END { print b + 0 }' "$G1D/rec.kinds")" != 0 ]; then
		echo "g1 recorded [FAIL: a record of $rec has no readable fn]"
		return 0
	fi
	for sec in $secs; do
		for side in cpp ref; do
			g1_section "$G1D/rec-$side.stdout" "$sec" | grep -E '^[0-9a-f]{16}$' > "$G1D/rec.$side.$sec"
			rc=$(g1_section_rc "$G1D/rec-$side.stdout" "$sec")
			if [ "$rc" != 0 ]; then
				echo "g1 recorded $side $sec [FAIL: exit status ${rc:-missing}]"
				g1_section "$G1D/rec-$side.stdout" err | head -n 5 | sed 's/^/    /'
				return 0
			fi
		done
	done
	kinds=$G1_REC_KINDS
	for k in $extra; do case " $kinds " in *" $k "*) ;; *) kinds="$kinds $k" ;; esac; done
	for k in $kinds; do
		n=$(awk -v k="$k" '$0 == k { c++ } END { print c + 0 }' "$G1D/rec.kinds")
		if [ "$n" -eq 0 ]; then echo "g1 recorded $k n=0 [FAIL: no recorded $k input]"; continue; fi
		for side in cpp ref; do
			awk -v k="$k" 'NR == FNR { kind[FNR] = $0; next } kind[FNR] == k' "$G1D/rec.kinds" "$G1D/rec.$side.fma" > "$G1D/rec.$side.$k"
		done
		if [ "$(wc -l < "$G1D/rec.cpp.$k")" = "$n" ] && cmp -s "$G1D/rec.cpp.$k" "$G1D/rec.ref.$k"; then
			echo "g1 recorded $k n=$n [ok]"
		else
			echo "g1 recorded $k n=$n [FAIL: C++ and CPython/libm outputs differ (cmp) or the line counts are not $n]"
		fi
	done
	m=$(wc -l < "$G1D/rec.kinds.libm")
	if [ "$(wc -l < "$G1D/rec.cpp.fma")" != "$nrec" ] || [ "$(wc -l < "$G1D/rec.ref.fma")" != "$nrec" ]; then
		echo "g1 recorded [FAIL: an output does not have one line per record ($nrec)]"
	elif [ "$m" -eq 0 ]; then
		echo "g1 recorded sse2 log exp mathpow n=0 [FAIL: no log/exp/mathpow record]"
	elif [ "$(wc -l < "$G1D/rec.cpp.sse2")" = "$m" ] && cmp -s "$G1D/rec.cpp.sse2" "$G1D/rec.ref.sse2"; then
		echo "g1 recorded sse2 log exp mathpow n=$m [ok]"
	else
		echo "g1 recorded sse2 log exp mathpow n=$m [FAIL: C++ and kc_libm_ref sse2 outputs differ (cmp) or the line counts are not $m]"
	fi
	[ -n "$trig" ] || return 0
	t=$(g1_kinds "$trig" | wc -l)
	if [ "$t" -eq 0 ]; then
		echo "g1 recorded sse2 tan acos n=0 [FAIL: no tan/acos record]"
	elif [ "$(wc -l < "$G1D/rec.cpp.sse2t")" = "$t" ] && cmp -s "$G1D/rec.cpp.sse2t" "$G1D/rec.ref.sse2t"; then
		echo "g1 recorded sse2 tan acos n=$t [ok]"
	else
		echo "g1 recorded sse2 tan acos n=$t [FAIL: C++ and kc_libm_ref sse2 outputs differ (cmp) or the line counts are not $t]"
	fi
}

stage_G1_recorded() {
	g1_init
	if [ ! -f host/tools/kc_ref/variants.py ]; then
		if [ "${DRY:-0}" = 1 ]; then echo "(no host/tools/kc_ref/variants.py here: the stage would print the partial line and call kc_partial)"; return 0; fi
		echo "g1 recorded partial (needs host/tools/kc_ref/variants.py from P0) [ok]"
		kc_partial "recorded"
		return $?
	fi
	# one record run per committed scenario (every one of the corpus; the W1 run alone does not reach the E, pressure advance, M204, M220, M221 and G92 sites),
	# written on the cluster below $R; the recorded.jsonl files come back by rsync and are joined in scenario-id order
	local R=/shared/home/hpc/ratos-esp/kc/work/${GP}g1-rec rc rec=host/test/kc/golden/num/recorded.jsonl libm=host/test/kc/golden/num/recorded_libm.jsonl trig=host/test/kc/golden/num/recorded_trig.jsonl extra k f cnt
	if [ "${DRY:-0}" = 1 ]; then
		kc_run bash host/tools/kc_ref/kc_ref_all.sh host/test/kc/scenarios "$R" --variant record --tag g1rec --jobs 4
		echo "+ rsync recorded.jsonl of every scenario from $R, cat them in id order into $rec"
		g1_recorded_compare "$rec" "$libm" "" "$trig"
		return 0
	fi
	kc_run bash host/tools/kc_ref/kc_ref_all.sh host/test/kc/scenarios "$R" --variant record --tag g1rec --jobs 4 > "$G1D/refall.out" 2>&1
	rc=$?
	tail -n 3 "$G1D/refall.out"
	if [ "$rc" -ne 0 ] || ! grep -q "^kc_ref_all: $KC_CORPUS_N ok, 0 failed" "$G1D/refall.out"; then
		echo "g1 recorded [FAIL: kc_ref_all.sh --variant record exit $rc, not $KC_CORPUS_N ok]"
		return 0
	fi
	rm -rf "$G1D/rec"; mkdir -p "$G1D/rec" "$(dirname "$rec")"
	rsync -a -e "ssh -o BatchMode=yes" --include='*/' --include='recorded.jsonl' --exclude='*' "jogelab:$R/" "$G1D/rec/" || { echo "g1 recorded [FAIL: rsync of the recorded.jsonl files]"; return 0; }
	cnt=$(ls "$G1D"/rec/*/recorded.jsonl 2>/dev/null | wc -l)
	if [ "$cnt" != "$KC_CORPUS_N" ] || [ ! -s "$G1D/rec/w1/recorded.jsonl" ]; then
		echo "g1 recorded [FAIL: $cnt of $KC_CORPUS_N recorded.jsonl files, w1 present: $([ -s "$G1D/rec/w1/recorded.jsonl" ] && echo yes || echo no)]"
		return 0
	fi
	( export LC_ALL=C; cat "$G1D"/rec/*/recorded.jsonl > "$rec" )
	grep -E '"fn": *"(log|exp|mathpow)"' "$rec" > "$libm" || : > "$libm"
	grep -E '"fn": *"(tan|acos)"' "$rec" > "$trig" || : > "$trig"   # num NU.12: the sse2 pass of tan and acos
	echo "g1 recorded $cnt scenario files, $(wc -l < "$rec") records in $rec [ok]"
	# every kind of G1_REC_KINDS must have lines (g1_recorded_compare requires that unconditionally); the kinds that W1 recorded are an extra check on top
	# (P0.10's test), derived from the file under test and therefore never the list that decides which kinds are required
	extra=$(g1_kinds "$G1D/rec/w1/recorded.jsonl" | awk 'NF && !seen[$0]++' | tr '\n' ' ')
	g1_recorded_compare "$rec" "$libm" "$extra" "$trig"
	return 0
}

# ------------------------------------------------------------------------------------------------------------------------ stage 6

# the stage 4 lines of <fn> of this run, else those a stage 4 run kept for this tree and scale
g1_x86_file() {
	local f=$G1D/cpp.$1.txt
	if [ -s "$f" ]; then echo "$f"; return 0; fi
	if [ -s "$G1_CACHE/cpp.$1.txt" ] && [ "$(cat "$G1_CACHE/cpp.stamp" 2>/dev/null)" = "$(g1_tree_id) scale=$SW_SCALED" ]; then
		echo "$G1_CACHE/cpp.$1.txt"; return 0
	fi
	return 1
}

stage_G1_aarch64() {
	g1_init
	g1_sizes || return 0
	local fn v run name range x86 a64 p line
	# libm_ and pynum_ of kc_p1_tests and the fma self-check of Q15 (kc_fma against the node's std::fma on 1e8 inputs), one job on macstudio
	run='for p in libm_ pynum_; do ./kc_p1_tests $p > u.$p.out 2>&1; r=$?; echo "unit $p rc=$r $(tail -n 1 u.$p.out)"; done; '
	run+='./kc_num_stream --fn fmacheck --n 100000000 > fm.out 2>&1; echo "fmrc=$?"; cat fm.out'
	g1_spawn a64 2 a64-unit g1_jt_on macstudio "${GP}g1-a64" "kc_p1_tests kc_num_stream" "$run"
	# stage 4's libm streams on macstudio, one job per function and variant; the seed halves 1-13 and 14-25 are two xargs -P 5 runs in the job
	for fn in $G1_LIBM_FNS; do
		for v in fma sse2; do
			g1_spawn a64 2 "a64-$fn-$v" g1_jt_on macstudio "${GP}g1-a64-$fn-$v" kc_num_stream "$(g1_cpp_run 5 "$SW_N" "$fn" "$v" "$SW_DISTS" $SW_RANGES)"
		done
	done
	g1_wait_all
	[ "${DRY:-0}" = 1 ] && return 0
	g1_job_check a64-unit "unit " || return 0
	for p in libm_ pynum_; do
		line=$(grep "^unit $p rc=" "$G1D/a64-unit.stdout" | head -n 1)
		if printf '%s\n' "$line" | grep -Eq "^unit $p rc=0 [1-9][0-9]* passed, 0 failed, 0 skipped$"; then
			echo "aarch64 $p ${line#unit $p rc=0 } [ok]"
		else
			echo "aarch64 $p [FAIL: '${line:-no line}' (want N passed, 0 failed, 0 skipped with N > 0 and exit 0)]"
		fi
	done
	if grep -qx 'fmrc=0' "$G1D/a64-unit.stdout" && [ "$(grep -c '^fmacheck ' "$G1D/a64-unit.stdout")" = 1 ] \
		&& grep -qx 'fmacheck n=100000000 mismatches=0' "$G1D/a64-unit.stdout"; then
		echo "aarch64 fmacheck n=100000000 mismatches=0 [ok]"
	else
		echo "aarch64 fmacheck [FAIL: fmacheck: the line 'fmacheck n=100000000 mismatches=0' is missing or another n or mismatches count was printed]"
	fi
	for fn in $G1_LIBM_FNS; do
		for v in fma sse2; do
			name=a64-$fn-$v
			g1_job_check "$name" || continue
			a64=$G1D/$name.lines; grep -h '^stream ' "$G1D/$name.stdout" > "$a64"
			if x86=$(g1_x86_file "$fn"); then
				g1_compare aarch64 "$fn" "$v" "$x86" "$a64" "$SW_EXP"
			else
				echo "g1 aarch64 $fn $v [FAIL: no stage 4 lines for $fn (run stage 4 first, in this run or on this tree)]"
			fi
		done
	done
	return 0
}

# ------------------------------------------------------------------------------------------------------------------------ stage 7

stage_G1_lint() {
	g1_init
	# the lint of the numeric sites, self-test first, in one noble job (CPython 3.12.3: the lint needs f-string tokens), then the header
	# of the owner path scan against line 1 of the table (contract 9 T0.6; $KC_INPUTS/owner holds the owner's printer.cfg)
	g1_spawn lint 1 lint kc_noble --name "${GP}g1-lint" --time 10 -- 'python3 -I host/tools/kc_num/numerics_lint.py --self-test && python3 -I host/tools/kc_num/numerics_lint.py && echo "modules-header $([ "$(python3 -I host/tools/kc_num/numerics_lint.py --modules --owner-cfg $KC_INPUTS/owner)" = "$(head -n 1 host/tools/kc_num/numerics_sites.txt)" ] && echo equal || echo differ)"'
	g1_wait_all
	[ "${DRY:-0}" = 1 ] && return 0
	local st ok
	st=$(grep '^numerics_lint: self-test checks passed' "$G1D/lint.stdout" | head -n 1)
	ok=$(grep '^numerics_lint: ok (' "$G1D/lint.stdout" | tail -n 1)
	if g1_job_check lint "numerics_lint: " && [ -n "$st" ] && [ -n "$ok" ]; then
		echo "lint self-test ${st#numerics_lint: } [ok]"
		echo "lint ${ok#numerics_lint: } [ok]"
	else
		echo "lint [FAIL: numerics_lint.py --self-test or the check did not end ok (see the job output in $G1D/lint.stdout)]"
	fi
	if grep -q '^modules-header equal$' "$G1D/lint.stdout"; then
		echo "g1 lint modules header equals the owner path scan [ok]"
	else
		echo "g1 lint modules header differs [FAIL: modules header differs from the table]"
	fi
	return 0
}
