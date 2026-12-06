#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# T0 self-test of host/tools/kc_gate.sh and host/tools/kc_gate/lib.sh (contract section 5.4, amendments 3, 50, 54, 56). Laptop: bash only, no
# cluster job and no compiler: every run is a --dry-run or uses fixture gate scripts (KC_GATE_SCRIPTS) whose stages only print lines; the
# shared stages paths and old are skipped through KC_GATE_SKIP_SHARED=1 (honoured together with KC_GATE_TEST=1 only).
# Run: bash host/tools/kc_gate/test_gate.sh        last line: gate tests: ok (<n> checks), n counted by pass()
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
want_list G4 "1:inputs 2:build 3:unit 4:pi 5:run 6:compare 7:labels 8:thermistor 9:sanitizers 10:paths 11:old"
want_list GCH "1:qemu 2:pc 3:image 4:run 5:identity 6:opcounts 7:paths 8:old"

# 6, 7: all --dry-run prints one stage line per entry of the tables (53: G0 10, G1 9, G2 7, G3 8, G4 11, GCH 8), one gate line per gate (6), and
# ends with the dry-run line. The total is computed from KC_STAGES_<gate> of lib.sh, so a new stage or gate changes one place only.
dry all
c=$(printf '%s\n' "$OUT" | grep -c '^=== stage ')
want_c=$(bash -c '. host/tools/kc_gate/lib.sh; t=0; for g in $KC_GATES; do v=KC_STAGES_$g; t=$((t + $(echo ${!v} | wc -w))); done; echo $t')
[ "$want_c" -eq 53 ] || die "the tables of lib.sh hold $want_c stages, want 53"
[ "$c" -eq "$want_c" ] || { printf '%s\n' "$OUT" >&2; die "all --dry-run printed $c stage lines, want $want_c"; }
c=$(printf '%s\n' "$OUT" | grep -c '^=== gate ')
[ "$c" -eq 6 ] || { printf '%s\n' "$OUT" >&2; die "all --dry-run printed $c gate lines, want 6"; }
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

# 25-37: the run1 probe of G0 stage 3 (g0_run1_state and g0_run1_prepare of g0.sh; contract 9 T0.1 and Changes 5, 38, 50) and kc_ref_all.sh --only. A PATH stub
# ssh drops its "-o X" pairs and the host word, maps the cluster root to a fixture directory with sed and runs the rest of the command text with
# bash -c, so the remote snippet of g0_run1_state really runs, over fixture trees below $FIXROOT/work/kc-g0/run1/<id>/. A second ssh stub exits 255
# (an unreadable cluster), and an mv that exits 1 stands in front of PATH for the failed --force move.
GW=$(. host/tools/kc_gate/lib.sh; . host/tools/kc_gate/g0.sh; g0_gw)
D=$(date +%Y%m%d)
IDS=$(. host/tools/kc_gate/lib.sh; . host/tools/kc_gate/g0.sh; g0_ids)
NEXP=$(bash -c '. host/tools/kc_gate/lib.sh; . host/tools/kc_gate/g0.sh; echo $G0_EXPECT')   # $KC_CORPUS_N of lib.sh (g0.sh needs lib.sh sourced first): the checks read it
NSC=$(find host/test/kc/scenarios -name '*.json' | wc -l)
mkdir -p "$T/bin" "$T/bin255" "$T/mvfail"
cat > "$T/bin/ssh" <<'EOF'
#!/bin/bash
while [ "${1:-}" = -o ]; do shift 2; done
shift
cmd=$(printf '%s ' "$@" | sed "s|/shared/home/hpc/ratos-esp/kc|$FIXROOT|g")
exec bash -c "$cmd"
EOF
printf '#!/bin/sh\nexit 255\n' > "$T/bin255/ssh"
printf '#!/bin/sh\nexit 1\n' > "$T/mvfail/mv"
chmod +x "$T/bin/ssh" "$T/bin255/ssh" "$T/mvfail/mv"
XP=   # extra PATH directories in front of the working ssh stub, each followed by a colon
FIXROOT=
state() { FIXROOT=$FIXROOT PATH=$XP$T/bin:$PATH bash -c ". host/tools/kc_gate/lib.sh; . host/tools/kc_gate/g0.sh; g0_run1_state $GW"; }
prep() { FIXROOT=$FIXROOT PATH=$XP$T/bin:$PATH FORCE=$1 DRY=0 bash -c ". host/tools/kc_gate/lib.sh; . host/tools/kc_gate/g0.sh; g0_run1_prepare $GW"; }
# mkfix <root>: a complete run1 for every id of g0_ids
mkfix() {
	local id f
	for id in $IDS; do
		mkdir -p "$1/work/kc-g0/run1/$id"
		for f in m.jsonl meta.json t.tape.jsonl; do : > "$1/work/kc-g0/run1/$id/$f"; done
	done
}
nprev() { find "$FIXROOT/work/kc-g0" -maxdepth 1 -name 'run1.prev.*' | wc -l; }
# want_prep <what> <rc> <line>: the last prep call (PO, PRC) returned <rc> and printed exactly <line>
want_prep() {
	[ "$PRC" -eq "$2" ] || die "$1: prep returned $PRC, want $2 (output: $PO)"
	[ "$PO" = "$3" ] || die "$1: prep printed '$PO', want '$3'"
}

