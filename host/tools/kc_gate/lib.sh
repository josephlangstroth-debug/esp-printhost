# SPDX-License-Identifier: GPL-3.0-only
# Stage tables and helpers of the kc gate dispatcher (host/tools/kc_gate.sh). Sourced, never run. Contract 5.4 and amendments 3, 45, 50, 54, 56.
#
# Stage protocol. KC_STAGES_<G> below lists the stage names of gate <G> in the order of contract 5.4. A gate script
# host/tools/kc_gate/<g0|g1|g2|g3|g4|g5|g6|g7|gchip>.sh defines one function stage_<G>_<name> per stage that is not shared (stage_G0_inputs, stage_GCH_qemu).
# It prints table lines that end in [ok] or [FAIL: <criterion>]. The stages `paths` and `old` are shared and implemented here
# (kc_stage_paths, kc_stage_old). A stage passes iff its function returns 0, prints at least one line ending [ok] (a kc_partial note counts)
# and prints no [FAIL; a missing function prints [FAIL: stage not implemented]. A job that is killed (non-zero status) or silent (no line)
# therefore fails the stage. The dispatcher's variables DRY (1 = print commands only), BRANCH (1 = --branch), LOG (a scratch directory), GP
# (the job prefix, exported as GATE_PREFIX too), ROOT and TOOLS are visible to every function.
#
# Helpers for the gate scripts:
#   kc_run <cmd...>                          print "+ <cmd>"; under --dry-run do nothing more, else run it and return its status (run() of gate.sh)
#   kc_jt <name> "<targets>" "<cmd>" [<out>] one host/tools/jogelab-test.sh job; the node comes from the environment (JOGELAB_NODE=macstudio kc_jt ...,
#                                            default jogewindows), CPUS and MEM from the table of contract 6.3 unless both JOGELAB_CPUS and
#                                            JOGELAB_MEM are already set in the call's environment; the three reach that one job only. The job's
#                                            output goes to <out> (default $LOG/<name>.out); the lines after the run marker are printed. A job that
#                                            exits non-zero prints "[FAIL: ...]" and returns its status. A run string with a single quote is
#                                            refused (jogelab-test.sh would truncate it). The job's name is <name>-<kc_job_suffix> (the hash of the
#                                            file list, T0.9); <out> and the echoed "+ ..." line keep the plain name resp. show the suffixed one;
#                                            kc_jt reaps nothing: the gates start kc_jt jobs side by side, and a reap between two of them could remove
#                                            the src of a sibling job that is still in its rsync phase (kc_gate.sh reaps once, before its first stage).
#   kc_job_suffix [<root>], kc_reap_src      the 8-hex file-list hash of a repository root (default $PWD) and the removal of old shared job copies (one
#                                            serial call per run: kc_gate.sh before its first stage, kc_p10_cluster.sh at its start; never per job)
#   kc_noble <args...>                       host/tools/kc_ref/kc_noble.sh with the CLI of contract 5.3, through kc_run
#   kc_partial "<what>"                      under --branch: record a partial note and succeed; otherwise fail (a merged-tree run accepts none)
#   kc_hand_off_present <HO-x>               true when a commit subject of the history of HEAD is exactly "kc: hand-off <HO-x>" (plan 3 contract 8.4)
#   kc_asan_count_ok <file> <exe>            true when the job lines in <file> hold "asan-init <exe> <n>" with n above 0 (GM12: the build really is sanitized)
# Test knobs (KC_GATE_SCRIPTS, KC_GATE_SKIP_SHARED, ...) are filtered by the dispatcher, which honours them only with KC_GATE_TEST=1.

KC_GATES="G0 G1 G2 G3 G4 G5 G6 G7 GCH"
KC_STAGES_G0="inputs selftest virtual real roundtrip rounding sensitivity manifest paths old"
KC_STAGES_G1="build unit vectors sweep recorded aarch64 lint paths old"
KC_STAGES_G2="build replay twin lto aarch64 paths old"
KC_STAGES_G3="build unit python cpp sanitizers crosscheck paths old"
KC_STAGES_G4="inputs build unit pi run compare labels thermistor sanitizers paths old"
KC_STAGES_G5="inputs build unit pi ckpt run compare fuzz sanitizers paths old"
KC_STAGES_G6="inputs build unit pi run compare sanitizers paths old"
KC_STAGES_G7="inputs build unit pi run compare fuzz sanitizers paths old"
KC_STAGES_GCH="qemu pc image run identity opcounts paths old"

