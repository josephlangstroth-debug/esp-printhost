#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# T0 self-test of host/tools/kc_gate.sh and host/tools/kc_gate/lib.sh (contract section 5.4, amendments 3, 50, 54, 56). Laptop: bash only, no
# cluster job and no compiler: every run is a --dry-run or uses fixture gate scripts (KC_GATE_SCRIPTS) whose stages only print lines; the
# shared stages paths and old are skipped through KC_GATE_SKIP_SHARED=1 (honoured together with KC_GATE_TEST=1 only).
# Run: bash host/tools/kc_gate/test_gate.sh        last line: gate tests: ok (24 checks)
set -u
ROOT=$(git rev-parse --show-toplevel) || exit 2
cd "$ROOT" || exit 2
T=$(mktemp -d "${TMPDIR:-/tmp}/kc-gate-test.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
export TMPDIR=$T   # the dispatcher's log directories land here and vanish with it
unset GATE_PREFIX JOGELAB_NODE JOGELAB_CPUS JOGELAB_MEM
for v in $(compgen -e | grep '^KC_'); do unset "$v"; done   # an inherited override would change the runs below

GATE="bash host/tools/kc_gate.sh"
n=0
OUT=
RC=0
die() { echo "gate tests: FAIL: $*" >&2; exit 1; }
pass() { n=$((n + 1)); }
last() { printf '%s\n' "$OUT" | tail -n 1; }

# stage list printed by a dry run: "1:inputs 2:selftest ..."
list() { printf '%s\n' "$OUT" | sed -n 's/^=== stage \([0-9]*\): \(.*\)/\1:\2/p' | paste -sd' '; }

# an empty script directory: the dry runs below must not depend on the gate scripts the tracks add later
mkdir "$T/empty"
dry() { OUT=$(KC_GATE_TEST=1 KC_GATE_SCRIPTS=$T/empty $GATE "$@" --dry-run 2>&1); RC=$?; }

# fixture gate scripts: g0.sh with stages 1-8 printing "x [ok]" plus the overrides given as arguments (one function definition each)
fixture() {  # dir overrides...
	local d=$1 s; shift
	mkdir -p "$d"
	{
		for s in inputs selftest virtual real roundtrip rounding sensitivity manifest; do echo "stage_G0_$s() { echo \"x [ok]\"; }"; done
		for s in "$@"; do echo "$s"; done
	} > "$d/g0.sh"
}
# run <scripts dir> <args...>: a real run with the shared stages skipped; sets OUT and RC
run() { local d=$1; shift; OUT=$(KC_GATE_TEST=1 KC_GATE_SKIP_SHARED=1 KC_GATE_SCRIPTS=$d $GATE "$@" 2>&1); RC=$?; }
# expect <what> <last line> <exit code>
expect() {
	[ "$(last)" = "$2" ] || { printf '%s\n' "$OUT" >&2; die "$1: last line '$(last)', want '$2'"; }
	[ "$RC" -eq "$3" ] || { printf '%s\n' "$OUT" >&2; die "$1: exit $RC, want $3"; }
	pass
}

# 1-5: the stage list of every gate, in the order of contract 5.4
want_list() {  # gate expected
	dry "$1"
	[ "$(list)" = "$2" ] || { printf '%s\n' "$OUT" >&2; die "stage list of $1 is '$(list)', want '$2'"; }
	pass
}
want_list G0 "1:inputs 2:selftest 3:virtual 4:real 5:roundtrip 6:rounding 7:sensitivity 8:manifest 9:paths 10:old"
want_list G1 "1:build 2:unit 3:vectors 4:sweep 5:recorded 6:aarch64 7:lint 8:paths 9:old"
want_list G2 "1:build 2:replay 3:twin 4:lto 5:aarch64 6:paths 7:old"
want_list G3 "1:build 2:unit 3:python 4:cpp 5:sanitizers 6:crosscheck 7:paths 8:old"
want_list GCH "1:qemu 2:pc 3:image 4:run 5:identity 6:opcounts 7:paths 8:old"

# 6, 7: all --dry-run prints 42 stage lines and ends with the dry-run line
dry all
c=$(printf '%s\n' "$OUT" | grep -c '^=== stage ')
[ "$c" -eq 42 ] || { printf '%s\n' "$OUT" >&2; die "all --dry-run printed $c stage lines, want 42"; }
pass
expect "all --dry-run last line" "gate: dry run, nothing executed" 0

# 8, 9: the job prefix: GATE_PREFIX overrides, the default follows --track
OUT=$(GATE_PREFIX=zz- KC_GATE_TEST=1 KC_GATE_SCRIPTS=$T/empty $GATE G0 --dry-run 2>&1); RC=$?
printf '%s\n' "$OUT" | grep -q -e '--name zz-old' || { printf '%s\n' "$OUT" >&2; die "GATE_PREFIX=zz- prints no command with --name zz-old"; }
pass
dry G0 --track p1
printf '%s\n' "$OUT" | grep -q -e '--name s2-p1-old' || { printf '%s\n' "$OUT" >&2; die "--track p1 prints no command with --name s2-p1-old"; }
pass

# 10: an unknown gate exits 2
OUT=$($GATE G9 --dry-run 2>&1); RC=$?
[ "$RC" -eq 2 ] || { printf '%s\n' "$OUT" >&2; die "unknown gate G9: exit $RC, want 2"; }
pass

# 11: all eight stages of a fixture G0 print x [ok]: PASS
fixture "$T/f1"
run "$T/f1" G0
expect "PASS" "GATE G0: PASS" 0

# 12: a stage that prints a [FAIL line: FAIL with the stage name
fixture "$T/f2" 'stage_G0_selftest() { echo "y [FAIL: crit]"; }'
run "$T/f2" G0
expect "FAIL" "GATE G0: FAIL (selftest)" 1

# 13, 14: kc_partial: accepted with --branch (exit 0), a failure without
fixture "$T/f3" 'stage_G0_virtual() { kc_partial "needs P1"; }'
run "$T/f3" G0 --branch
expect "partial with --branch" "GATE G0: PASS (partial: needs P1)" 0
run "$T/f3" G0
expect "partial without --branch" "GATE G0: FAIL (virtual)" 1

# 15: --only runs the named stages and gives no verdict
run "$T/f1" G0 --only 1,2
expect "--only" "gate: stages 1,2 done (partial run, no verdict)" 0
printf '%s\n' "$OUT" | grep -q '^=== stage 3:' && { printf '%s\n' "$OUT" >&2; die "--only 1,2 ran stage 3"; }

# 16, 17: a killed job (output but a non-zero status) and a silent one (no output, status 0) both fail
fixture "$T/f4" 'stage_G0_real() { echo "z [ok]"; return 1; }'
run "$T/f4" G0
expect "killed stage" "GATE G0: FAIL (real)" 1
fixture "$T/f5" 'stage_G0_roundtrip() { :; }'
run "$T/f5" G0
expect "silent stage" "GATE G0: FAIL (roundtrip)" 1

# 18: a stage function sees GATE_PREFIX and GP exported to its children, from GATE_PREFIX and from the --track default
fixture "$T/f6" 'stage_G0_inputs() { echo "prefix=$(sh -c "echo \$GATE_PREFIX") gp=$(sh -c "echo \$GP") [ok]"; }'
OUT=$(GATE_PREFIX=qq- KC_GATE_TEST=1 KC_GATE_SKIP_SHARED=1 KC_GATE_SCRIPTS=$T/f6 $GATE G0 --only 1 2>&1); RC=$?
printf '%s\n' "$OUT" | grep -qx 'prefix=qq- gp=qq- \[ok\]' || { printf '%s\n' "$OUT" >&2; die "stage did not see GATE_PREFIX=qq- (and GP)"; }
run "$T/f6" G0 --only 1 --track p1
printf '%s\n' "$OUT" | grep -qx 'prefix=s2-p1- gp=s2-p1- \[ok\]' || { printf '%s\n' "$OUT" >&2; die "stage did not see the --track p1 default prefix"; }
pass

# 19: a test knob without KC_GATE_TEST=1 is ignored with a message, and the dry run lists the shared stages as not skipped
OUT=$(KC_GATE_SKIP_SHARED=1 $GATE G0 --dry-run 2>&1); RC=$?
printf '%s\n' "$OUT" | grep -qx 'gate: ignoring test knob KC_GATE_SKIP_SHARED' || { printf '%s\n' "$OUT" >&2; die "no 'ignoring test knob' line"; }
printf '%s\n' "$OUT" | grep -q 'skipped (test)' && { printf '%s\n' "$OUT" >&2; die "shared stages skipped without KC_GATE_TEST=1"; }
printf '%s\n' "$OUT" | grep -q -e '--name s2-p0-old' || { printf '%s\n' "$OUT" >&2; die "the old stage did not print its command"; }
# and the active knobs are listed at the top when the test mode is on
OUT=$(KC_GATE_TEST=1 KC_GATE_SKIP_SHARED=1 KC_GATE_SCRIPTS=$T/empty $GATE G0 --dry-run 2>&1)
printf '%s\n' "$OUT" | grep -qx 'gate: override KC_GATE_SKIP_SHARED=1' || { printf '%s\n' "$OUT" >&2; die "an active KC_ override is not printed"; }
pass

# 20: --branch is rejected with --track m and with all (exit 2, same message)
for args in "G0 --branch --track m" "all --branch"; do
	OUT=$($GATE $args --dry-run 2>&1); RC=$?
	[ "$RC" -eq 2 ] || { printf '%s\n' "$OUT" >&2; die "$args: exit $RC, want 2"; }
	printf '%s\n' "$OUT" | grep -qF 'kc_gate: --branch is a per-track option' || { printf '%s\n' "$OUT" >&2; die "$args: message missing"; }
done
pass

# 21: two kc_partial calls (in two stages) are joined in call order
fixture "$T/f7" 'stage_G0_virtual() { kc_partial "a"; }' 'stage_G0_rounding() { kc_partial "b"; }'
run "$T/f7" G0 --branch
expect "two partial notes" "GATE G0: PASS (partial: a, b)" 0

# 22: all stops at the first gate that ends FAIL (exit 1) and prints no later gate
run "$T/f2" all
expect "all stops at a failing gate" "GATE G0: FAIL (selftest)" 1
printf '%s\n' "$OUT" | grep -q '^=== gate G1' && { printf '%s\n' "$OUT" >&2; die "all went on to G1 after G0 failed"; }
printf '%s\n' "$OUT" | grep -q '^=== gate G0' || { printf '%s\n' "$OUT" >&2; die "all printed no gate header"; }

# 23: the run string of the old stage holds no single quote (jogelab-test.sh puts it inside single quotes remotely, amendment 54)
OUT=$(GATE_PREFIX=zz- KC_GATE_TEST=1 KC_GATE_SCRIPTS=$T/empty $GATE G0 --only 10 --dry-run 2>&1)
line=$(printf '%s\n' "$OUT" | grep -e '--run ' | head -n 1)
[ -n "$line" ] || { printf '%s\n' "$OUT" >&2; die "the old stage printed no --run line"; }
s=${line#*--run }
s=${s#\'}
s=${s%\'}
case $s in *\'*) die "the old stage run string contains a single quote" ;; esac
[ -n "$s" ] || die "the old stage run string is empty"
pass

# 24: G1 stage 5 (g1_recorded_compare of g1.sh; final review I2): every kind of G1_REC_KINDS must have records whatever the record variant produced, so a
# variant that stops patching a site cannot turn a kind into "n=0 [ok]", and the SSE2 line fails when the file holds no log, exp or mathpow record. The two
# cluster jobs are replaced by canned output (the same lines on both sides); the kind counting, the per-kind cmp and the verdict lines run for real.
g1_check() {  # called only inside $( ), so that g1.sh's variables and functions never reach the checks around it
	local R=$T/g1chk REC LIBM
	LOG=$R/log GP=zz- DRY=0
	mkdir -p "$R/can" "$LOG"
	. host/tools/kc_gate/g1.sh
	g1_init
	g1_spawn() { cp "$R/can/$3.stdout" "$G1D/$3.stdout"; echo 0 > "$G1D/$3.rc"; }   # <class> <limit> <name> <cmd...>: canned output instead of a job
	g1_wait_all() { :; }
	REC=$R/recorded.jsonl LIBM=$R/recorded_libm.jsonl
	: > "$REC"
	for k in "$@"; do printf '{"fn": "%s", "x": "0x1p+0"}\n{"fn": "%s", "x": "0x1p+1"}\n' "$k" "$k" >> "$REC"; done
	grep -E '"fn": *"(log|exp|mathpow)"' "$REC" > "$LIBM" || : > "$LIBM"
	{
		echo "=== fma rc=0"; awk -v n="$(wc -l < "$REC")" 'BEGIN { for (i = 1; i <= n; i++) printf "%016x\n", i }'
		echo "=== sse2 rc=0"; awk -v n="$(wc -l < "$LIBM")" 'BEGIN { for (i = 1; i <= n; i++) printf "%016x\n", i }'
		echo "=== err"
	} > "$R/can/rec-cpp.stdout"
	cp "$R/can/rec-cpp.stdout" "$R/can/rec-ref.stdout"
	g1_recorded_compare "$REC" "$LIBM" "$EXTRA"
}
all7="pow2 pow3 sum round log exp mathpow"
OUT=$(EXTRA="" g1_check $all7 2>&1)                                   # a positive control: all seven kinds
[ "$(printf '%s\n' "$OUT" | grep -c ' n=2 \[ok\]$')" -eq 7 ] || { printf '%s\n' "$OUT" >&2; die "g1 recorded: all seven kinds present did not print seven 'n=2 [ok]' lines"; }
printf '%s\n' "$OUT" | grep -qxF 'g1 recorded sse2 log exp mathpow n=6 [ok]' || { printf '%s\n' "$OUT" >&2; die "g1 recorded: no sse2 'n=6 [ok]' line for all seven kinds"; }
printf '%s\n' "$OUT" | grep -q 'FAIL' && { printf '%s\n' "$OUT" >&2; die "g1 recorded: a FAIL with all seven kinds present"; }
OUT=$(EXTRA="pow2 sum round" g1_check pow2 pow3 sum round log mathpow 2>&1)   # no exp record, and the caller names only the weak kinds
printf '%s\n' "$OUT" | grep -qxF 'g1 recorded exp n=0 [FAIL: no recorded exp input]' || { printf '%s\n' "$OUT" >&2; die "g1 recorded: a missing exp kind was not a FAIL"; }
printf '%s\n' "$OUT" | grep -qxF 'g1 recorded sse2 log exp mathpow n=4 [ok]' || { printf '%s\n' "$OUT" >&2; die "g1 recorded: the sse2 line of the log and mathpow records is not 'n=4 [ok]'"; }
OUT=$(EXTRA="" g1_check pow2 pow3 sum round 2>&1)                     # no log, exp or mathpow record at all
for k in log exp mathpow; do
	printf '%s\n' "$OUT" | grep -qxF "g1 recorded $k n=0 [FAIL: no recorded $k input]" || { printf '%s\n' "$OUT" >&2; die "g1 recorded: missing $k kind was not a FAIL"; }
done
printf '%s\n' "$OUT" | grep -qxF 'g1 recorded sse2 log exp mathpow n=0 [FAIL: no log/exp/mathpow record]' || { printf '%s\n' "$OUT" >&2; die "g1 recorded: the sse2 line says [ok] or the wrong text with no log/exp/mathpow record"; }
OUT=$(EXTRA="foo" g1_check $all7 foo 2>&1)                            # a kind W1 recorded that G1_REC_KINDS does not list is required on top of them
printf '%s\n' "$OUT" | grep -qxF 'g1 recorded foo n=2 [ok]' || { printf '%s\n' "$OUT" >&2; die "g1 recorded: an extra kind of the caller was not checked"; }
OUT=$(EXTRA="foo" g1_check $all7 2>&1)
printf '%s\n' "$OUT" | grep -qxF 'g1 recorded foo n=0 [FAIL: no recorded foo input]' || { printf '%s\n' "$OUT" >&2; die "g1 recorded: an extra kind without records was not a FAIL"; }
pass

[ "$n" -eq 24 ] || die "ran $n checks, want 24"
echo "gate tests: ok ($n checks)"