# 25: a complete run1: the state is complete and the keep line is printed (return 10)
FIXROOT=$T/fx1; mkfix "$FIXROOT"
[ "$(state)" = complete ] || die "complete run1: state '$(state)'"
PO=$(prep 0); PRC=$?
want_prep "complete run1" 10 "virtual run 1: the $NEXP references of $GW/run1 are kept (--force regenerates them) [ok]"
pass

# 26: no run1: the state is absent and run 1 is generated (return 0)
FIXROOT=$T/fx2; mkdir -p "$FIXROOT/work/kc-g0"
[ "$(state)" = absent ] || die "absent run1: state '$(state)'"
PO=$(prep 0); PRC=$?
want_prep "absent run1" 0 ""
pass

# 27: one directory removed (m02, an id before and after T0.4): the state is "missing m02" and the FAIL line names it (return 1)
FIXROOT=$T/fx3; mkfix "$FIXROOT"; rm -rf "$FIXROOT/work/kc-g0/run1/m02"
[ "$(state)" = "missing m02" ] || die "run1 without m02: state '$(state)'"
PO=$(prep 0); PRC=$?
want_prep "run1 without m02" 1 "virtual run 1 [FAIL: run1 is missing m02: repair it, add the ids with kc_ref_all.sh --only, or pass --force]"
pass

# 28: a file removed from one directory (m03/meta.json): the state is "incomplete m03" (return 1)
FIXROOT=$T/fx4; mkfix "$FIXROOT"; rm -f "$FIXROOT/work/kc-g0/run1/m03/meta.json"
[ "$(state)" = "incomplete m03" ] || die "run1 with m03 incomplete: state '$(state)'"
PO=$(prep 0); PRC=$?
want_prep "run1 with m03 incomplete" 1 "virtual run 1 [FAIL: run1 is incomplete m03: repair it, add the ids with kc_ref_all.sh --only, or pass --force]"
pass

# 29: an ssh that exits 255: the state is unreadable and nothing is regenerated, with or without --force; --force moves nothing then
FIXROOT=$T/fx5; mkfix "$FIXROOT"; XP=$T/bin255:
[ "$(state)" = unreadable ] || die "ssh status 255: state '$(state)'"
PO=$(prep 0); PRC=$?
[ "$PRC" -eq 1 ] || die "unreadable run1: prep 0 returned $PRC, want 1"
PO=$(prep 1); PRC=$?
XP=
[ "$PRC" -eq 1 ] || die "unreadable run1: prep 1 returned $PRC, want 1"
case $PO in "virtual run 1 [FAIL: run1 is unreadable"*) ;; *) die "unreadable run1: prep 1 printed '$PO'" ;; esac
case $PO in *"pass --force"*) die "unreadable run1: the FAIL line offers --force" ;; esac
[ "$(nprev)" -eq 0 ] || die "unreadable run1: --force left a run1.prev.* behind"
[ -d "$FIXROOT/work/kc-g0/run1" ] || die "unreadable run1: run1 is gone"
pass