# Corpus pins (contract 8.4, D38): the scenario count, the number of kc_ref test files and the neg-suite mutation count; g0.sh and the
# later gate scripts read these three, nothing else spells the numbers.
KC_CORPUS_N=74
KC_REF_TEST_FILES_N=15
KC_NEG_N=45
# Fuzz drop pins (contract 5.6, Changes 11; plan 3 T0.9's screen of the raw seeds 1-1100 through real Klipper): the line count and the sha256 of
# `kc_fuzz_<moves|surf>.py --list-dropped` (DROPPED_SEEDS ascending, one seed per line). DROPPED_SEEDS is final after Task 0; the screen dropped
# no seed of either family, so both lists are empty (0 lines, the sha256 of the empty input). Only kc_fuzz_dropped_check reads these four.
KC_FUZZ_DROPPED_MOVES_N=0
KC_FUZZ_DROPPED_MOVES_SHA=e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855
KC_FUZZ_DROPPED_SURF_N=0
KC_FUZZ_DROPPED_SURF_SHA=e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855
# the test executables of the kc build and the gates that run them (T0.12: g0_exes_verdict compares kc_test_exes.txt of the build with this list)
KC_EXE_GATES="kc_t0_tests=G0 kc_p1_tests=G1,G2 kc_p2_tests=G3 kc_p3_tests=G4 kc_p4_tests=G5,G6,G7"

# Track table (contract 8.1): track name -> default job prefix; kc_gate.sh reads it for --track and for its usage text.
KC_TRACKS="p0:s2-p0- p1:s2-p1- p2:s2-p2- p3:s2-p3- p4:s2-p4- p10:s2-p10- m:s2-m-"

# kc_track_prefix <track>: print the job prefix of a track; return 1 and print nothing for a name that is not in KC_TRACKS
kc_track_prefix() {
	local t
	for t in $KC_TRACKS; do
		if [ "${t%%:*}" = "$1" ]; then echo "${t#*:}"; return 0; fi
	done
	return 1
}

# gate id -> gate script file name
kc_gate_script() {
	case $1 in
		G0) echo g0.sh ;; G1) echo g1.sh ;; G2) echo g2.sh ;; G3) echo g3.sh ;; G4) echo g4.sh ;;
		G5) echo g5.sh ;; G6) echo g6.sh ;; G7) echo g7.sh ;; GCH) echo gchip.sh ;;
	esac
}

# kc_corpus_check <line prefix>: a text filter over host/test/kc/refs.sha256 of the current directory (contract 8.4). The number of its scenario
# keys (<64 hex>  scenarios/<dir>/<file>.json) must equal KC_CORPUS_N. Prints "<prefix> refs.sha256 holds <n> scenario keys [ok]" and returns 0, or
# "<prefix> refs.sha256 [FAIL: <n> scenario keys in refs.sha256, expected <N>]" and returns 1. G0 stage 1 calls it with "inputs", G4 stage 1 with "g4 inputs:".
kc_corpus_check() {
	local n
	if [ ! -f host/test/kc/refs.sha256 ]; then
		echo "$1 refs.sha256 [FAIL: host/test/kc/refs.sha256 is missing]"
		return 1
	fi
	n=$(grep -cE '^[0-9a-f]{64}  scenarios/[^/]+/[^/]+\.json$' host/test/kc/refs.sha256)
	if [ "$n" -eq "$KC_CORPUS_N" ]; then
		echo "$1 refs.sha256 holds $n scenario keys [ok]"
		return 0
	fi
	echo "$1 refs.sha256 [FAIL: $n scenario keys in refs.sha256, expected $KC_CORPUS_N]"
	return 1
}

