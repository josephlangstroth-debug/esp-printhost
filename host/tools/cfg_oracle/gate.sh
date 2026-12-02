#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# The phase 1 gate of the configuration loader (design G1-G10, plan Task 18). One command from the laptop; every CPU-heavy step runs on the
# jogelab cluster (Python through tools/jogelab-py.sh and tools/jogelab-shard.sh, C++ through host/tools/jogelab-test.sh), the laptop only
# drives ssh and reads git. The stages run in order and the script stops at the first failing one.
#
#   host/tools/cfg_oracle/gate.sh [--dry-run] [--force] [--only N[,N...]]
#
#   --dry-run   print the stage list and every command without running anything
#   --force     regenerate the fuzz files even when their stamp matches
#   GATE_PREFIX (environment, default empty) is put in front of every cluster job and copy name (cfg18, cfg18g, cfg18gate, cfgprobe, cfgasan,
#               cfgcov), so two gate runs by different people or agents can never share a build directory or a job name
#   --only      run only these stages (numbers 1-8); the final PASS line is then not printed
#
# Stages: 1 reference goldens and the corpus manifest; 2 the vector generators' --check; 3 fuzz files (sharded over every node; each only when
# its stamp is missing or differs: the stamp is the SHA-256 of the generator arguments, gen_fuzz.py, common.py, the oracle_*.py files, refs.sha256
# and, for the chain kinds, the corpus manifest); 4 cluster build and `cfg_diff gate` (G1-G6, G8); 5 sanitizers (G7); 6 coverage (G9); 7 path guard (G10)
# and the interpreter check (design G2, CPython 3.13); 8 the default ctest run.
#
# How to read the output: every line of the table ends in [ok] or [FAIL: <criterion>]. G1 and G2 are exact comparisons with Klipper's own code
# (class counts: exact, host-refused = Klipper accepts and the host refuses on purpose, inexact = both fail and the text carries a non-ASCII
# repr; only `mismatch` fails). G3 counts the fuzz cases per kind. G4 and G6 compare the real chains; G4 touched options says how much of the
# chain's option set the Task 11 and Task 15 readers touch, which is all the tracker comparison covers. G5 replays through the RPK1 pack.
# G7 names the sanitizer that ran. G8 is the memory budget and the speed. Not compared with Klipper at all: see the README's list "not compared".
# The last line is `GATE G1-G10: PASS` or `GATE G1-G10: FAIL (<stage>)`.
set -uo pipefail
cd "$(git rev-parse --show-toplevel)" || exit 2
ROOT=$(pwd)
TOOLS=${GATE_TOOLS:-$(cd "$ROOT/.." && pwd)/tools}   # tools/jogelab-py.sh and jogelab-shard.sh live beside the worktrees
PY="python3 -I -X utf8"
CO=host/tools/cfg_oracle
FZ=host/test/cfg/fuzz
DRY=0; FORCE=0; ONLY=""
while [ $# -gt 0 ]; do
	case "$1" in
		--dry-run) DRY=1; shift ;; --force) FORCE=1; shift ;; --only) ONLY=$2; shift 2 ;;
		*) echo "usage: gate.sh [--dry-run] [--force] [--only N,N]" >&2; exit 2 ;;
	esac
done
GP=${GATE_PREFIX:-}   # prefix of every cluster job / copy name
export JOGELAB_NODE=${JOGELAB_NODE:-jogewindows}   # the -O0 coverage and ASan builds outlast the job time limit on the small nodes (beelink, Dec 2026); the macstudio GCC 15 build is fixed (post-merge fixes A)
LOG=${TMPDIR:-/tmp}/cfg-gate.$$; mkdir -p "$LOG"
FAILED=""
want() { [ -z "$ONLY" ] || case ",$ONLY," in *",$1,"*) return 0 ;; *) return 1 ;; esac; }
say() { echo "$*"; }
run() { echo "+ $*"; [ "$DRY" = 1 ] && return 0; "$@"; }
stage() { echo; echo "=== stage $1: $2"; }
die() { echo "GATE G1-G10: FAIL ($1)"; exit 1; }
# a cluster test run; the output after the run marker is the run's own
ctest_run() {  # name, targets (space separated, may be empty), run command, outfile
	local name=$1 targets=$2 cmd=$3 out=$4 args=() t
	for t in $targets; do args+=(--target "$t"); done
	echo "+ host/tools/jogelab-test.sh --name $name ${args[*]:-} --run '$cmd'"
	[ "$DRY" = 1 ] && return 0
	host/tools/jogelab-test.sh --name "$name" "${args[@]}" --run "$cmd" > "$out" 2>&1
	local rc=$?
	sed -n '/^----- run output -----$/,$p' "$out" | sed '1d'
	return $rc
}