# 30: --force on a complete run1: a failed move is a FAIL (return 1, no [ok] line, run1 untouched); the move itself sets run1 aside as run1.prev.<date>
FIXROOT=$T/fx6; mkfix "$FIXROOT"; XP=$T/mvfail:
PO=$(prep 1); PRC=$?
XP=
want_prep "failed move" 1 "virtual run 1 [FAIL: cannot move run1 to run1.prev.$D]"
[ -d "$FIXROOT/work/kc-g0/run1" ] || die "failed move: run1 is gone"
[ ! -e "$FIXROOT/work/kc-g0/run1.prev.$D" ] || die "failed move: run1.prev.$D exists"
PO=$(prep 1); PRC=$?
want_prep "move" 0 "virtual run 1: previous run1 kept as run1.prev.$D [ok]"
[ -d "$FIXROOT/work/kc-g0/run1.prev.$D" ] || die "move: run1.prev.$D does not exist"
[ ! -e "$FIXROOT/work/kc-g0/run1" ] || die "move: run1 still exists"
pass

# 31: a second --force the same day on a rebuilt run1 goes to run1.prev.<date>-2 (the first one stays)
mkfix "$FIXROOT"
PO=$(prep 1); PRC=$?
want_prep "second move" 0 "virtual run 1: previous run1 kept as run1.prev.$D-2 [ok]"
[ -d "$FIXROOT/work/kc-g0/run1.prev.$D-2" ] || die "second move: run1.prev.$D-2 does not exist"
[ -d "$FIXROOT/work/kc-g0/run1.prev.$D" ] || die "second move: run1.prev.$D is gone"
[ ! -e "$FIXROOT/work/kc-g0/run1" ] || die "second move: run1 still exists"
pass

# 32: --force with an absent run1 moves nothing and returns 0
FIXROOT=$T/fx8; mkdir -p "$FIXROOT/work/kc-g0"
PO=$(prep 1); PRC=$?
want_prep "force on absent run1" 0 ""
[ "$(nprev)" -eq 0 ] || die "force on absent run1: a run1.prev.* exists"
pass

# 33, 34: the dry run of stage 3 prints the probe command (with the connect timeout) and, under --force, the run1.prev move
OUT=$($GATE G0 --only 3 --dry-run 2>&1)
printf '%s\n' "$OUT" | grep -q 'ConnectTimeout=15' || { printf '%s\n' "$OUT" >&2; die "G0 --only 3 --dry-run prints no probe command with ConnectTimeout=15"; }
pass
OUT=$($GATE G0 --only 3 --dry-run --force 2>&1)
printf '%s\n' "$OUT" | grep -q 'run1\.prev' || { printf '%s\n' "$OUT" >&2; die "G0 --only 3 --dry-run --force prints no run1.prev move"; }
pass

# 35: kc_ref_all.sh --only m01,m02 --dry-run lists exactly two jobs and counts the selection against the whole corpus
OUT=$(bash host/tools/kc_ref/kc_ref_all.sh host/test/kc/scenarios /shared/x --only m01,m02 --dry-run 2>&1); RC=$?
[ "$RC" -eq 0 ] || { printf '%s\n' "$OUT" >&2; die "kc_ref_all --only m01,m02 --dry-run: exit $RC"; }
[ "$(printf '%s\n' "$OUT" | grep -c '^kc_ref_all: job ')" -eq 2 ] || { printf '%s\n' "$OUT" >&2; die "kc_ref_all --only m01,m02 --dry-run: not two job lines"; }
printf '%s\n' "$OUT" | grep -q '^kc_ref_all: job .* m01$' || { printf '%s\n' "$OUT" >&2; die "kc_ref_all --only: no job line for m01"; }
printf '%s\n' "$OUT" | grep -q '^kc_ref_all: job .* m02$' || { printf '%s\n' "$OUT" >&2; die "kc_ref_all --only: no job line for m02"; }
[ "$(printf '%s\n' "$OUT" | tail -n 1)" = "kc_ref_all: dry run, 2 of $NSC scenarios, nothing executed" ] || { printf '%s\n' "$OUT" >&2; die "kc_ref_all --only: wrong last line"; }
pass