# kc_fuzz_dropped_check <moves|surf> <n> <sha256> (contract 5.6, Changes 11): <n> and <sha256> are the line count and the sha256 of a
# `kc_fuzz_<family>.py --list-dropped` output; both must equal the pins KC_FUZZ_DROPPED_<FAMILY>_N and _SHA. Prints "fuzz <family> dropped seeds
# equal the pin [ok]" and returns 0, or "fuzz <family> [FAIL: dropped seeds changed after Task 0]" and returns 1 (an unknown family fails the same
# way). A text comparison; the inputs judges of the gates (G5 and G7 stage 1) call it, so the pins are compared in this one place.
kc_fuzz_dropped_check() {
	local pn ps
	case ${1:-} in
		moves) pn=$KC_FUZZ_DROPPED_MOVES_N; ps=$KC_FUZZ_DROPPED_MOVES_SHA ;;
		surf) pn=$KC_FUZZ_DROPPED_SURF_N; ps=$KC_FUZZ_DROPPED_SURF_SHA ;;
		*) echo "fuzz ${1:-} [FAIL: dropped seeds changed after Task 0]"; return 1 ;;
	esac
	if [ "${2:-}" = "$pn" ] && [ "${3:-}" = "$ps" ]; then
		echo "fuzz $1 dropped seeds equal the pin [ok]"
		return 0
	fi
	echo "fuzz $1 [FAIL: dropped seeds changed after Task 0]"
	return 1
}

# kc_manifest_unchecked <manifest line>: from "manifest: ok (<n> keys checked, <u> unchecked)" print <u>; return 0 when <u> is 0 and 1 otherwise.
# Any other text (manifest: FAIL (...)) prints nothing and returns 2. A text filter; a key that cannot be checked must not pass an inputs stage.
kc_manifest_unchecked() {
	local u
	u=$(printf '%s\n' "$1" | sed -n 's/^manifest: ok ([0-9]* keys checked, \([0-9]*\) unchecked)$/\1/p')
	[ -n "$u" ] || return 2
	echo "$u"
	[ "$u" -eq 0 ]
}

kc_run() {
	echo "+ $*"
	[ "${DRY:-0}" = 1 ] && return 0
	"$@"
}

# kc_job_suffix [<repo root>]: 8 hex characters of the SHA-256 of the bytewise-sorted names of the files and links below <root>/host (default
# $PWD) that the rsync of host/tools/jogelab-test.sh sends (it leaves out build/, .venv/, __pycache__/ and test/ratos/ref/; host/test/kc/out is
# scratch output that no job reads and is left out too, host/test/kc/golden is in). Names only: it never reads file content and never uses git, so
# an uncommitted rm or mv and the gitignored golden/, tape/ and skr2_dict.h change it and an edit of a file's content does not. kc_jt and jt() of
# kc_p10_cluster.sh append it to the job name: jogelab-build.sbatch copies host/ into a node-local directory per name and never deletes, so a
# deleted or renamed file would otherwise survive in the copy of every reused name (contract 9 T0.9). Prints nothing and fails on an unreadable root.
kc_job_suffix() {
	local root=${1:-$PWD}
	( cd "$root" && [ -d host ] && find host \( -name build -o -name .venv -o -name __pycache__ \) -prune -o -path host/test/ratos/ref -prune \
		-o -path host/test/kc/out -prune -o \( -type f -o -type l \) -print | LC_ALL=C sort | sha256sum | cut -c1-8 )
}

# kc_reap_src: one ssh to the cluster that removes /shared/home/hpc/ratos-esp/s2-*-<8 hex>/src when the lastnode file of that job directory (written
# by jogelab-test.sh at every start) is older than 24 hours: every new job name leaves a full copy of host/ (about 600 MB) that nothing removes.
# Only names that end in 8 hex characters match, and the next job of such a name writes src again; the node-local build directories keep their
# own 3-day pruning. A directory is also left alone when anything below its src was modified within the last 60 minutes (find -mmin -60 over src,
# src itself included): jogelab-test.sh creates and rsyncs src before it writes lastnode, so a job of another worktree's gate that is in that phase
# right now has a young src and a stale lastnode (find stops at the first young entry). rsync -a keeps the mtime of the files it sends, so for a
# reused name only the entries rsync created or removed are young: the single serial reap before the first job is the real guard, this skip covers
# a job that another worktree's gate starts at the same moment.
# Call it ONCE per run, serially, before any job of the run starts (kc_gate.sh before its first stage, kc_p10_cluster.sh at its start), never from
# kc_jt or jt(): the gates start kc_jt jobs side by side, and a per-job reap could remove the src of a sibling that is still in its rsync phase.
# Does nothing under DRY=1; a failed ssh only prints a note (the jobs that follow do not depend on it). Always returns 0. The ssh has a 20 second
# connect timeout (contract Changes 64): the reap now starts every real gate run, so a half-up cluster must not hang it. ServerAliveInterval=15 with
# ServerAliveCountMax=4 ends a connection that was made and then stalls after about a minute, which the connect timeout cannot (the TCP-only gap).
kc_reap_src() {
	[ "${DRY:-0}" = 1 ] && return 0
	ssh -o BatchMode=yes -o ConnectTimeout=20 -o ServerAliveInterval=15 -o ServerAliveCountMax=4 jogelab 'cd /shared/home/hpc/ratos-esp && for d in s2-*-[0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f]; do [ -d "$d/src" ] && [ -n "$(find "$d/lastnode" -mmin +1440 2>/dev/null)" ] && [ -z "$(find "$d/src" -mmin -60 -print -quit 2>/dev/null)" ] && rm -rf "$d/src"; done; true' > /dev/null || echo "kc_reap_src: ssh to jogelab failed (old job copies were not removed)" >&2
	return 0
}