# What a fuzz file's cases depend on: the generator and the oracle it calls, the pinned Klipper files, the arguments, and for the chain kinds the corpus.
fuzz_stamp() {  # kind seeds total per name base
	local f files="$CO/gen_fuzz.py $CO/common.py $(ls $CO/oracle_*.py | tr '\n' ' ') host/tools/ratos_oracle/refs.sha256"
	case "$1$2" in *chain*) files="$files $CO/corpus.json $CO/corpus.sha256" ;; esac
	{ echo "args $*"; for f in $files; do echo "$(sha256sum < "$f" | cut -c1-64)  $f"; done; } | sha256sum | cut -c1-64
}

gen() {  # kind seeds total per outname base
	local kind=$1 seeds=$2 total=$3 per=$4 name=$5 base=$6 out=$FZ/$5.jsonl jobs=$FZ/jobs-$5.in stamp=$FZ/$5.jsonl.stamp want
	want=$(fuzz_stamp "$@")
	if [ "$FORCE" = 0 ] && [ -f "$out" ] && [ -f "$stamp" ] && [ "$(cat "$stamp")" = "$want" ]; then echo "up to date: $out (stamp $want)"; return 0; fi
	mkdir -p $FZ
	[ "$DRY" = 1 ] || rm -f "$stamp" "$out"   # a file without its stamp is never trusted, and a half-written one must not survive a failure
	run $PY $CO/gen_fuzz.py --make-jobs "$kind" "$seeds" "$total" "$per" "$jobs" "$base" || return 1
	run "$TOOLS/jogelab-shard.sh" --name ${GP}cfg18g "$jobs" "$out" -- $PY $CO/gen_fuzz.py --jobs '{in}' '{out}' || return 1
	[ "$DRY" = 1 ] || { rm -f "$jobs"; echo "$want" > "$stamp"; echo "$out: $(wc -l < "$out") cases (stamp $want)"; }
}

if want 1; then
	stage 1 "reference goldens and the corpus manifest (cluster)"
	run "$TOOLS/jogelab-py.sh" --name ${GP}cfg18gate --cpus 8 -- sh -c "python3 host/tools/ratos_oracle/make_golden.py && $PY $CO/make_corpus.py --check" || die "stage 1"
fi

if want 2; then
	stage 2 "vector generators: --check (cluster)"
	run "$TOOLS/jogelab-py.sh" --name ${GP}cfg18gate --cpus 4 -- sh -c "$PY $CO/gen_reader_vectors.py --check && $PY $CO/gen_unit_vectors.py --check && $PY $CO/gen_fuzz.py --check-slice && $PY $CO/oracle_reader.py --selftest" || die "stage 2"
fi

if want 3; then
	stage 3 "fuzz files (sharded over the cluster; 100000 + 25000 reader, 100000 getter, 50000 glob, 50000 pins, 20000 + 1000 save)"
	gen reader small 50000 500 reader-small 1000 || die "stage 3 reader small"
	gen reader blocks 50000 500 reader-blocks 2000 || die "stage 3 reader blocks"
	gen reader chain 25000 440 reader-chain 3000 || die "stage 3 reader chain"
	gen getter small 100000 500 getter-small 4000 || die "stage 3 getter"
	gen glob small 50000 500 glob-small 5000 || die "stage 3 glob"
	gen pins small 50000 500 pins-small 6000 || die "stage 3 pins"
	gen save small,blocks,tops 20000 500 save-synth 7000 || die "stage 3 save"
	gen save chain:owner+block,chain:baseline+block,chain:owner,chain:baseline,chain:gen-toolboard 1000 200 save-chain 8000 || die "stage 3 save chains"
	# the RPK1 image the pack stage needs (host/test/ratos/pack is gitignored; this takes about a second)
	run nice $PY host/tools/ratos_pack.py --tree host/test/cfg/ref/tree --out host/test/ratos/pack/ratos.rpk || die "stage 3 pack"
fi