# 36: an unknown id is a usage error (exit 2)
OUT=$(bash host/tools/kc_ref/kc_ref_all.sh host/test/kc/scenarios /shared/x --only zz --dry-run 2>&1); RC=$?
[ "$RC" -eq 2 ] || { printf '%s\n' "$OUT" >&2; die "kc_ref_all --only zz: exit $RC, want 2"; }
pass

# 37: --only together with --skip is a usage error (exit 2)
OUT=$(bash host/tools/kc_ref/kc_ref_all.sh host/test/kc/scenarios /shared/x --only m01 --skip m02 --dry-run 2>&1); RC=$?
[ "$RC" -eq 2 ] || { printf '%s\n' "$OUT" >&2; die "kc_ref_all --only m01 --skip m02: exit $RC, want 2"; }
pass

# 38: a relative --fetch LOCAL_DIR exits 2 before any ssh (the argument checks come first)
OUT=$(bash host/tools/kc_ref/kc_noble.sh --name x --fetch out:rel/dir -- true 2>&1); RC=$?
[ "$RC" -eq 2 ] || { printf '%s\n' "$OUT" >&2; die "kc_noble --fetch out:rel/dir: exit $RC, want 2"; }
printf '%s\n' "$OUT" | grep -q 'kc_noble: --fetch LOCAL_DIR must be absolute' || { printf '%s\n' "$OUT" >&2; die "kc_noble --fetch out:rel/dir: no 'must be absolute' text"; }
pass

# 39: the dry run of G0 stages 4 and 8 prints exactly two --fetch options and both carry an absolute LOCAL_DIR
OUT=$(bash host/tools/kc_gate.sh G0 --dry-run --only 4,8 2>&1); RC=$?
[ "$(printf '%s\n' "$OUT" | grep -c -e '--fetch ')" -eq 2 ] || { printf '%s\n' "$OUT" >&2; die "G0 --dry-run --only 4,8: not two lines with --fetch"; }
[ "$(printf '%s\n' "$OUT" | grep -c -e '--fetch out:/')" -eq 2 ] || { printf '%s\n' "$OUT" >&2; die "G0 --dry-run --only 4,8: a --fetch LOCAL_DIR is not absolute"; }
pass

# 40: the corpus pins (contract 8.4, D38): lib.sh holds the three literals, g0.sh reads them and holds no literal 28 for G0_EXPECT
[ "$(grep -c 'G0_EXPECT=28' host/tools/kc_gate/g0.sh)" -eq 0 ] || die "g0.sh still sets G0_EXPECT=28"
for pin in 'G0_EXPECT=$KC_CORPUS_N' '$KC_REF_TEST_FILES_N' '$KC_NEG_N'; do
	grep -Fq -e "$pin" host/tools/kc_gate/g0.sh || die "g0.sh does not read $pin"
done
for line in KC_CORPUS_N=32 KC_REF_TEST_FILES_N=12 KC_NEG_N=42; do
	grep -qx -e "$line" host/tools/kc_gate/lib.sh || die "lib.sh lacks the line $line"
done
pass

# 41: the usage line of a bare kc_gate.sh is built from the tables and exits 2; an unknown track is a usage error (exit 2); --track p3 gives the s2-p3- prefix
OUT=$($GATE 2>&1); RC=$?
expect "usage line" "usage: kc_gate.sh G0|G1|G2|G3|G4|GCH|all [--track p0|p1|p2|p3|p10|m] [--branch] [--dry-run] [--force] [--only N[,N...]]" 2
OUT=$($GATE G0 --track p9 --dry-run 2>&1); RC=$?
[ "$RC" -eq 2 ] || { printf '%s\n' "$OUT" >&2; die "--track p9: exit $RC, want 2"; }
printf '%s\n' "$OUT" | grep -q "^kc_gate: unknown track 'p9'" || { printf '%s\n' "$OUT" >&2; die "--track p9: message missing"; }
pass
dry G0 --track p3
printf '%s\n' "$OUT" | grep -q -e '--name s2-p3-old' || { printf '%s\n' "$OUT" >&2; die "--track p3 prints no command with --name s2-p3-old"; }
pass