kc_jt() {
	local name=$1 targets=${2:-} cmd=${3:-} out=${4:-} node cpus mem t rc sfx
	local -a targs=()
	[ -n "$out" ] || out=$LOG/$name.out
	case $cmd in
		*\'*) echo "kc_jt $name: the run string contains a single quote [FAIL: single quote in the run string of $name]"; return 2 ;;
	esac
	node=${JOGELAB_NODE:-jogewindows}
	if [ -n "${JOGELAB_CPUS:-}" ] && [ -n "${JOGELAB_MEM:-}" ]; then
		cpus=$JOGELAB_CPUS; mem=$JOGELAB_MEM
	else
		case $node in   # contract 6.3, the table of jogelab-test.sh
			jogewindows) cpus=8; mem=9000 ;;
			macstudio) cpus=5; mem=6000 ;;
			jogelab-vm) cpus=4; mem=3000 ;;
			beelink) cpus=4; mem=5000 ;;
			mini-s) cpus=4; mem=2300 ;;
			*) echo "kc_jt $name: unknown node $node [FAIL: unknown node $node]"; return 2 ;;
		esac
	fi
	for t in $targets; do targs+=(--target "$t"); done
	sfx=$(kc_job_suffix) || sfx=
	[ -n "$sfx" ] || { echo "kc_jt $name: no file list hash [FAIL: kc_job_suffix printed nothing in $PWD]"; return 2; }
	echo "+ JOGELAB_NODE=$node JOGELAB_CPUS=$cpus JOGELAB_MEM=$mem host/tools/jogelab-test.sh --name $name-$sfx${targs[*]:+ ${targs[*]}} --run '$cmd'"
	[ "${DRY:-0}" = 1 ] && return 0
	JOGELAB_NODE=$node JOGELAB_CPUS=$cpus JOGELAB_MEM=$mem host/tools/jogelab-test.sh --name "$name-$sfx" "${targs[@]}" --run "$cmd" > "$out" 2>&1
	rc=$?
	sed -n '/^----- run output -----$/,$p' "$out" | sed '1d'
	if [ "$rc" -ne 0 ]; then
		echo "job $name: exit $rc [FAIL: job $name exit $rc]"
		tail -n 15 "$out" | sed 's/^/    /'
	fi
	return "$rc"
}

kc_noble() { kc_run bash host/tools/kc_ref/kc_noble.sh "$@"; }

kc_partial() {
	if [ "${BRANCH:-0}" = 1 ]; then
		printf '%s\n' "$1" >> "$LOG/partial.notes"
		echo "partial note: $1 (cross-track stage not run on a branch) [ok]"
		return 0
	fi
	echo "partial: $1 [FAIL: a partial result is not accepted on the merged tree]"
	return 1
}

# kc_hand_off_present <HO-x> (plan 3 contract 8.4, Changes 79): true when the history of HEAD holds a commit whose subject is exactly the line
# "kc: hand-off <HO-x>". A count, never grep -q: under the set -uo pipefail of kc_gate.sh an early grep -q exit kills git log by SIGPIPE (status 141),
# and a hand-off near the top of a long history would read as absent; grep -c reads the whole pipe.
kc_hand_off_present() { local n; n=$(git log --format=%s HEAD | grep -cxF "kc: hand-off $1"); [ "${n:-0}" -gt 0 ]; }