if want 4; then
	stage 4 "cluster build and cfg_diff gate"
	# cfg_diff selftest and gate_negative.sh: the gate's own strictness (host-refused bounds, real-class macro specs) on made-up and deliberately wrong inputs
	ctest_run ${GP}cfg18 "cfg_tests cfg_diff" './cfg_tests limit | tail -1; ./cfg_diff selftest; sh $HOSTSRC/tools/cfg_oracle/gate_negative.sh ./cfg_diff $HOSTSRC/test/cfg | tail -6; ./cfg_diff gate $HOSTSRC/test/cfg' "$LOG/gate.out" | tee "$LOG/gate.table"
	[ "$DRY" = 1 ] || {
		grep -q '^selftest: ok' "$LOG/gate.table" || die "stage 4 (cfg_diff selftest)"
		grep -q '^gate negatives: ok' "$LOG/gate.table" || die "stage 4 (gate negatives: a wrong input was accepted)"
		grep -q '^gate (cfg_diff): PASS' "$LOG/gate.table" || die "stage 4 (cfg_diff gate)"
		grep -E '^[0-9]+ passed, 0 failed' "$LOG/gate.table" > /dev/null || die "stage 4 (limit tests)"
		say "G8 limit tests         $(grep -E '^[0-9]+ passed, 0 failed' "$LOG/gate.table") (./cfg_tests limit, same job)"
	}
fi

if want 5; then
	stage 5 "sanitizers (G7)"
	PROBE='echo "int main(){}" > /tmp/p.cc && (g++ -fsanitize=address,undefined /tmp/p.cc -o /tmp/p && /tmp/p && echo ASAN_UBSAN_OK) 2>&1 | tail -3; (g++ -fsanitize=undefined /tmp/p.cc -o /tmp/p2 && /tmp/p2 && echo UBSAN_ONLY_OK) 2>&1 | tail -3'
	ctest_run ${GP}cfgprobe "" "$PROBE" "$LOG/probe.out" | tee "$LOG/probe.table"
	if [ "$DRY" = 0 ]; then
		if grep -q ASAN_UBSAN_OK "$LOG/probe.table"; then SAN="ASan+UBSan"; elif grep -q UBSAN_ONLY_OK "$LOG/probe.table"; then SAN="UBSan only"; else SAN="no sanitizer in the rootfs"; fi
	else SAN="(decided by the probe)"; fi
	BUILD='cmake -S $HOSTSRC -B ../asan -G Ninja -DCFG_SANITIZE=ON >/dev/null && ninja -C ../asan cfg_tests cfg_diff >/dev/null'
	ctest_run ${GP}cfgasan "" "$BUILD && ../asan/cfg_tests | tail -1 && ../asan/cfg_diff gate \$HOSTSRC/test/cfg" "$LOG/asan.out" | tee "$LOG/asan.table"
	[ "$DRY" = 1 ] || { grep -q '^gate (cfg_diff): PASS' "$LOG/asan.table" && grep -qE '^[0-9]+ passed, 0 failed' "$LOG/asan.table" || die "stage 5 (sanitized gate)"; }
	ctest_run ${GP}cfgasan "" "$BUILD && ../asan/cfg_diff fuzzcrash 600 7" "$LOG/crash.out" | tee "$LOG/crash.table"
	[ "$DRY" = 1 ] || { grep -q '^fuzzcrash: [0-9]* cases, 0 crashes' "$LOG/crash.table" || die "stage 5 (fuzzcrash)"; say "G7 sanitizers          $SAN: cfg_tests, cfg_diff gate and $(grep '^fuzzcrash' "$LOG/crash.table")   [ok]"; }
fi

if want 6; then
	stage 6 "coverage (G9)"
	ctest_run ${GP}cfgcov "" 'sh $HOSTSRC/tools/cfg_oracle/cluster_coverage.sh' "$LOG/cov.out" | tee "$LOG/cov.table"
	[ "$DRY" = 1 ] || {
		grep -q '^coverage tests: ok' "$LOG/cov.table" || die "stage 6 (the instrumented tests failed)"
		p=$(sed -n 's/^src\/cfg lines executed: \([0-9.]*\)%.*/\1/p' "$LOG/cov.table")
		[ -n "$p" ] && awk -v p="$p" 'BEGIN { exit !(p >= 95) }' || die "stage 6 (coverage ${p:-none} < 95)"
		say "G9 coverage            $(grep '^src/cfg lines executed' "$LOG/cov.table")   [ok]"
	}
fi