# 42: the track table: KC_TRACKS holds the six tracks in order and kc_track_prefix reads it (an unknown track returns 1 and prints nothing)
[ "$(bash -c '. host/tools/kc_gate/lib.sh; echo $KC_TRACKS')" = "p0:s2-p0- p1:s2-p1- p2:s2-p2- p3:s2-p3- p10:s2-p10- m:s2-m-" ] || die "KC_TRACKS is not the table of contract 8.1"
for tp in p0:s2-p0- p1:s2-p1- p2:s2-p2- p3:s2-p3- p10:s2-p10- m:s2-m-; do
	[ "$(bash -c ". host/tools/kc_gate/lib.sh; kc_track_prefix ${tp%%:*}")" = "${tp#*:}" ] || die "kc_track_prefix ${tp%%:*} does not print ${tp#*:}"
done
OUT=$(bash -c '. host/tools/kc_gate/lib.sh; kc_track_prefix p9'); RC=$?
{ [ "$RC" -eq 1 ] && [ -z "$OUT" ]; } || die "kc_track_prefix p9: exit $RC, output '$OUT'"
[ "$(bash -c '. host/tools/kc_gate/lib.sh; kc_gate_script G4')" = g4.sh ] || die "kc_gate_script G4 is not g4.sh"
pass

# 43: no gate script holds a corpus literal in code (27 or 28): comment-only lines are exempt, and the two "--time 28" lines are minutes
out=$(grep -nE '\b(27|28)\b' host/tools/kc_gate/g?.sh host/tools/kc_gate/gchip.sh | grep -vE -e '--time 28' -e ':[0-9]+:[[:space:]]*#')
[ -z "$out" ] || { printf '%s\n' "$out" >&2; die "a gate script still holds the literal 27 or 28 in code"; }
pass

# 44-46: kc_corpus_check (a text filter over host/test/kc/refs.sha256 of the current directory) against fixture files
mkcorpus() {  # dir count [extra line]: a fixture host/test/kc/refs.sha256 with <count> scenario keys c/s<k>.json
	local d=$1 k h
	mkdir -p "$d/host/test/kc"
	: > "$d/host/test/kc/refs.sha256"
	h=$(printf '%064d' 0 | tr 0 a)
	for k in $(seq 1 "$2"); do echo "$h  scenarios/c/s$k.json" >> "$d/host/test/kc/refs.sha256"; done
	[ -z "${3:-}" ] || echo "$3" >> "$d/host/test/kc/refs.sha256"
}
cc() { OUT=$(cd "$1" && bash -c '. "$0/host/tools/kc_gate/lib.sh"; kc_corpus_check inputs' "$ROOT" 2>&1); RC=$?; }
mkcorpus "$T/cc32" 32
cc "$T/cc32"
[ "$OUT" = "inputs refs.sha256 holds 32 scenario keys [ok]" ] && [ "$RC" -eq 0 ] || die "kc_corpus_check with 32 keys: exit $RC, '$OUT'"
pass
mkcorpus "$T/cc33" 33
cc "$T/cc33"
[ "$OUT" = "inputs refs.sha256 [FAIL: 33 scenario keys in refs.sha256, expected 32]" ] && [ "$RC" -ne 0 ] || die "kc_corpus_check with 33 keys: exit $RC, '$OUT'"
pass
# a key of another extension does not count (a .gcode key next to 32 scenario keys), and the call is silent about nothing else
mkcorpus "$T/cc32g" 32 "$(printf '%064d' 0 | tr 0 b)  scenarios/c/s1.gcode"
cc "$T/cc32g"
[ "$OUT" = "inputs refs.sha256 holds 32 scenario keys [ok]" ] || die "kc_corpus_check: a .gcode key was counted ('$OUT')"
pass