# kc_asan_count_ok <file> <exe>: true when <file> (the lines of a sanitizer job) holds an "asan-init <exe> <n>" line with n above 0, the last such line
# deciding. The jobs print it from `nm <exe> | grep -c __asan_init` (G3_SAN_RUN, G2_T_SAN): a "sanitizer" build that links no ASan runtime would
# otherwise pass with clean output (GM12). A text filter; a missing file, a missing line or a count of 0 is false.
kc_asan_count_ok() {
	[ -f "$1" ] || return 1
	awk -v e="$2" '$1 == "asan-init" && $2 == e { n = $3 } END { exit !(n ~ /^[0-9]+$/ && n > 0) }' "$1"
}

# ---- the shared stage "paths": the guard, a clean committed tree, the commit, the numerics lint ----
kc_stage_paths() {
	local out rc st last want stubs=3
	[ -f host/test/kc/refs.sha256 ] && stubs=$((stubs - 1))   # GM16: the guard counts a stub for each of these files that is still missing
	[ -f host/tools/kc_num/numerics_lint.py ] && stubs=$((stubs - 1))
	want="kc_check_paths: ok (10 checks, $stubs stubs)"
	if [ "${DRY:-0}" = 1 ]; then
		kc_run bash host/tools/kc_check_paths.sh
		echo "+ git status --porcelain   (must print nothing)"
		[ -f host/tools/kc_num/numerics_lint.py ] && kc_run "$TOOLS/jogelab-py.sh" --name "${GP}paths-lint" --no-back -- python3 -I host/tools/kc_num/numerics_lint.py
		return 0
	fi
	out=$(bash host/tools/kc_check_paths.sh 2>&1); rc=$?
	last=$(printf '%s\n' "$out" | tail -n 1)
	if [ "$rc" -eq 0 ] && [ "$last" = "$want" ]; then
		echo "paths $last [ok]"
	else
		printf '%s\n' "$out" | grep 'FAIL' | sed 's/^/    /'
		echo "paths kc_check_paths [FAIL: guard exit $rc, last line '$last', want '$want']"
	fi
	# the jobs of every gate run the working tree while the guard reads HEAD: a dirty tree makes the verdict meaningless
	st=$(git status --porcelain)
	if [ -z "$st" ]; then
		echo "paths clean tree [ok]"
	else
		printf '%s\n' "$st" | head -n 10 | sed 's/^/    /'
		echo "paths clean tree [FAIL: uncommitted changes]"
	fi
	echo "paths head $(git rev-parse HEAD) [ok]"
	if [ -f host/tools/kc_num/numerics_lint.py ]; then
		# stdout only: jogelab-py.sh prints the job's output on stdout and its own "job <id>:<STATE>" trailer on stderr, which
		# would otherwise be the last line; --no-back because the lint writes nothing (a copy-back would only touch the tree)
		out=$("$TOOLS/jogelab-py.sh" --name "${GP}paths-lint" --no-back -- python3 -I host/tools/kc_num/numerics_lint.py 2> "$LOG/${GP}paths-lint.err"); rc=$?
		last=$(printf '%s\n' "$out" | tail -n 1)
		if [ "$rc" -eq 0 ] && printf '%s\n' "$last" | grep -q '^numerics_lint: ok'; then
			echo "paths numerics_lint [ok]"
		else
			printf '%s\n' "$out" | tail -n 10 | sed 's/^/    /'
			tail -n 3 "$LOG/${GP}paths-lint.err" | sed 's/^/    /'
			echo "paths numerics_lint [FAIL: exit $rc, last line: $last]"
		fi
	fi
	return 0
}