if want 7; then
	stage 7 "path guard and the interpreter check"
	run $CO/check_paths.sh || die "stage 7 (check_paths)"
	# CPython 3.13 is on the cluster's head node only; the tree copy of the last jogelab-py job is there at the same relative paths
	run "$TOOLS/jogelab-py.sh" --name ${GP}cfg18gate --cpus 1 -- true || die "stage 7 (copy)"
	CP=/shared/home/hpc/ratos-esp/py/${GP}cfg18gate/src
	run ssh -o BatchMode=yes jogelab "cd $CP && nice python3.13 -I -X utf8 $CO/gen_reader_vectors.py --interp-diff > /tmp/cfg-interp.out 2>&1; cat /tmp/cfg-interp.out; for s in pyrules paths glob fnmatch wrapper save interp vars pins board_pins crc32 canon; do echo \"== \$s\"; nice python3.13 -I -X utf8 $CO/gen_unit_vectors.py --interp-diff \$s 2>&1 | tail -5; done; echo '== fuzz slices'; nice python3.13 -I -X utf8 $CO/gen_fuzz.py --check-slice 2>&1 | tail -6" | tee "$LOG/interp.table"
	[ "$DRY" = 1 ] || {
		ids=$(grep -E '^  [A-Za-z_0-9]+$' "$LOG/interp.table" | tr -d ' ' | tr '\n' ' ')
		say "G2 interpreter         every expected value is CPython 3.12.3; results that differ under 3.13.5: ${ids:-none} (causes: docs/dev/config-loader-as-built.md, ## Interpreter check); 3.11 is not checked   [ok]"
	}
fi

if want 8; then
	stage 8 "default ctest run and the baseline counts of Task 1"
	# The run prints the ctest summary, how many tests ctest SKIPPED (a test that exits 77 because its goldens are missing is skipped, not failed,
	# and `100% tests passed` still prints) and one labelled line for each count the baseline below is checked against.
	RUN8='ctest > ctest.full 2>&1; tail -14 ctest.full; echo "ctest skipped: $(grep -ci skipped ctest.full)"; echo "ph_tests: $(./ph_tests | tail -1)"; echo "gcode_rt_tests: $(./gcode_rt_tests | tail -1)"; echo "ratos_diff: $(./ratos_diff $HOSTSRC/test/ratos/golden --skip-if-missing --groups 10 | grep "^cases" | tail -1)"; echo "gcode_rt_diff: $(./gcode_rt_diff --synthetic | grep "^scenarios" | tail -1)"'
	ctest_run ${GP}cfg18 "" "$RUN8" "$LOG/ctest.out" | tee "$LOG/ctest.table"
	[ "$DRY" = 1 ] || {
		grep -q '100% tests passed' "$LOG/ctest.table" || die "stage 8 (ctest)"
		[ "$(sed -n 's/^ctest skipped: //p' "$LOG/ctest.table")" = 0 ] || die "stage 8 (a ctest test was SKIPPED: its inputs are missing)"
		# the counts must reach the Task 1 baseline; a missing line (a skipped or crashed program) fails too
		num() { sed -n "s/^$1:.* $2 \([0-9][0-9]*\).*/\1/p" "$LOG/ctest.table" | head -1; }   # label, field word
		atleast() {  # label, field, baseline, zero-field
			local v z; v=$(num "$1" "$2"); z=$(num "$1" "$4")
			[ -n "$v" ] && [ "$v" -ge "$3" ] || die "stage 8 ($1 $2 ${v:-missing} < baseline $3)"
			[ "$z" = 0 ] || die "stage 8 ($1 $4 ${z:-missing}, must be 0)"
		}
		sed -i 's/^ph_tests: \([0-9]*\) passed, \([0-9]*\) failed/ph_tests: passed \1 failed \2/; s/^gcode_rt_tests: \([0-9]*\) passed, \([0-9]*\) failed/gcode_rt_tests: passed \1 failed \2/' "$LOG/ctest.table"
		atleast ph_tests passed 13352 failed
		atleast gcode_rt_tests passed 8685 failed
		atleast ratos_diff match 936 mismatch
		atleast gcode_rt_diff match 48 mismatch
		say "baseline (Task 1 as-built): ph_tests >= 13352, gcode_rt_tests >= 8685, ratos_diff match >= 936, gcode_rt_diff --synthetic match >= 48, 0 skipped; all met by the lines above   [ok]"
	}
fi

echo
[ -n "$ONLY" ] && { echo "gate: stages $ONLY done (partial run, no verdict)"; exit 0; }
[ "$DRY" = 1 ] && { echo "gate: dry run, nothing executed"; exit 0; }
if grep -h -q 'FAIL' "$LOG"/*.table 2>/dev/null; then echo "GATE G1-G10: FAIL (a table line)"; exit 1; fi
echo "GATE G1-G10: PASS"