# 47: G1 stage 5 reads KC_CORPUS_N: with 33 and a kc_run that reports 32 jobs the stage says "not 33 ok" (the old script printed 28 whatever the table said)
g1_n() {
	local R=$T/g1n
	mkdir -p "$R"
	LOG=$R/log GP=zz- DRY=0 KC_CORPUS_N=33
	mkdir -p "$LOG"
	. host/tools/kc_gate/g1.sh
	kc_run() { echo "kc_ref_all: 32 ok, 0 failed, 1 s"; }
	stage_G1_recorded
}
OUT=$(g1_n 2>&1)
printf '%s\n' "$OUT" | grep -qF 'not 33 ok]' || { printf '%s\n' "$OUT" >&2; die "g1 recorded with KC_CORPUS_N=33 and 32 ok: no 'not 33 ok]' text"; }
pass

# 48-50: kc_manifest_unchecked: the number of unchecked keys of a "manifest: ok" line, 0 when none, 1 when some, 2 for any other text (a text filter)
mu() { OUT=$(bash -c '. host/tools/kc_gate/lib.sh; kc_manifest_unchecked "$1"' _ "$1" 2>&1); RC=$?; }
mu "manifest: ok (450 keys checked, 0 unchecked)"
{ [ "$RC" -eq 0 ] && [ "$OUT" = 0 ]; } || die "kc_manifest_unchecked of 0 unchecked: exit $RC, '$OUT'"
pass
mu "manifest: ok (449 keys checked, 1 unchecked)"
{ [ "$RC" -eq 1 ] && [ "$OUT" = 1 ]; } || die "kc_manifest_unchecked of 1 unchecked: exit $RC, '$OUT'"
pass
mu "manifest: FAIL (2 problems)"
{ [ "$RC" -eq 2 ] && [ -z "$OUT" ]; } || die "kc_manifest_unchecked of a FAIL line: exit $RC, '$OUT'"
pass

# 51: G0 stage 1 accepts the manifest line "ok" only with 0 unchecked keys (kc_manifest_unchecked) and prints the corpus line of kc_corpus_check; the
# setup_inputs.sh call (bash) and the noble job (g0_nj) are replaced by canned output, the filters of the stage run for real
g0_inputs_chk() {  # <manifest line> <id count>: the lines of stage_G0_inputs for a canned job output
	local R=$T/g0in
	LOG=$R/log GP=zz- DRY=0
	mkdir -p "$LOG"
	. host/tools/kc_gate/lib.sh
	. host/tools/kc_gate/g0.sh
	bash() { echo "setup_inputs: ok (1 inputs)"; }
	g0_nj() { { echo manifest-begin; echo "$MLINE"; echo "manifest rc=0"; echo manifest-end; echo ids-begin; seq 1 "$NIDS"; echo ids-end; } > "$LOG/${GP}g0-inputs.out"; }
	stage_G0_inputs
}
OUT=$(MLINE="manifest: ok (450 keys checked, 0 unchecked)" NIDS=$NEXP g0_inputs_chk 2>&1)
printf '%s\n' "$OUT" | grep -qxF 'inputs manifest: ok (450 keys checked, 0 unchecked) [ok]' || { printf '%s\n' "$OUT" >&2; die "G0 stage 1: no ok line for 0 unchecked"; }
printf '%s\n' "$OUT" | grep -qxF "inputs refs.sha256 holds $NEXP scenario keys [ok]" || { printf '%s\n' "$OUT" >&2; die "G0 stage 1: no kc_corpus_check line"; }
printf '%s\n' "$OUT" | grep -q 'FAIL' && { printf '%s\n' "$OUT" >&2; die "G0 stage 1: a FAIL with 0 unchecked"; }
OUT=$(MLINE="manifest: ok (449 keys checked, 1 unchecked)" NIDS=$NEXP g0_inputs_chk 2>&1)
printf '%s\n' "$OUT" | grep -qxF 'inputs manifest --check [FAIL: manifest: ok (449 keys checked, 1 unchecked)]' || { printf '%s\n' "$OUT" >&2; die "G0 stage 1: 1 unchecked did not fail"; }
printf '%s\n' "$OUT" | grep -q 'keys checked, 1 unchecked) \[ok\]' && { printf '%s\n' "$OUT" >&2; die "G0 stage 1: 1 unchecked printed an ok line"; }
pass

echo "gate tests: ok ($n checks)"