# ---- the shared stage "old": the old suites, the ph::kc symbol check and the compile-commands check, one cluster job ----
# The run string is one line without a single quote (jogelab-test.sh puts it inside single quotes remotely, amendment 54; double quotes
# inside). It prints labelled lines that kc_stage_old turns into table lines. The command runs in the build directory, $HOSTSRC = host/.
KC_OLD_RUN='ctest > ctest.full 2>&1; tail -14 ctest.full; echo "ctest skipped: $(grep -ci skipped ctest.full)"'
KC_OLD_RUN+='; ctest -N > ctest.n 2>&1; if grep -q "Total Tests: 9" ctest.n; then echo "ctest total: 9"; else echo "ctest total: not 9"; fi'
KC_OLD_RUN+='; echo "ph_tests: $(./ph_tests | tail -1)"; echo "gcode_rt_tests: $(./gcode_rt_tests | tail -1)"'
KC_OLD_RUN+='; echo "cfg_tests: $(./cfg_tests | tail -1)"'   # cfg_tests ran only inside ctest: its own line gives the floor of D39 something to read
KC_OLD_RUN+='; echo "ratos_diff: $(./ratos_diff $HOSTSRC/test/ratos/golden --skip-if-missing --groups 10 | grep "^cases" | tail -1)"'
KC_OLD_RUN+='; echo "gcode_rt_diff: $(./gcode_rt_diff --synthetic | grep "^scenarios" | tail -1)"'
KC_OLD_RUN+='; echo "nm ph::kc: $(nm -C ph_tests ph_tests_fixed | grep -c "ph::kc" || true)"'
KC_OLD_RUN+='; cmake -S $HOSTSRC -B ../kc-cc -G Ninja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON > cc.log 2>&1 && sh $HOSTSRC/tools/kc_gate/cc_check.sh ../kc-cc/compile_commands.json || { echo "compile-commands: configure or check failed [FAIL: cmake or cc_check]"; tail -5 cc.log; false; }'

kc_stage_old() {
	local run=$LOG/old.run rc fails v z
	if [ "${DRY:-0}" != 1 ] && [ ! -d host/test/ratos/golden ]; then   # the controller copies it (Execution order); ratos_diff would exit 77
		echo "old goldens [FAIL: ratos goldens missing in this worktree]"
		return 1
	fi
	if [ "${DRY:-0}" = 1 ]; then
		kc_jt "${GP}old" "" "$KC_OLD_RUN" "$LOG/old.out"
		return 0
	fi
	kc_jt "${GP}old" "" "$KC_OLD_RUN" "$LOG/old.out" > "$run" 2>&1
	rc=$?
	grep -E '^(job|kc_jt) .*\[FAIL' "$run"
	# number after a field word of a labelled line: label, field word
	old_num() { sed -n "s/^$1:.* $2 \([0-9][0-9]*\).*/\1/p" "$run" | head -n 1; }
	if grep -q '^100% tests passed' "$run"; then echo "old ctest 100% tests passed [ok]"; else echo "old ctest [FAIL: not 100% tests passed]"; fi
	if [ "$(sed -n 's/^ctest skipped: //p' "$run")" = 0 ]; then echo "old ctest skipped 0 [ok]"; else echo "old ctest skipped [FAIL: a ctest test was SKIPPED or the count is missing]"; fi
	if grep -q '^ctest total: 9$' "$run"; then echo "old ctest total 9 [ok]"; else echo "old ctest total [FAIL: ctest -N does not list Total Tests: 9]"; fi
	# the baseline counts of contract 5.4 raised by D39 (GM7): label, field, floor, field that must be 0 (a missing line fails too)
	sed -i 's/^ph_tests: \([0-9]*\) passed, \([0-9]*\) failed/ph_tests: passed \1 failed \2/; s/^cfg_tests: \([0-9]*\) passed, \([0-9]*\) failed/cfg_tests: passed \1 failed \2/; s/^gcode_rt_tests: \([0-9]*\) passed, \([0-9]*\) failed/gcode_rt_tests: passed \1 failed \2/' "$run"
	old_atleast() {
		v=$(old_num "$1" "$2"); z=$(old_num "$1" "$4")
		if [ -n "$v" ] && [ "$v" -ge "$3" ] && [ "$z" = 0 ]; then
			echo "old $1 $2 $v >= $3, $4 0 [ok]"
		else
			echo "old $1 [FAIL: $2 ${v:-missing} (floor $3), $4 ${z:-missing} (must be 0)]"
		fi
	}
	old_atleast ph_tests passed 35839 failed
	old_atleast gcode_rt_tests passed 8750 failed
	old_atleast ratos_diff match 936 mismatch
	old_atleast gcode_rt_diff match 106 mismatch
	old_atleast cfg_tests passed 34169 failed
	if [ "$(sed -n 's/^nm ph::kc: //p' "$run")" = 0 ]; then echo "old nm ph::kc none [ok]"; else echo "old nm ph::kc [FAIL: ph::kc symbols in the old test binaries, or no count]"; fi
	fails=$(grep '^compile-commands:' "$run" | tail -n 1)
	if [ -n "$fails" ]; then echo "old $fails"; else echo "old compile-commands [FAIL: no compile-commands line]"; fi
	return "$rc"
}
