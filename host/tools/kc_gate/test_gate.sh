#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# T0 self-test of host/tools/kc_gate.sh and host/tools/kc_gate/lib.sh (contract section 5.4, amendments 3, 50, 54, 56). Laptop: bash only, no
# cluster job and no compiler: a run is a --dry-run, uses fixture gate scripts (KC_GATE_SCRIPTS) whose stages only print lines or judge canned job
# output (a filled G5-G7 stage: its job helpers gx_jt and gx_nj replaced, the branch name and the hand-offs it reads pinned, plan 3 Changes 149;
# no T0.12 stub stage is left in g5.sh-g7.sh, and a run that is no --dry-run never reaches a real G5-G7 stage body), or calls a gate function on
# canned text (gxt); the shared stages paths and old are skipped through KC_GATE_SKIP_SHARED=1 (honoured together with KC_GATE_TEST=1 only).
# Run: bash host/tools/kc_gate/test_gate.sh        last line: gate tests: ok (<n> checks), n counted by pass()
set -u
ROOT=$(git rev-parse --show-toplevel) || exit 2
cd "$ROOT" || exit 2
T=$(mktemp -d "${TMPDIR:-/tmp}/kc-gate-test.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
export TMPDIR=$T   # the dispatcher's log directories land here and vanish with it
unset GATE_PREFIX JOGELAB_NODE JOGELAB_CPUS JOGELAB_MEM GATE_TOOLS GCH_FW_DIR
for v in $(compgen -e | grep '^KC_'); do unset "$v"; done   # an inherited override would change the runs below

# No test may reach the cluster. kc_gate.sh calls kc_reap_src (one ssh) before its first stage in every run that is not a --dry-run, so the whole
# file runs with a stub ssh first on the PATH that only appends its arguments to $T/gate-ssh.log; a test that needs another ssh puts its own stub in front.
mkdir "$T/gbin"
printf '#!/bin/sh\necho "$*" >> "%s/gate-ssh.log"\n' "$T" > "$T/gbin/ssh"
chmod +x "$T/gbin/ssh"
PATH=$T/gbin:$PATH
[ "$(command -v ssh)" = "$T/gbin/ssh" ] || { echo "gate tests: FAIL: the stub ssh is not first on the PATH" >&2; exit 1; }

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
# SUF is the suffix of a PASS verdict line: a real run (run below) has two test knobs active, a dry run prints no verdict (GM6)
SUF=
KSUF=" (test knobs active: KC_GATE_SCRIPTS, KC_GATE_SKIP_SHARED, not a verdict)"
dry() { OUT=$(KC_GATE_TEST=1 KC_GATE_SCRIPTS=$T/empty $GATE "$@" --dry-run 2>&1); RC=$?; SUF=; }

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
run() { local d=$1; shift; OUT=$(KC_GATE_TEST=1 KC_GATE_SKIP_SHARED=1 KC_GATE_SCRIPTS=$d $GATE "$@" 2>&1); RC=$?; SUF=$KSUF; }
# expect <what> <last line> <exit code>: a wanted "GATE ...: PASS..." line gets the test-knob suffix after run (GM6); FAIL lines never do
expect() {
	local w=$2
	case $w in "GATE "*": PASS"*) w=$w$SUF ;; esac
	[ "$(last)" = "$w" ] || { printf '%s\n' "$OUT" >&2; die "$1: last line '$(last)', want '$w'"; }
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
want_list G5 "1:inputs 2:build 3:unit 4:pi 5:ckpt 6:run 7:compare 8:fuzz 9:sanitizers 10:paths 11:old"
want_list G6 "1:inputs 2:build 3:unit 4:pi 5:run 6:compare 7:sanitizers 8:paths 9:old"
want_list G7 "1:inputs 2:build 3:unit 4:pi 5:run 6:compare 7:fuzz 8:sanitizers 9:paths 10:old"
want_list GCH "1:qemu 2:pc 3:image 4:run 5:identity 6:opcounts 7:paths 8:old"

# 6, 7: all --dry-run prints one stage line per entry of the tables (83: G0 10, G1 9, G2 7, G3 8, G4 11, G5 11, G6 9, G7 10, GCH 8), one gate line
# per gate (9), and ends with the dry-run line. The total is computed from KC_STAGES_<gate> of lib.sh, so a new stage or gate changes one place only.
dry all
c=$(printf '%s\n' "$OUT" | grep -c '^=== stage ')
want_c=$(bash -c '. host/tools/kc_gate/lib.sh; t=0; for g in $KC_GATES; do v=KC_STAGES_$g; t=$((t + $(echo ${!v} | wc -w))); done; echo $t')
[ "$want_c" -eq 83 ] || die "the tables of lib.sh hold $want_c stages, want 83"
[ "$c" -eq "$want_c" ] || { printf '%s\n' "$OUT" >&2; die "all --dry-run printed $c stage lines, want $want_c"; }
c=$(printf '%s\n' "$OUT" | grep -c '^=== gate ')
[ "$c" -eq 9 ] || { printf '%s\n' "$OUT" >&2; die "all --dry-run printed $c gate lines, want 9"; }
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
OUT=$($GATE G99 --dry-run 2>&1); RC=$?
[ "$RC" -eq 2 ] || { printf '%s\n' "$OUT" >&2; die "unknown gate G99: exit $RC, want 2"; }
pass

# 53 (GM5): GATE_TOOLS and GCH_FW_DIR are printed like the KC_ variables, and only when set
OUT=$(GATE_TOOLS=/x GCH_FW_DIR=/y $GATE G0 --dry-run 2>&1); RC=$?
printf '%s\n' "$OUT" | grep -qxF 'gate: override GATE_TOOLS=/x' || { printf '%s\n' "$OUT" >&2; die "no 'gate: override GATE_TOOLS=/x' line"; }
printf '%s\n' "$OUT" | grep -qxF 'gate: override GCH_FW_DIR=/y' || { printf '%s\n' "$OUT" >&2; die "no 'gate: override GCH_FW_DIR=/y' line"; }
OUT=$($GATE G0 --dry-run 2>&1); RC=$?
printf '%s\n' "$OUT" | grep -q 'gate: override \(GATE_TOOLS\|GCH_FW_DIR\)=' && { printf '%s\n' "$OUT" >&2; die "an unset GATE_TOOLS or GCH_FW_DIR was printed"; }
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
# all7 is the live kind list of g1.sh (plan 3 T0.12: num extends G1_REC_KINDS after HO-0, so no pin here spells its length); the name stays
all7=$(bash -c '. host/tools/kc_gate/lib.sh; . host/tools/kc_gate/g1.sh; echo $G1_REC_KINDS')
OUT=$(EXTRA="" g1_check $all7 2>&1)                                   # a positive control: every kind of G1_REC_KINDS
[ "$(printf '%s\n' "$OUT" | grep -c ' n=2 \[ok\]$')" -eq $(echo $all7 | wc -w) ] || { printf '%s\n' "$OUT" >&2; die "g1 recorded: all $(echo $all7 | wc -w) kinds present did not print $(echo $all7 | wc -w) 'n=2 [ok]' lines"; }
printf '%s\n' "$OUT" | grep -qxF 'g1 recorded sse2 log exp mathpow n=6 [ok]' || { printf '%s\n' "$OUT" >&2; die "g1 recorded: no sse2 'n=6 [ok]' line for all $(echo $all7 | wc -w) kinds"; }
printf '%s\n' "$OUT" | grep -q 'FAIL' && { printf '%s\n' "$OUT" >&2; die "g1 recorded: a FAIL with all $(echo $all7 | wc -w) kinds present"; }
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
for line in KC_CORPUS_N=74 KC_REF_TEST_FILES_N=15 KC_NEG_N=45; do
	grep -qx -e "$line" host/tools/kc_gate/lib.sh || die "lib.sh lacks the line $line"
done
pass

# 41: the usage line of a bare kc_gate.sh is built from the tables and exits 2; an unknown track is a usage error (exit 2); --track p3 gives the s2-p3- prefix
OUT=$($GATE 2>&1); RC=$?
expect "usage line" "usage: kc_gate.sh G0|G1|G2|G3|G4|G5|G6|G7|GCH|all [--track p0|p1|p2|p3|p4|p10|m] [--branch] [--dry-run] [--force] [--only N[,N...]]" 2
OUT=$($GATE G0 --track p9 --dry-run 2>&1); RC=$?
[ "$RC" -eq 2 ] || { printf '%s\n' "$OUT" >&2; die "--track p9: exit $RC, want 2"; }
printf '%s\n' "$OUT" | grep -q "^kc_gate: unknown track 'p9'" || { printf '%s\n' "$OUT" >&2; die "--track p9: message missing"; }
pass
dry G0 --track p3
printf '%s\n' "$OUT" | grep -q -e '--name s2-p3-old' || { printf '%s\n' "$OUT" >&2; die "--track p3 prints no command with --name s2-p3-old"; }
pass

# 42: the track table: KC_TRACKS holds the seven tracks in order and kc_track_prefix reads it (an unknown track returns 1 and prints nothing)
[ "$(bash -c '. host/tools/kc_gate/lib.sh; echo $KC_TRACKS')" = "p0:s2-p0- p1:s2-p1- p2:s2-p2- p3:s2-p3- p4:s2-p4- p10:s2-p10- m:s2-m-" ] || die "KC_TRACKS is not the table of contract 8.1"
for tp in p0:s2-p0- p1:s2-p1- p2:s2-p2- p3:s2-p3- p4:s2-p4- p10:s2-p10- m:s2-m-; do
	[ "$(bash -c ". host/tools/kc_gate/lib.sh; kc_track_prefix ${tp%%:*}")" = "${tp#*:}" ] || die "kc_track_prefix ${tp%%:*} does not print ${tp#*:}"
done
OUT=$(bash -c '. host/tools/kc_gate/lib.sh; kc_track_prefix p9'); RC=$?
{ [ "$RC" -eq 1 ] && [ -z "$OUT" ]; } || die "kc_track_prefix p9: exit $RC, output '$OUT'"
[ "$(bash -c '. host/tools/kc_gate/lib.sh; kc_gate_script G4')" = g4.sh ] || die "kc_gate_script G4 is not g4.sh"
for g in 5 6 7; do
	[ "$(bash -c ". host/tools/kc_gate/lib.sh; kc_gate_script G$g")" = "g$g.sh" ] || die "kc_gate_script G$g is not g$g.sh"
done
pass

# plan 3 T0.12 (contract 8.4, Changes 79, 118): kc_hand_off_present: a fixture repository with and without the commit, and the whole-line rule
HO=$T/ho; git init -q "$HO"; git -C "$HO" -c user.name=kc-test -c user.email=kc-test@example.invalid commit -q --allow-empty -m x
hop() { (cd "$HO" && bash -c "set -uo pipefail; . $ROOT/host/tools/kc_gate/lib.sh; kc_hand_off_present $1"); }   # pipefail as kc_gate.sh runs it
hop HO-A && die "HO-A present in an empty history"
git -C "$HO" -c user.name=kc-test -c user.email=kc-test@example.invalid commit -q --allow-empty -m 'kc: hand-off HO-A'
hop HO-A || die "HO-A not found"; hop HO-B && die "HO-B found"
git -C "$HO" -c user.name=kc-test -c user.email=kc-test@example.invalid commit -q --allow-empty -m 'Merge of kc: hand-off HO-B'
hop HO-B && die "a subject that only contains the line matched"; pass
# the SIGPIPE case (a `grep -q` at the first match kills git, and under pipefail the pipeline returns 141): a long history, the subject on top and at the bottom
HL=$T/hol; git init -q "$HL"; gc() { git -C "$HL" -c user.name=kc-test -c user.email=kc-test@example.invalid commit -q --allow-empty "$@"; }
PAD=$(printf '%0220d' 0)   # a 220-character filler: 600 subjects are about 140 KB of `git log --format=%s`, over twice the 64 KiB pipe buffer, so git is still writing when `grep -q` exits
gc -m 'kc: hand-off HO-A'; for i in $(seq 600); do gc -m "filler commit $i $PAD"; done   # HO-A at the bottom
HO=$HL; hop HO-A || die "HO-A at the bottom of 601 commits not found"; pass
gc -m 'kc: hand-off HO-B'; hop HO-B || die "HO-B on top of 602 commits reported absent (SIGPIPE under pipefail)"; hop HO-B || die "second run"; hop HO-A || die "HO-A below 601 commits not found"; pass

# plan 3 T0.12 (contract 8.1, 8.4, 9 T0.12, Changes 7, 80): the stub scripts g5.sh, g6.sh and g7.sh of the REAL scripts directory. On a branch every
# stage but paths and old is a partial note ("g<n> <stage> partial (needs the gate track) [ok]"), so the verdict is PASS (partial: <those stages>);
# the merged tree accepts no partial, so stage 1 fails; a --dry-run off a branch passes every stage (the DRY line of each stub, F01).
# Changes 149: once the gate track fills a stage, the gate runs from a fixture scripts directory instead (<dir>): the real script with its job helpers
# gx_jt and gx_nj replaced by ones that write canned job output (and gx_branch_name pinned to s4-gate, so the run does not depend on the checked-out
# branch), so the filled stages judge canned lines and no job runs; <lines> are the lines the filled stages must print. The merged-tree run then uses
# the fixture directory too and runs only <only>, "<n>:<stage>" of a stage that is still a stub (default 1:inputs), which must fail. A gate with no
# stub stage left passes an empty <stub-stages> ("": no stub line is wanted) and as <only> a filled stage that the merged tree must reject on the
# canned output (G5: 3:unit, whose canned job runs only the group p4t0 of the branch, while the merged tree judges every group of the gate).
# Since G.14 no stub stage is left in G5, G6 or G7, so all three calls below use that form.
g5678_stubs() {  # gate partial-list [stub-stages dir lines only]
	local g=$1 p=$2 st=${3-${2//,/}} d=${4:-} want=${5:-} only=${6:-1:inputs} s
	OUT=$(env KC_GATE_TEST=1 KC_GATE_SKIP_SHARED=1 ${d:+KC_GATE_SCRIPTS=$d} $GATE "$g" --track p4 --branch 2>&1); RC=$?
	if [ -n "$d" ]; then SUF=$KSUF; else SUF=" (test knobs active: KC_GATE_SKIP_SHARED, not a verdict)"; fi
	expect "$g --track p4 --branch over the stubs" "GATE $g: PASS (partial: $p)" 0
	for s in $st; do
		printf '%s\n' "$OUT" | grep -qxF "g${g#G} $s partial (needs the gate track) [ok]" || { printf '%s\n' "$OUT" >&2; die "$g --branch: no stub line for $s"; }
	done
	while IFS= read -r s; do
		[ -z "$s" ] || printf '%s\n' "$OUT" | grep -qxF "$s" || { printf '%s\n' "$OUT" >&2; die "$g --branch: no line '$s'"; }
	done <<< "$want"
	OUT=$(env ${d:+KC_GATE_TEST=1 KC_GATE_SCRIPTS=$d} $GATE "$g" --track m --only "${only%%:*}" 2>&1); RC=$?; SUF=
	expect "$g --track m --only ${only%%:*} over the stubs" "GATE $g: FAIL (${only#*:})" 1
	OUT=$(env ${d:+KC_GATE_TEST=1 KC_GATE_SCRIPTS=$d} $GATE "$g" --dry-run 2>&1); RC=$?
	printf '%s\n' "$OUT" | grep -q '^GATE .*: FAIL' && { printf '%s\n' "$OUT" >&2; die "$g --dry-run over the stubs printed a FAIL verdict"; }
	expect "$g --dry-run over the stubs" "gate: dry run, nothing executed" 0
}
# G5 (G.2 filled stage 3 unit; G.3 stages 1 inputs, 2 build and 4 pi; G.4 stage 5 ckpt; G.6 stage 6 run; G.7 stage 7 compare; G.8 stage 9
# sanitizers; G.9 and G.10 stage 8 fuzz, so no stub stage is left in G5): the canned unit job lists p4t0_a, p4t0_b and p4run_c and runs the
# group p4t0 of the branch s4-gate (8.4); the canned inputs job holds KC_CORPUS_N ids, a clean manifest, every reference file and the fuzz lines at the pins of lib.sh; the canned pi job builds the homes its command names (the family, then the ids), so the pass line
# proves the stage passed "moves" and the 40 ids. The fixture reports HO-A and HO-B present (and no other hand-off), so stage ckpt runs its two
# canned jobs: the kc_run job of m21 (only for the run string of the stage: the home of stage pi, the output below the ckout directory, cleared
# first) and the --no-k compare of m21; and stage run its canned g5_run.sh job over the 40 ids (mode each on the homes of stage pi, output below the out
# directory, every channel, no plain run; m24 ends error_exit as its scenario expects); and stage compare its canned noble job (--cpus 4 --time
# 20): the canary of m01 (listed gcode_move, unlisted idle_timeout, the G5 list) with the five lines of a sound comparator, then the blocks of the
# 40 ids over the out directory, each with the G5 list pinned literally; m24's K compare differs, so the K summary is an [info] line that names it
# and the stage still passes; and stage sanitizers its two canned jobs, the ASan/UBSan unit job (the run string of 8.2 row 9 pinned literally:
# the KC_SANITIZE build of kc_p4_tests, its __asan_init count, every test) and the sanitized g5_run.sh job over m01, m17 and m33 (mode each on
# the homes of stage pi, output below the sanout directory, the plain run of stage run as the root it compares with, every channel), each
# run equal to the plain one on s and t; and stage fuzz its seventeen canned jobs with GX_PROGRAMS set to 8 (one program per reference shard, so
# that the compare judge, which calls gx_judge_cmp_id once per program, stays fast; the judge fixtures of G.9 and G.10 pin the counts of 1000
# and of the GXP override): the eight noble reference shards (--cpus 2 --time 20; shard k covers the kept indexes 125k+1 to 125k+125 and its canned
# output holds the program of its first index), the determinism job (20 programs, two runs, equal), the four kc_run jobs on jogelab-vm (job j over the scn
# directories of the shards 2j and 2j+1, home mode one on the stage pi home fuzz, output below the fzout directory, channels m,t,s) and the four
# noble compare jobs (job j: --no-k --all over the ref directories of the shards 2j and 2j+1 with the G5 list pinned literally). A job whose
# command is not the one the stage must send has no output (exit 1).
mkdir -p "$T/g5u"
{
	cat host/tools/kc_gate/g5.sh
	cat <<'FIX'
# test_gate.sh fixture (plan 3 contract Changes 149): the filled stages judge canned job output on the branch s4-gate; no job runs
gx_branch_name() { echo s4-gate; }
kc_hand_off_present() { [ "$1" = HO-A ] || [ "$1" = HO-B ]; }
# stage fuzz runs with GX_PROGRAMS 8 (one canned program per reference shard; the comment above the fixture in test_gate.sh): the real wrapper
# stage_G5_fuzz is kept as g5_fix_fuzz and called with GX_PROGRAMS local to it, so the other stages keep the 1000 of g5_lib.sh
eval "g5_fix_fuzz() $(declare -f stage_G5_fuzz | sed 1d)"
stage_G5_fuzz() { local GX_PROGRAMS=8; g5_fix_fuzz; }
gx_jt() {
	local i e j
	if [ "${DRY:-0}" = 1 ]; then echo "+ canned job $2 on $1 (targets $3)"; return 0; fi
	case $2:$1:$3:$4 in
		*-g5-unit:jogewindows:kc_p4_tests:*) printf 'list-begin\np4t0_a\np4t0_b\np4run_c\nlist-end\ngroup p4t0 rc=0 2 passed, 0 failed, 0 skipped\n' > "$LOG/$2.lines" ;;
		*-g5-build:jogewindows:kc_p4_tests:* | *-g5-runbuild:jogelab-vm:kc_run:*) echo "+ canned build $3" > "$LOG/$2.lines" ;;
		*-g5-ckpt:jogelab-vm:kc_run:"rm -rf "*"-g5-ckout/m21 && mkdir -p "*"-g5-ckout/m21 && ./kc_run --mode run --channels m,t --scenario \$HOSTSRC/test/kc/scenarios/m/m21.json --inputs "*" --pi "*"-g5-pi/out/pi/m21 --out "*"-g5-ckout/m21 > ckpt.log 2>&1; echo \"run m21 rc=\$? \$(tail -n 1 ckpt.log)\"")
			echo "run m21 rc=0 kc_run: m21 run done: end=eof_restart virtual_end=5 lines=1 m=21 m2=0 s=0 t=88 k=0 e=0" > "$LOG/$2.lines" ;;
		*-g5-run:jogelab-vm:kc_run:"sh \$HOSTSRC/tools/kc_gate/g5_run.sh ./kc_run "*"-g5-out "*" - - each "*"-g5-pi/out/pi $GX_IDS")
			{
				echo "inputs /canned/inputs"
				for i in $GX_IDS; do
					case $i in m24) e=error_exit ;; *) e=eof_restart ;; esac
					printf 'run %s rc=0 kc_run: %s run done: end=%s virtual_end=5 lines=4 m=30 m2=0 s=4 t=212 k=3 e=88\nexpect %s %s\nsan %s 0\n' "$i" "$i" "$e" "$i" "$e" "$i"
				done
			} > "$LOG/$2.lines" ;;
		*-g5-san:jogewindows:kc_p4_tests:"cmake -S \$HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_p4_tests && cd ../san && echo \"asan-init kc_p4_tests \$(nm kc_p4_tests | grep -c __asan_init)\" && ./kc_p4_tests")
			printf 'asan-init kc_p4_tests 3\nok   p4t0_a\nok   p4t0_b\n2 passed, 0 failed, 0 skipped\n' > "$LOG/$2.lines" ;;
		*-g5-sanrun:jogelab-vm:kc_run:"cmake -S \$HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_run && echo \"asan-init kc_run \$(nm ../san/kc_run | grep -c __asan_init)\" && sh \$HOSTSRC/tools/kc_gate/g5_run.sh ../san/kc_run "*"-g5-sanout "*" "*"-g5-out - each "*"-g5-pi/out/pi m01 m17 m33")
			{
				printf 'asan-init kc_run 9\ninputs /canned/inputs\n'
				for i in m01 m17 m33; do
					printf 'run %s rc=0 kc_run: %s run done: end=eof_restart virtual_end=5 lines=4 m=30 m2=0 s=4 t=212 k=3 e=88\nexpect %s eof_restart\nsan %s 0\nsame %s 0\n' "$i" "$i" "$i" "$i" "$i"
				done
			} > "$LOG/$2.lines" ;;
		*-g5-fzrun[0-3]:jogelab-vm:kc_run:*)
			j=${2##*-fzrun}
			case $4 in
				"sh \$HOSTSRC/tools/kc_gate/g5_run.sh ./kc_run "*"-g5-fzout "*" - m,t,s one "*"-g5-pi/out/pi/fuzz "*"-g5-fz$((2 * j))/out/scn "*"-g5-fz$((2 * j + 1))/out/scn") ;;
				*) echo "canned job: run string of $2" > "$LOG/$2.lines"; echo 1 > "$LOG/$2.rc"; return 0 ;;
			esac
			{
				echo "inputs /canned/inputs"
				for i in $((250 * j + 1)) $((250 * j + 126)); do
					printf 'run fm%04d rc=0 kc_run: fm%04d run done: end=eof_restart virtual_end=5 lines=40 m=30 m2=0 s=40 t=212 k=3 e=88\nexpect fm%04d eof_restart\nsan fm%04d 0\n' "$i" "$i" "$i" "$i"
				done
			} > "$LOG/$2.lines" ;;
		*) echo "canned job: no output for $2" > "$LOG/$2.lines"; echo 1 > "$LOG/$2.rc"; return 0 ;;
	esac
	echo 0 > "$LOG/$2.rc"
}
gx_nj() {
	local name=$1 cmd i w e k=0
	shift
	if [ "${DRY:-0}" = 1 ]; then echo "+ canned noble job $name: $*"; return 0; fi
	for w in "$@"; do cmd=$w; done
	case $name in *-g5-fz[0-7]) k=${name##*-fz} ;; *-g5-fzcmp[0-3]) k=${name##*-fzcmp} ;; esac   # the shard or job index of a fuzz job
	case $name:$cmd in
		*-g5-inputs:"sh host/tools/kc_gate/g5_inputs.sh moves")
			{
				echo ids-begin
				for i in $(seq "$KC_CORPUS_N"); do echo "x$i"; done
				printf 'ids-end\nmanifest-begin\nmanifest: ok (882 keys checked, 0 unchecked)\nmanifest rc=0\nmanifest-end\nrefs-begin\nrefs-end\n'
				printf 'fuzz-begin\ncheck rc=0 kc_fuzz_moves: ok (1000 seeds)\ndropped n=%s sha=%s\nfuzz-end\n' "$KC_FUZZ_DROPPED_MOVES_N" "$KC_FUZZ_DROPPED_MOVES_SHA"
			} > "$LOG/$name.lines" ;;
		*-g5-pi:"sh host/tools/kc_gate/g5_pi.sh moves "*)
			set -- ${cmd#sh host/tools/kc_gate/g5_pi.sh moves }
			{ echo "pi fuzz rc=0"; for w in "$@"; do echo "pi $w rc=0"; done; } > "$LOG/$name.lines" ;;
		*-g5-ckptcmp:"sh host/tools/kc_gate/g5_cmp.sh --no-k --got-root "*"-g5-ckout --channels m,t --gate G5 m21")
			printf 'refcls m21 C\nnorm m21 rc=0\ncmp-begin m21\nkc_cmp t tape 88/88 [ok]\nkc_cmp m C 21/21 [ok]\nkc_cmp: PASS channels=m,t classes=C\ncmp rc=0\ncmp-end m21\nmeta m21 end=eof_restart virtual_end=5\nrefmeta m21 end=eof_restart virtual_end=5.0\n' > "$LOG/$name.lines" ;;
		*-g5-compare:"sh host/tools/kc_gate/g5_cmp.sh --canary m01 gcode_move idle_timeout toolhead,gcode_move,extruder --channels m,t,s --gate G5; sh host/tools/kc_gate/g5_cmp.sh --got-root "*"-g5-out --channels m,t,s --gate G5"$(for i in $GX_IDS; do printf ' %s:toolhead,gcode_move,extruder' "$i"; done))
			if [ "$*" != "--cpus 4 --time 20 --sync host/tools/kc_gate -- $cmd" ]; then
				echo "canned noble job: options of $name" > "$LOG/$name.lines"; echo 1 > "$LOG/$name.rc"; return 0
			fi
			{
				printf 'canary self rc=0 tag=-\ncanary tmut rc=1 tag=yes gline=yes\ncanary sframe rc=1 tag=yes\ncanary slisted rc=1 tag=yes\ncanary sunlisted rc=0 tag=-\n'
				for i in $GX_IDS; do
					case $i in m24) e=error_exit; w=1 ;; *) e=eof_restart; w=0 ;; esac
					printf 'refcls %s C,S\nnorm %s rc=0\ncmp-begin %s\nkc_cmp m C 21/21 [ok]\nkc_cmp m S 4/4 [ok]\nkc_cmp t tape 212/212 [ok]\nkc_cmp s status 4/4 [ok]\n' "$i" "$i" "$i"
					printf 'kc_cmp: PASS channels=m,t,s classes=C,S s-objects=toolhead,gcode_move,extruder\ncmp rc=0\ncmp-end %s\n' "$i"
					printf 'meta %s end=%s virtual_end=5\nrefmeta %s end=%s virtual_end=5.0\nkcmp %s rc=%s\n' "$i" "$e" "$i" "$e" "$i" "$w"
				done
			} > "$LOG/$name.lines" ;;
		*-g5-fz[0-7]:"sh host/tools/kc_gate/g5_fuzz.sh ref moves $((125 * k + 1)) $((125 * k + 125))")
			[ "$*" = "--cpus 2 --time 20 --sync host/tools/kc_gate -- $cmd" ] || { echo "canned noble job: options of $name" > "$LOG/$name.lines"; echo 1 > "$LOG/$name.rc"; return 0; }
			printf 'RESULT fm%04d rc=0 end=eof_restart ms=660 pi=-\nTOTAL ms=660 programs=1\n' $((125 * k + 1)) > "$LOG/$name.lines" ;;
		*-g5-fzdet:"sh host/tools/kc_gate/g5_fuzz.sh det moves")
			[ "$*" = "--cpus 2 --time 20 --sync host/tools/kc_gate -- $cmd" ] || { echo "canned noble job: options of $name" > "$LOG/$name.lines"; echo 1 > "$LOG/$name.rc"; return 0; }
			{
				printf 'detres a RESULT fm%04d rc=0 end=eof_restart ms=660 pi=-\n' $(seq 1 20)
				printf 'detres b RESULT fm%04d rc=0 end=eof_restart ms=660 pi=-\n' $(seq 1 20)
				printf 'det fm%04d rc=0 tag=- pass=yes\n' $(seq 1 20)
			} > "$LOG/$name.lines" ;;
		*-g5-fzcmp[0-3]:"sh host/tools/kc_gate/g5_cmp.sh --no-k --all --ref-root "*"-g5-fz$((2 * k))/out/ref --ref-root "*"-g5-fz$((2 * k + 1))/out/ref --got-root "*"-g5-fzout --channels m,t,s --gate G5 --sobj toolhead,gcode_move,extruder")
			[ "$*" = "--cpus 2 --time 20 --sync host/tools/kc_gate -- $cmd" ] || { echo "canned noble job: options of $name" > "$LOG/$name.lines"; echo 1 > "$LOG/$name.rc"; return 0; }
			for i in $((250 * k + 1)) $((250 * k + 126)); do
				printf 'refcls fm%04d C,S\nnorm fm%04d rc=0\ncmp-begin fm%04d\nkc_cmp m C 21/21 [ok]\nkc_cmp m S 40/40 [ok]\nkc_cmp t tape 212/212 [ok]\nkc_cmp s status 40/40 [ok]\n' "$i" "$i" "$i"
				printf 'kc_cmp: PASS channels=m,t,s classes=C,S s-objects=toolhead,gcode_move,extruder\ncmp rc=0\ncmp-end fm%04d\nmeta fm%04d end=eof_restart virtual_end=5\nrefmeta fm%04d end=eof_restart virtual_end=5.0\n' "$i" "$i" "$i"
			done > "$LOG/$name.lines" ;;
		*) echo "canned noble job: no output for $name" > "$LOG/$name.lines"; echo 1 > "$LOG/$name.rc"; return 0 ;;
	esac
	echo 0 > "$LOG/$name.rc"
}
FIX
} > "$T/g5u/g5.sh"
g5678_stubs G5 "g5 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta" \
	"" "$T/g5u" "g5 inputs: 74 scenarios [ok]
g5 inputs: refs.sha256 holds 74 scenario keys [ok]
g5 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]
g5 inputs: 74 references hold s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl [ok]
g5 inputs: fuzz moves: 1000 seeds, generator deterministic [ok]
g5 inputs: fuzz moves: 0 dropped seeds match the pin [ok]
g5 build musl: kc_p4_tests [ok]
g5 build glibc: kc_run [ok]
g5 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]
g5 pi: 41 private homes built [ok]
g5 ckpt: m21 ran, end=eof_restart, t=88 rows [ok]
g5 ckpt: m21 tape and M classes equal [ok]
g5 run: inputs /canned/inputs [ok]
$(for i in $(seq 1 40); do e=eof_restart; [ "$i" != 24 ] || e=error_exit; printf 'g5 run m%02d: end=%s lines=4 s=4 t=212 [ok]\n' "$i" "$e"; done)
g5 compare canary: self-compare pass, T mutation rejected, S framing and listed-object mutations rejected, unlisted-object mutation accepted [ok]
kc_cmp: PASS channels=m,t,s classes=C,S s-objects=toolhead,gcode_move,extruder
$(for i in $(seq 1 40); do printf 'g5 compare m%02d [ok]\n' "$i"; done)
g5 compare: 40 of 40 scenarios equal [ok]
g5 compare k: 39 of 40 scenarios equal on K (first difference: m24) [info]
g5 fuzz reference: 8 programs, 0 failed [ok]
g5 fuzz determinism: 20 programs rerun, equal on m t s [ok]
g5 fuzz run: 8 programs [ok]
g5 fuzz compare: 8 of 8 programs equal [ok]
g5 san unit: 2 passed, 0 failed, 0 skipped [ok]
g5 san run m01 [ok]
g5 san run m17 [ok]
g5 san run m33 [ok]" 3:unit
# G6 (G.12 filled every stage, so no stub stage is left in G6): the same pattern over h01-h10 with the g6 jobs. The canned unit job lists p4t0_a,
# p4t0_b and p4hom_c and runs the group p4t0 of s4-gate; the canned inputs job answers only family "-" and has no fuzz section (8.3);
# the canned pi job (--cpus 4 --time 20) answers only the command that names family "-" and the ten ids; HO-B is reported present, so run,
# compare and sanitizers run: the g5_run.sh job over the ten ids (h06 and h10 end error_exit as their scenarios expect), the compare job with the
# canary of h01 (listed query_endstops, unlisted idle_timeout, the G6 list) and every id with its list pinned literally (h07-h10 add probe, D31),
# each block holding its trsync class T1 and the line "kc_cmp m T1 30/30 [ok]" (the T-class rule), h10's K compare differing; the ASan/UBSan
# unit job and the sanitized run of h01 and h07.
mkdir -p "$T/g6u"
{
	cat host/tools/kc_gate/g6.sh
	cat <<'FIX'
# test_gate.sh fixture (plan 3 contract Changes 149): the filled stages judge canned job output on the branch s4-gate; no job runs
gx_branch_name() { echo s4-gate; }
kc_hand_off_present() { [ "$1" = HO-B ]; }
gx_jt() {
	local i e
	if [ "${DRY:-0}" = 1 ]; then echo "+ canned job $2 on $1 (targets $3)"; return 0; fi
	case $2:$1:$3:$4 in
		*-g6-unit:jogewindows:kc_p4_tests:*) printf 'list-begin\np4t0_a\np4t0_b\np4hom_c\nlist-end\ngroup p4t0 rc=0 2 passed, 0 failed, 0 skipped\n' > "$LOG/$2.lines" ;;
		*-g6-build:jogewindows:kc_p4_tests:* | *-g6-runbuild:jogelab-vm:kc_run:*) echo "+ canned build $3" > "$LOG/$2.lines" ;;
		*-g6-run:jogelab-vm:kc_run:"sh \$HOSTSRC/tools/kc_gate/g5_run.sh ./kc_run "*"-g6-out "*" - - each "*"-g6-pi/out/pi h01 h02 h03 h04 h05 h06 h07 h08 h09 h10")
			{
				echo "inputs /canned/inputs"
				for i in $GX_IDS; do
					case $i in h06 | h10) e=error_exit ;; *) e=eof_restart ;; esac
					printf 'run %s rc=0 kc_run: %s run done: end=%s virtual_end=5 lines=6 m=40 m2=0 s=6 t=230 k=3 e=88\nexpect %s %s\nsan %s 0\n' "$i" "$i" "$e" "$i" "$e" "$i"
				done
			} > "$LOG/$2.lines" ;;
		*-g6-san:jogewindows:kc_p4_tests:"cmake -S \$HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_p4_tests && cd ../san && echo \"asan-init kc_p4_tests \$(nm kc_p4_tests | grep -c __asan_init)\" && ./kc_p4_tests")
			printf 'asan-init kc_p4_tests 3\nok   p4t0_a\nok   p4t0_b\nok   p4hom_c\n3 passed, 0 failed, 0 skipped\n' > "$LOG/$2.lines" ;;
		*-g6-sanrun:jogelab-vm:kc_run:"cmake -S \$HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_run && echo \"asan-init kc_run \$(nm ../san/kc_run | grep -c __asan_init)\" && sh \$HOSTSRC/tools/kc_gate/g5_run.sh ../san/kc_run "*"-g6-sanout "*" "*"-g6-out - each "*"-g6-pi/out/pi h01 h07")
			{
				printf 'asan-init kc_run 9\ninputs /canned/inputs\n'
				for i in h01 h07; do
					printf 'run %s rc=0 kc_run: %s run done: end=eof_restart virtual_end=5 lines=6 m=40 m2=0 s=6 t=230 k=3 e=88\nexpect %s eof_restart\nsan %s 0\nsame %s 0\n' "$i" "$i" "$i" "$i" "$i"
				done
			} > "$LOG/$2.lines" ;;
		*) echo "canned job: no output for $2" > "$LOG/$2.lines"; echo 1 > "$LOG/$2.rc"; return 0 ;;
	esac
	echo 0 > "$LOG/$2.rc"
}
gx_nj() {
	local name=$1 cmd i w e s k
	shift
	if [ "${DRY:-0}" = 1 ]; then echo "+ canned noble job $name: $*"; return 0; fi
	for w in "$@"; do cmd=$w; done
	case $name:$cmd in
		*-g6-inputs:"sh host/tools/kc_gate/g5_inputs.sh -")
			{
				echo ids-begin
				for i in $(seq "$KC_CORPUS_N"); do echo "x$i"; done
				printf 'ids-end\nmanifest-begin\nmanifest: ok (882 keys checked, 0 unchecked)\nmanifest rc=0\nmanifest-end\nrefs-begin\nrefs-end\n'
			} > "$LOG/$name.lines" ;;
		*-g6-pi:"sh host/tools/kc_gate/g5_pi.sh - h01 h02 h03 h04 h05 h06 h07 h08 h09 h10")
			[ "$*" = "--cpus 4 --time 20 --sync host/tools/kc_gate -- $cmd" ] || { echo "canned noble job: options of $name" > "$LOG/$name.lines"; echo 1 > "$LOG/$name.rc"; return 0; }
			for w in h01 h02 h03 h04 h05 h06 h07 h08 h09 h10; do echo "pi $w rc=0"; done > "$LOG/$name.lines" ;;
		*-g6-compare:"sh host/tools/kc_gate/g5_cmp.sh --canary h01 query_endstops idle_timeout toolhead,gcode_move,extruder,query_endstops --channels m,t,s --gate G6; sh host/tools/kc_gate/g5_cmp.sh --got-root "*"-g6-out --channels m,t,s --gate G6 h01:toolhead,gcode_move,extruder,query_endstops h02:toolhead,gcode_move,extruder,query_endstops h03:toolhead,gcode_move,extruder,query_endstops h04:toolhead,gcode_move,extruder,query_endstops h05:toolhead,gcode_move,extruder,query_endstops h06:toolhead,gcode_move,extruder,query_endstops h07:toolhead,gcode_move,extruder,query_endstops,probe h08:toolhead,gcode_move,extruder,query_endstops,probe h09:toolhead,gcode_move,extruder,query_endstops,probe h10:toolhead,gcode_move,extruder,query_endstops,probe")
			[ "$*" = "--cpus 4 --time 20 --sync host/tools/kc_gate -- $cmd" ] || { echo "canned noble job: options of $name" > "$LOG/$name.lines"; echo 1 > "$LOG/$name.rc"; return 0; }
			{
				printf 'canary self rc=0 tag=-\ncanary tmut rc=1 tag=yes gline=yes\ncanary sframe rc=1 tag=yes\ncanary slisted rc=1 tag=yes\ncanary sunlisted rc=0 tag=-\n'
				for i in $GX_IDS; do
					case $i in h06) e=error_exit; k=0 ;; h10) e=error_exit; k=1 ;; *) e=eof_restart; k=0 ;; esac
					case $i in h0[7-9] | h10) s=toolhead,gcode_move,extruder,query_endstops,probe ;; *) s=toolhead,gcode_move,extruder,query_endstops ;; esac
					printf 'refcls %s C,S,T1\nnorm %s rc=0\ncmp-begin %s\nkc_cmp m C 21/21 [ok]\nkc_cmp m S 6/6 [ok]\nkc_cmp m T1 30/30 [ok]\nkc_cmp t tape 230/230 [ok]\nkc_cmp s status 6/6 [ok]\n' "$i" "$i" "$i"
					printf 'kc_cmp: PASS channels=m,t,s classes=C,S,T1 s-objects=%s\ncmp rc=0\ncmp-end %s\n' "$s" "$i"
					printf 'meta %s end=%s virtual_end=5\nrefmeta %s end=%s virtual_end=5.0\nkcmp %s rc=%s\n' "$i" "$e" "$i" "$e" "$i" "$k"
				done
			} > "$LOG/$name.lines" ;;
		*) echo "canned noble job: no output for $name" > "$LOG/$name.lines"; echo 1 > "$LOG/$name.rc"; return 0 ;;
	esac
	echo 0 > "$LOG/$name.rc"
}
FIX
} > "$T/g6u/g6.sh"
g5678_stubs G6 "g6 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom" \
	"" "$T/g6u" "g6 inputs: 74 scenarios [ok]
g6 inputs: refs.sha256 holds 74 scenario keys [ok]
g6 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]
g6 inputs: 74 references hold s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl [ok]
g6 build musl: kc_p4_tests [ok]
g6 build glibc: kc_run [ok]
g6 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]
g6 pi: 10 private homes built [ok]
g6 run: inputs /canned/inputs [ok]
$(for i in $(seq 1 10); do e=eof_restart; case $i in 6 | 10) e=error_exit ;; esac; printf 'g6 run h%02d: end=%s lines=6 s=6 t=230 [ok]\n' "$i" "$e"; done)
g6 compare canary: self-compare pass, T mutation rejected, S framing and listed-object mutations rejected, unlisted-object mutation accepted [ok]
kc_cmp m T1 30/30 [ok]
kc_cmp: PASS channels=m,t,s classes=C,S,T1 s-objects=toolhead,gcode_move,extruder,query_endstops
kc_cmp: PASS channels=m,t,s classes=C,S,T1 s-objects=toolhead,gcode_move,extruder,query_endstops,probe
$(for i in $(seq 1 10); do printf 'g6 compare h%02d [ok]\n' "$i"; done)
g6 compare: 10 of 10 scenarios equal [ok]
g6 compare k: 9 of 10 scenarios equal on K (first difference: h10) [info]
g6 san unit: 3 passed, 0 failed, 0 skipped [ok]
g6 san run h01 [ok]
g6 san run h07 [ok]" 3:unit
# G7 (G.14 filled every stage, so no stub stage is left in G5, G6 or G7): the same pattern over p01-p12 with the g7 jobs. The canned unit job lists
# p4t0_a, p4t0_b and p4msh_c and runs the group p4t0 of s4-gate; the canned inputs job answers only family "surf" (the fuzz lines at the surf pins
# of lib.sh); the canned pi job (--cpus 4 --time 20) answers only the command that names family "-" and the twelve ids (GX_HOMES 0: the surf homes
# are the reference shards'); HO-C is reported present, so run, compare, fuzz and sanitizers run: the g5_run.sh job over the twelve ids, the
# compare job with the canary of p03 (listed bed_mesh, unlisted idle_timeout, the G7 list) and every id with its list pinned literally (p01 adds
# probe, p09 cfg, p12 exclude_object; D28, D31), p04's K compare differing; the fuzz stage with GX_PROGRAMS 8 as G5's, in the surf form: the
# reference shards print pi=ok (each program's home kept as <shard>/pi/<id>), the determinism job runs the surf ids, the four kc_run jobs use the
# home mode "shard -" over the scn directories of their two shards (5.6), and the four compare jobs carry the G7 list; then the ASan/UBSan unit
# job and the sanitized run of p03 and p09.
mkdir -p "$T/g7u"
{
	cat host/tools/kc_gate/g7.sh
	cat <<'FIX'
# test_gate.sh fixture (plan 3 contract Changes 149): the filled stages judge canned job output on the branch s4-gate; no job runs
gx_branch_name() { echo s4-gate; }
kc_hand_off_present() { [ "$1" = HO-C ]; }
# stage fuzz runs with GX_PROGRAMS 8 (one canned program per reference shard, as in the G5 fixture): the real wrapper stage_G7_fuzz is kept as
# g7_fix_fuzz and called with GX_PROGRAMS local to it, so the other stages keep the 1000 of g5_lib.sh
eval "g7_fix_fuzz() $(declare -f stage_G7_fuzz | sed 1d)"
stage_G7_fuzz() { local GX_PROGRAMS=8; g7_fix_fuzz; }
gx_jt() {
	local i j
	if [ "${DRY:-0}" = 1 ]; then echo "+ canned job $2 on $1 (targets $3)"; return 0; fi
	case $2:$1:$3:$4 in
		*-g7-unit:jogewindows:kc_p4_tests:*) printf 'list-begin\np4t0_a\np4t0_b\np4msh_c\nlist-end\ngroup p4t0 rc=0 2 passed, 0 failed, 0 skipped\n' > "$LOG/$2.lines" ;;
		*-g7-build:jogewindows:kc_p4_tests:* | *-g7-runbuild:jogelab-vm:kc_run:*) echo "+ canned build $3" > "$LOG/$2.lines" ;;
		*-g7-run:jogelab-vm:kc_run:"sh \$HOSTSRC/tools/kc_gate/g5_run.sh ./kc_run "*"-g7-out "*" - - each "*"-g7-pi/out/pi p01 p02 p03 p04 p05 p06 p07 p08 p09 p10 p11 p12")
			{
				echo "inputs /canned/inputs"
				for i in $GX_IDS; do
					printf 'run %s rc=0 kc_run: %s run done: end=eof_restart virtual_end=9 lines=8 m=60 m2=0 s=8 t=900 k=5 e=88\nexpect %s eof_restart\nsan %s 0\n' "$i" "$i" "$i" "$i"
				done
			} > "$LOG/$2.lines" ;;
		*-g7-san:jogewindows:kc_p4_tests:"cmake -S \$HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_p4_tests && cd ../san && echo \"asan-init kc_p4_tests \$(nm kc_p4_tests | grep -c __asan_init)\" && ./kc_p4_tests")
			printf 'asan-init kc_p4_tests 3\nok   p4t0_a\nok   p4t0_b\nok   p4msh_c\n3 passed, 0 failed, 0 skipped\n' > "$LOG/$2.lines" ;;
		*-g7-sanrun:jogelab-vm:kc_run:"cmake -S \$HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_run && echo \"asan-init kc_run \$(nm ../san/kc_run | grep -c __asan_init)\" && sh \$HOSTSRC/tools/kc_gate/g5_run.sh ../san/kc_run "*"-g7-sanout "*" "*"-g7-out - each "*"-g7-pi/out/pi p03 p09")
			{
				printf 'asan-init kc_run 9\ninputs /canned/inputs\n'
				for i in p03 p09; do
					printf 'run %s rc=0 kc_run: %s run done: end=eof_restart virtual_end=9 lines=8 m=60 m2=0 s=8 t=900 k=5 e=88\nexpect %s eof_restart\nsan %s 0\nsame %s 0\n' "$i" "$i" "$i" "$i" "$i"
				done
			} > "$LOG/$2.lines" ;;
		*-g7-fzrun[0-3]:jogelab-vm:kc_run:*)
			j=${2##*-fzrun}
			case $4 in
				"sh \$HOSTSRC/tools/kc_gate/g5_run.sh ./kc_run "*"-g7-fzout "*" - m,t,s shard - "*"-g7-fz$((2 * j))/out/scn "*"-g7-fz$((2 * j + 1))/out/scn") ;;
				*) echo "canned job: run string of $2" > "$LOG/$2.lines"; echo 1 > "$LOG/$2.rc"; return 0 ;;
			esac
			{
				echo "inputs /canned/inputs"
				for i in $((250 * j + 1)) $((250 * j + 126)); do
					printf 'run fs%04d rc=0 kc_run: fs%04d run done: end=eof_restart virtual_end=5 lines=40 m=30 m2=0 s=40 t=212 k=3 e=88\nexpect fs%04d eof_restart\nsan fs%04d 0\n' "$i" "$i" "$i" "$i"
				done
			} > "$LOG/$2.lines" ;;
		*) echo "canned job: no output for $2" > "$LOG/$2.lines"; echo 1 > "$LOG/$2.rc"; return 0 ;;
	esac
	echo 0 > "$LOG/$2.rc"
}
gx_nj() {
	local name=$1 cmd i w s k=0
	shift
	if [ "${DRY:-0}" = 1 ]; then echo "+ canned noble job $name: $*"; return 0; fi
	for w in "$@"; do cmd=$w; done
	case $name in *-g7-fz[0-7]) k=${name##*-fz} ;; *-g7-fzcmp[0-3]) k=${name##*-fzcmp} ;; esac   # the shard or job index of a fuzz job
	case $name:$cmd in
		*-g7-inputs:"sh host/tools/kc_gate/g5_inputs.sh surf")
			{
				echo ids-begin
				for i in $(seq "$KC_CORPUS_N"); do echo "x$i"; done
				printf 'ids-end\nmanifest-begin\nmanifest: ok (882 keys checked, 0 unchecked)\nmanifest rc=0\nmanifest-end\nrefs-begin\nrefs-end\n'
				printf 'fuzz-begin\ncheck rc=0 kc_fuzz_surf: ok (1000 seeds)\ndropped n=%s sha=%s\nfuzz-end\n' "$KC_FUZZ_DROPPED_SURF_N" "$KC_FUZZ_DROPPED_SURF_SHA"
			} > "$LOG/$name.lines" ;;
		*-g7-pi:"sh host/tools/kc_gate/g5_pi.sh - p01 p02 p03 p04 p05 p06 p07 p08 p09 p10 p11 p12")
			[ "$*" = "--cpus 4 --time 20 --sync host/tools/kc_gate -- $cmd" ] || { echo "canned noble job: options of $name" > "$LOG/$name.lines"; echo 1 > "$LOG/$name.rc"; return 0; }
			for w in $GX_IDS; do echo "pi $w rc=0"; done > "$LOG/$name.lines" ;;
		*-g7-compare:"sh host/tools/kc_gate/g5_cmp.sh --canary p03 bed_mesh idle_timeout toolhead,gcode_move,extruder,bed_mesh --channels m,t,s --gate G7; sh host/tools/kc_gate/g5_cmp.sh --got-root "*"-g7-out --channels m,t,s --gate G7 p01:toolhead,gcode_move,extruder,bed_mesh,probe p02:toolhead,gcode_move,extruder,bed_mesh p03:toolhead,gcode_move,extruder,bed_mesh p04:toolhead,gcode_move,extruder,bed_mesh p05:toolhead,gcode_move,extruder,bed_mesh p06:toolhead,gcode_move,extruder,bed_mesh p07:toolhead,gcode_move,extruder,bed_mesh p08:toolhead,gcode_move,extruder,bed_mesh p09:toolhead,gcode_move,extruder,bed_mesh,cfg p10:toolhead,gcode_move,extruder,bed_mesh p11:toolhead,gcode_move,extruder,bed_mesh p12:toolhead,gcode_move,extruder,bed_mesh,exclude_object")
			[ "$*" = "--cpus 4 --time 20 --sync host/tools/kc_gate -- $cmd" ] || { echo "canned noble job: options of $name" > "$LOG/$name.lines"; echo 1 > "$LOG/$name.rc"; return 0; }
			{
				printf 'canary self rc=0 tag=-\ncanary tmut rc=1 tag=yes gline=yes\ncanary sframe rc=1 tag=yes\ncanary slisted rc=1 tag=yes\ncanary sunlisted rc=0 tag=-\n'
				for i in $GX_IDS; do
					case $i in p04) k=1 ;; *) k=0 ;; esac
					case $i in p01) s=,probe ;; p09) s=,cfg ;; p12) s=,exclude_object ;; *) s= ;; esac
					printf 'refcls %s C,S\nnorm %s rc=0\ncmp-begin %s\nkc_cmp m C 21/21 [ok]\nkc_cmp m S 8/8 [ok]\nkc_cmp t tape 900/900 [ok]\nkc_cmp s status 8/8 [ok]\n' "$i" "$i" "$i"
					printf 'kc_cmp: PASS channels=m,t,s classes=C,S s-objects=toolhead,gcode_move,extruder,bed_mesh%s\ncmp rc=0\ncmp-end %s\n' "$s" "$i"
					printf 'meta %s end=eof_restart virtual_end=9\nrefmeta %s end=eof_restart virtual_end=9.0\nkcmp %s rc=%s\n' "$i" "$i" "$i" "$k"
				done
			} > "$LOG/$name.lines" ;;
		*-g7-fz[0-7]:"sh host/tools/kc_gate/g5_fuzz.sh ref surf $((125 * k + 1)) $((125 * k + 125))")
			[ "$*" = "--cpus 2 --time 20 --sync host/tools/kc_gate -- $cmd" ] || { echo "canned noble job: options of $name" > "$LOG/$name.lines"; echo 1 > "$LOG/$name.rc"; return 0; }
			printf 'RESULT fs%04d rc=0 end=eof_restart ms=700 pi=ok\nTOTAL ms=700 programs=1\n' $((125 * k + 1)) > "$LOG/$name.lines" ;;
		*-g7-fzdet:"sh host/tools/kc_gate/g5_fuzz.sh det surf")
			[ "$*" = "--cpus 2 --time 20 --sync host/tools/kc_gate -- $cmd" ] || { echo "canned noble job: options of $name" > "$LOG/$name.lines"; echo 1 > "$LOG/$name.rc"; return 0; }
			{
				printf 'detres a RESULT fs%04d rc=0 end=eof_restart ms=700 pi=ok\n' $(seq 1 20)
				printf 'detres b RESULT fs%04d rc=0 end=eof_restart ms=700 pi=ok\n' $(seq 1 20)
				printf 'det fs%04d rc=0 tag=- pass=yes\n' $(seq 1 20)
			} > "$LOG/$name.lines" ;;
		*-g7-fzcmp[0-3]:"sh host/tools/kc_gate/g5_cmp.sh --no-k --all --ref-root "*"-g7-fz$((2 * k))/out/ref --ref-root "*"-g7-fz$((2 * k + 1))/out/ref --got-root "*"-g7-fzout --channels m,t,s --gate G7 --sobj toolhead,gcode_move,extruder,bed_mesh")
			[ "$*" = "--cpus 2 --time 20 --sync host/tools/kc_gate -- $cmd" ] || { echo "canned noble job: options of $name" > "$LOG/$name.lines"; echo 1 > "$LOG/$name.rc"; return 0; }
			for i in $((250 * k + 1)) $((250 * k + 126)); do
				printf 'refcls fs%04d C,S\nnorm fs%04d rc=0\ncmp-begin fs%04d\nkc_cmp m C 21/21 [ok]\nkc_cmp m S 40/40 [ok]\nkc_cmp t tape 212/212 [ok]\nkc_cmp s status 40/40 [ok]\n' "$i" "$i" "$i"
				printf 'kc_cmp: PASS channels=m,t,s classes=C,S s-objects=toolhead,gcode_move,extruder,bed_mesh\ncmp rc=0\ncmp-end fs%04d\nmeta fs%04d end=eof_restart virtual_end=5\nrefmeta fs%04d end=eof_restart virtual_end=5.0\n' "$i" "$i" "$i"
			done > "$LOG/$name.lines" ;;
		*) echo "canned noble job: no output for $name" > "$LOG/$name.lines"; echo 1 > "$LOG/$name.rc"; return 0 ;;
	esac
	echo 0 > "$LOG/$name.rc"
}
FIX
} > "$T/g7u/g7.sh"
g5678_stubs G7 "g7 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom p4msh" \
	"" "$T/g7u" "g7 inputs: 74 scenarios [ok]
g7 inputs: refs.sha256 holds 74 scenario keys [ok]
g7 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]
g7 inputs: 74 references hold s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl [ok]
g7 inputs: fuzz surf: 1000 seeds, generator deterministic [ok]
g7 inputs: fuzz surf: 0 dropped seeds match the pin [ok]
g7 build musl: kc_p4_tests [ok]
g7 build glibc: kc_run [ok]
g7 unit p4t0: 2 passed, 0 failed, 0 skipped [ok]
g7 pi: 12 private homes built [ok]
g7 run: inputs /canned/inputs [ok]
$(for i in $(seq 1 12); do printf 'g7 run p%02d: end=eof_restart lines=8 s=8 t=900 [ok]\n' "$i"; done)
g7 compare canary: self-compare pass, T mutation rejected, S framing and listed-object mutations rejected, unlisted-object mutation accepted [ok]
kc_cmp: PASS channels=m,t,s classes=C,S s-objects=toolhead,gcode_move,extruder,bed_mesh
kc_cmp: PASS channels=m,t,s classes=C,S s-objects=toolhead,gcode_move,extruder,bed_mesh,probe
kc_cmp: PASS channels=m,t,s classes=C,S s-objects=toolhead,gcode_move,extruder,bed_mesh,cfg
kc_cmp: PASS channels=m,t,s classes=C,S s-objects=toolhead,gcode_move,extruder,bed_mesh,exclude_object
$(for i in $(seq 1 12); do printf 'g7 compare p%02d [ok]\n' "$i"; done)
g7 compare: 12 of 12 scenarios equal [ok]
g7 compare k: 11 of 12 scenarios equal on K (first difference: p04) [info]
g7 fuzz reference: 8 programs, 8 homes, 0 failed [ok]
g7 fuzz determinism: 20 programs rerun, equal on m t s [ok]
g7 fuzz run: 8 programs [ok]
g7 fuzz compare: 8 of 8 programs equal [ok]
g7 san unit: 3 passed, 0 failed, 0 skipped [ok]
g7 san run p03 [ok]
g7 san run p09 [ok]" 3:unit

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
mkcorpus "$T/cc74" 74
cc "$T/cc74"
[ "$OUT" = "inputs refs.sha256 holds 74 scenario keys [ok]" ] && [ "$RC" -eq 0 ] || die "kc_corpus_check with 74 keys: exit $RC, '$OUT'"
pass
mkcorpus "$T/cc75" 75
cc "$T/cc75"
[ "$OUT" = "inputs refs.sha256 [FAIL: 75 scenario keys in refs.sha256, expected 74]" ] && [ "$RC" -ne 0 ] || die "kc_corpus_check with 75 keys: exit $RC, '$OUT'"
pass
# a key of another extension does not count (a .gcode key next to 74 scenario keys), and the call is silent about nothing else
mkcorpus "$T/cc74g" 74 "$(printf '%064d' 0 | tr 0 b)  scenarios/c/s1.gcode"
cc "$T/cc74g"
[ "$OUT" = "inputs refs.sha256 holds 74 scenario keys [ok]" ] || die "kc_corpus_check: a .gcode key was counted ('$OUT')"
pass

# 47: G1 stage 5 reads KC_CORPUS_N: with 75 and a kc_run that reports 74 jobs the stage says "not 75 ok" (the old script printed 28 whatever the table said)
g1_n() {
	local R=$T/g1n
	mkdir -p "$R"
	LOG=$R/log GP=zz- DRY=0 KC_CORPUS_N=75
	mkdir -p "$LOG"
	. host/tools/kc_gate/g1.sh
	kc_run() { echo "kc_ref_all: 74 ok, 0 failed, 1 s"; }
	stage_G1_recorded
}
OUT=$(g1_n 2>&1)
printf '%s\n' "$OUT" | grep -qF 'not 75 ok]' || { printf '%s\n' "$OUT" >&2; die "g1 recorded with KC_CORPUS_N=75 and 74 ok: no 'not 75 ok]' text"; }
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
# setup_inputs.sh call (bash) and the noble job (g0_nj) are replaced by canned output, the filters of the stage run for real; kc_corpus_check reads
# a fixture refs.sha256 with <id count> scenario keys (mkcorpus), not the committed one, whose keys follow the corpus only after the re-key (T0.13)
g0_inputs_chk() {  # <manifest line> <id count>: the lines of stage_G0_inputs for a canned job output
	local R=$T/g0in
	LOG=$R/log GP=zz- DRY=0
	mkdir -p "$LOG"
	. host/tools/kc_gate/lib.sh
	. host/tools/kc_gate/g0.sh
	bash() { echo "setup_inputs: ok (1 inputs)"; }
	g0_nj() { { echo manifest-begin; echo "$MLINE"; echo "manifest rc=0"; echo manifest-end; echo ids-begin; seq 1 "$NIDS"; echo ids-end; } > "$LOG/${GP}g0-inputs.out"; }
	rm -rf "$R/root"
	mkcorpus "$R/root" "$NIDS"
	cd "$R/root" || return 1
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

# 52 (GM6): GATE all with a fixture script per gate: the PASS line of all carries the same test-knob suffix as the PASS lines of the gates (a dry run has none)
mkdir "$T/fall"
for g in $(bash -c '. host/tools/kc_gate/lib.sh; echo $KC_GATES'); do   # every gate of the table (plan 3 T0.12: nine)
	f=$(bash -c ". host/tools/kc_gate/lib.sh; kc_gate_script $g")
	for s in $(bash -c ". host/tools/kc_gate/lib.sh; v=KC_STAGES_$g; echo \${!v}"); do
		case $s in paths|old) ;; *) echo "stage_${g}_$s() { echo \"x [ok]\"; }" ;; esac
	done > "$T/fall/$f"
done
run "$T/fall" all
expect "all PASS with test knobs" "GATE all: PASS" 0
printf '%s\n' "$OUT" | grep -qxF "GATE G4: PASS$KSUF" || { printf '%s\n' "$OUT" >&2; die "all printed no suffixed PASS line for G4"; }

# 54 (GM8): GATE_PREFIX must match ^[A-Za-z0-9][A-Za-z0-9._-]*$; a value with a blank, a slash, a leading dash, or an empty one exits 2 (so does a rejected value with a good --only)
for gp in "a b" "../x" "-x" ""; do
	OUT=$(GATE_PREFIX=$gp KC_GATE_TEST=1 KC_GATE_SCRIPTS=$T/empty $GATE G0 --dry-run 2>&1); RC=$?
	[ "$RC" -eq 2 ] || { printf '%s\n' "$OUT" >&2; die "GATE_PREFIX='$gp': exit $RC, want 2"; }
	printf '%s\n' "$OUT" | grep -qF 'kc_gate: bad GATE_PREFIX' || { printf '%s\n' "$OUT" >&2; die "GATE_PREFIX='$gp': message missing"; }
done
OUT=$(GATE_PREFIX=a.b_c-1- KC_GATE_TEST=1 KC_GATE_SCRIPTS=$T/empty $GATE G0 --dry-run 2>&1); RC=$?
[ "$RC" -eq 0 ] || { printf '%s\n' "$OUT" >&2; die "GATE_PREFIX=a.b_c-1-: exit $RC, want 0"; }
pass

# 55 (GM10): --only 01 (a leading zero) exits 2, also inside a list; a failing --only stage still ends GATE <id>: FAIL (<stage>) with exit 1
for o in 01 1,02 00; do
	OUT=$($GATE G0 --only $o --dry-run 2>&1); RC=$?
	[ "$RC" -eq 2 ] || { printf '%s\n' "$OUT" >&2; die "--only $o: exit $RC, want 2"; }
done
run "$T/f2" G0 --only 2
expect "failing --only stage" "GATE G0: FAIL (selftest)" 1

# 56-60 (GM7): kc_stage_old of lib.sh against a canned job output (kc_jt prints the file), in a temporary directory that holds host/test/ratos/golden/
old_chk() {  # <canned file> (in $CANNED): the lines kc_stage_old prints; called only inside $( )
	local R=$T/oldchk
	mkdir -p "$R/wd/host/test/ratos/golden" "$R/log"
	cd "$R/wd" || exit 2
	LOG=$R/log GP=zz- DRY=0
	. "$ROOT/host/tools/kc_gate/lib.sh"
	kc_jt() { cat "$CANNED"; }
	kc_stage_old
}
cat > "$T/old.good" <<'EOC'
100% tests passed, 0 tests failed out of 9
ctest skipped: 0
ctest total: 9
ph_tests: 35839 passed, 0 failed
gcode_rt_tests: 8750 passed, 0 failed
cfg_tests: 34169 passed, 0 failed
ratos_diff: cases 936  match 936  mismatch 0
gcode_rt_diff: scenarios 106  match 106  mismatch 0  state-violations 0  leaks 0
nm ph::kc: 0
compile-commands: 12 kc commands [ok]
EOC
OUT=$(CANNED=$T/old.good old_chk 2>&1)
printf '%s\n' "$OUT" | grep -q '\[FAIL' && { printf '%s\n' "$OUT" >&2; die "kc_stage_old: a FAIL for the good canned output"; }
for l in "old ph_tests passed 35839 >= 35839, failed 0 [ok]" "old gcode_rt_tests passed 8750 >= 8750, failed 0 [ok]" "old cfg_tests passed 34169 >= 34169, failed 0 [ok]" \
	"old ratos_diff match 936 >= 936, mismatch 0 [ok]" "old gcode_rt_diff match 106 >= 106, mismatch 0 [ok]"; do
	printf '%s\n' "$OUT" | grep -qxF "$l" || { printf '%s\n' "$OUT" >&2; die "kc_stage_old: no line '$l' for the good canned output"; }
done
pass
sed 's/^ph_tests: 35839 /ph_tests: 20000 /' "$T/old.good" > "$T/old.ph"
OUT=$(CANNED=$T/old.ph old_chk 2>&1)
printf '%s\n' "$OUT" | grep -q '^old ph_tests \[FAIL' || { printf '%s\n' "$OUT" >&2; die "kc_stage_old: ph_tests 20000 is not a FAIL"; }
pass
sed 's/^cfg_tests: 34169 /cfg_tests: 100 /' "$T/old.good" > "$T/old.cfg"
OUT=$(CANNED=$T/old.cfg old_chk 2>&1)
printf '%s\n' "$OUT" | grep -q '^old cfg_tests \[FAIL' || { printf '%s\n' "$OUT" >&2; die "kc_stage_old: cfg_tests 100 is not a FAIL"; }
pass
sed '/^cfg_tests:/d' "$T/old.good" > "$T/old.nocfg"
OUT=$(CANNED=$T/old.nocfg old_chk 2>&1)
printf '%s\n' "$OUT" | grep -q '^old cfg_tests \[FAIL: passed missing' || { printf '%s\n' "$OUT" >&2; die "kc_stage_old: no cfg_tests line is not 'FAIL: passed missing'"; }
pass
# every floor is exact: one below it fails, and the line that fails is the one of that suite
for fl in 's/^ph_tests: 35839 /ph_tests: 35838 /:ph_tests' 's/^gcode_rt_tests: 8750 /gcode_rt_tests: 8749 /:gcode_rt_tests' 's/^cfg_tests: 34169 /cfg_tests: 34168 /:cfg_tests' \
	's/^ratos_diff: cases 936  match 936 /ratos_diff: cases 936  match 935 /:ratos_diff' 's/^gcode_rt_diff: scenarios 106  match 106 /gcode_rt_diff: scenarios 106  match 105 /:gcode_rt_diff'; do
	sed "${fl%:*}" "$T/old.good" > "$T/old.floor"
	OUT=$(CANNED=$T/old.floor old_chk 2>&1)
	printf '%s\n' "$OUT" | grep -q "^old ${fl##*:} \[FAIL" || { printf '%s\n' "$OUT" >&2; die "kc_stage_old: one below the ${fl##*:} floor is not a FAIL"; }
done
pass

# 61 (GM11): g1_missing of g1.sh: an empty first file does not turn the second into the reference set (it prints the number of lines of the second); equal files print 0
g1m() {  # called only inside $( )
	local R=$T/g1m
	LOG=$R/log GP=zz- DRY=0
	mkdir -p "$LOG"
	. host/tools/kc_gate/g1.sh
	: > "$R/empty"; printf 'a\nb\n' > "$R/two"; printf 'a\nb\n' > "$R/two2"
	echo "$(g1_missing "$R/empty" "$R/two") $(g1_missing "$R/two" "$R/two2") $(g1_missing "$R/two" "$R/empty")"
}
OUT=$(g1m 2>&1)
[ "$OUT" = "2 0 0" ] || die "g1_missing: empty first file, equal files, empty second file print '$OUT', want '2 0 0'"
pass

# 62 (GM12): kc_asan_count_ok of lib.sh: true only for a line "asan-init <exe> <n>" with n above 0, for that exe
printf 'noise\nasan-init kc_p2_tests 3\n' > "$T/ai.three"
printf 'asan-init kc_p2_tests 0\n' > "$T/ai.zero"
printf '4 passed, 0 failed, 0 skipped\n' > "$T/ai.none"
printf 'asan-init kc_p1_tests 3\n' > "$T/ai.other"
aic() { bash -c '. host/tools/kc_gate/lib.sh; kc_asan_count_ok "$1" "$2"' _ "$1" "$2"; }
aic "$T/ai.three" kc_p2_tests || die "kc_asan_count_ok: 'asan-init kc_p2_tests 3' is not true"
for f in ai.zero ai.none ai.other; do
	aic "$T/$f" kc_p2_tests && die "kc_asan_count_ok: $f is true for kc_p2_tests"
done
aic "$T/missing-file" kc_p2_tests && die "kc_asan_count_ok: a missing file is true"
pass

# 63 (GM12): stage_G3_sanitizers of g3.sh against canned job lines (g3_bg and g3_wait do nothing): 0 passed fails the unit summary, a zero __asan_init count fails
g3san() {  # <lines of the canned job, one per argument>; called only inside $( )
	local R=$T/g3san node
	rm -rf "$R"; mkdir -p "$R"
	LOG=$R GP=zz- DRY=0
	. host/tools/kc_gate/lib.sh
	. host/tools/kc_gate/g3.sh
	g3_bg() { :; }
	g3_wait() { :; }
	for node in jogewindows macstudio; do
		printf '%s\n' "$@" > "$LOG/zz-g3-san-$node.lines"
		echo 0 > "$LOG/zz-g3-san-$node.rc"
	done
	stage_G3_sanitizers 2> /dev/null
}
OUT=$(g3san "asan-init kc_p2_tests 3" "0 passed, 0 failed, 0 skipped" 2>&1)
printf '%s\n' "$OUT" | grep -qF 'san jogewindows [FAIL: unit summary' || { printf '%s\n' "$OUT" >&2; die "stage_G3_sanitizers: '0 passed' is not a unit summary FAIL"; }
OUT=$(g3san "asan-init kc_p2_tests 0" "4 passed, 0 failed, 0 skipped" 2>&1)
printf '%s\n' "$OUT" | grep -qF 'san jogewindows [FAIL: no __asan_init' || { printf '%s\n' "$OUT" >&2; die "stage_G3_sanitizers: a zero __asan_init count is not a FAIL"; }
OUT=$(g3san "4 passed, 0 failed, 0 skipped" 2>&1)
printf '%s\n' "$OUT" | grep -qF 'san jogewindows [FAIL: no __asan_init' || { printf '%s\n' "$OUT" >&2; die "stage_G3_sanitizers: a missing asan-init line is not a FAIL"; }
OUT=$(g3san "asan-init kc_p2_tests 3" "4 passed, 0 failed, 0 skipped" "g3 cpp 20 traces equal, 2000 generated equal, 0 differences" 2>&1)
printf '%s\n' "$OUT" | grep -qxF 'san jogewindows unit 4 passed, 0 failed, 0 skipped [ok]' || { printf '%s\n' "$OUT" >&2; die "stage_G3_sanitizers: the good canned lines print no unit ok line"; }
printf '%s\n' "$OUT" | grep -qxF 'san jogewindows no ASan or UBSan report [ok]' || { printf '%s\n' "$OUT" >&2; die "stage_G3_sanitizers: the good canned lines print no final ok line"; }
printf '%s\n' "$OUT" | grep -q 'san jogewindows \[FAIL' && { printf '%s\n' "$OUT" >&2; die "stage_G3_sanitizers: a FAIL for the good canned lines"; }
pass

# 64 (GM12): the G3 run string and the G2 job print the asan-init lines (the job line and its parse), and no --fetch has a relative LOCAL_DIR (the lint of T0.3's rule)
[ "$(grep -c 'asan-init' host/tools/kc_gate/g2.sh)" -ge 2 ] || die "g2.sh has fewer than two lines with asan-init"
grep -q 'asan-init kc_p2_tests' host/tools/kc_gate/g3.sh || die "g3.sh prints no asan-init line"
out=$(grep -nE -- '--fetch "?[A-Za-z0-9_-]+:[^/$"]' host/tools/kc_gate/g?.sh)
[ -z "$out" ] || { printf '%s\n' "$out" >&2; die "a gate script has a --fetch with a relative LOCAL_DIR"; }
pass

# 65-80 (T0.9, I4): job names carry a hash of the file list. kc_job_suffix of lib.sh in a throwaway repository: 8 hex characters of the names
# below host/ (never the content); kc_reap_src and the names kc_jt and jt() pass, against a PATH stub ssh and a stub jogelab-test.sh
sfx() { bash -c '. "$1/host/tools/kc_gate/lib.sh"; kc_job_suffix "${2:-}"' _ "$ROOT" "${1:-}"; }
S=$T/sfx
mkdir -p "$S/host"
printf 'one\n' > "$S/host/a.txt"
git -C "$S" init -q
git -C "$S" add host/a.txt
S0=$(sfx "$S")
printf '%s\n' "$S0" | grep -Eq '^[0-9a-f]{8}$' || die "kc_job_suffix prints '$S0', want 8 hex characters"
pass
[ "$(cd "$S" && sfx)" = "$S0" ] || die "kc_job_suffix without an argument does not use the current directory"
pass
printf 'two, longer\n' > "$S/host/a.txt"
[ "$(sfx "$S")" = "$S0" ] || die "kc_job_suffix changed when only the content of a file changed"
pass
printf 'x\n' > "$S/host/b.txt"; git -C "$S" add host/b.txt
S1=$(sfx "$S")
[ "$S1" != "$S0" ] || die "kc_job_suffix did not change when a tracked file was added"
pass
rm -f "$S/host/b.txt"; git -C "$S" rm -q --cached host/b.txt
[ "$(sfx "$S")" = "$S0" ] || die "kc_job_suffix is not S0 again after the added file was removed"
pass
mv "$S/host/a.txt" "$S/host/c.txt"
[ "$(sfx "$S")" != "$S0" ] || die "kc_job_suffix did not change when a file was renamed"
mv "$S/host/c.txt" "$S/host/a.txt"
pass
printf 'u\n' > "$S/host/u.txt"
[ "$(sfx "$S")" != "$S0" ] || die "kc_job_suffix did not change for an untracked present file"
rm -f "$S/host/u.txt"
pass
ln -s a.txt "$S/host/l"
[ "$(sfx "$S")" != "$S0" ] || die "kc_job_suffix did not change for a new link"
rm -f "$S/host/l"
pass
# what the rsync of jogelab-test.sh leaves out, and the scratch output no job reads, is not in the hash; golden/ is
for f in build/x test/ratos/ref/y q/__pycache__/z test/kc/out/w .venv/v; do
	mkdir -p "$S/host/$(dirname "$f")"; printf 'z\n' > "$S/host/$f"
	[ "$(sfx "$S")" = "$S0" ] || die "kc_job_suffix changed for host/$f, which no job sends or reads"
	rm -rf "$S/host/${f%%/*}"
done
pass
mkdir -p "$S/host/test/kc/golden"; printf 'g\n' > "$S/host/test/kc/golden/g"
[ "$(sfx "$S")" != "$S0" ] || die "kc_job_suffix did not change for a file below host/test/kc/golden"
rm -rf "$S/host/test"
[ "$(sfx "$S")" = "$S0" ] || die "kc_job_suffix is not S0 after the test directory was removed"
pass

# kc_reap_src: one ssh to the cluster (a PATH stub records its arguments), nothing under DRY=1
mkdir -p "$T/bin"
printf '#!/bin/sh\necho "$*" >> "%s/ssh.args"\n' "$T" > "$T/bin/ssh"
chmod +x "$T/bin/ssh"
reap() { ( PATH=$T/bin:$PATH; . host/tools/kc_gate/lib.sh; "$@" ); }
: > "$T/ssh.args"
reap kc_reap_src
[ "$(wc -l < "$T/ssh.args")" -eq 1 ] || die "kc_reap_src left $(wc -l < "$T/ssh.args") ssh lines, want 1"
for w in jogelab '-mmin +1440' '-mmin -60' 'rm -rf' '/src' 'BatchMode=yes' 'ConnectTimeout=20' 'ServerAliveInterval=15' 'ServerAliveCountMax=4'; do
	grep -qF -e "$w" "$T/ssh.args" || { cat "$T/ssh.args" >&2; die "the kc_reap_src ssh line holds no '$w'"; }
done
pass
: > "$T/ssh.args"
DRY=1 reap kc_reap_src
[ ! -s "$T/ssh.args" ] || die "kc_reap_src ran ssh under DRY=1"
pass

# kc_reap_src against fixture job directories (finding TRI-01): the remote loop really runs, locally. A PATH stub ssh drops the "-o X" pairs and the
# host word, insists on the "cd /shared/home/hpc/ratos-esp && " head of the command and runs the rest after a cd into the fixture root, so the loop
# sees only $T/reapfx. Removed: the src of a job directory s2-*-<8 hex> whose lastnode is older than 24 hours and below which nothing was modified
# within 60 minutes. Kept: a src that is young (the directory itself or one file deep inside, a job of another worktree in its rsync phase), a
# lastnode that is 23 hours old or missing, a name that does not end in exactly 8 hex characters, kc/, run1, a directory without src. Nothing but
# the src of a removed directory goes: its lastnode and its other files stay.
mkdir -p "$T/reapbin"
cat > "$T/reapbin/ssh" <<'EOF'
#!/bin/bash
while [ "${1:-}" = -o ]; do shift 2; done
shift
cmd=$1
case $cmd in "cd /shared/home/hpc/ratos-esp && "*) ;; *) echo "reap stub: unexpected command: $cmd" >&2; exit 97 ;; esac
exec sh -c "cd \"\$REAPROOT\" && ${cmd#cd /shared/home/hpc/ratos-esp && }"
EOF
chmod +x "$T/reapbin/ssh"
RF=$T/reapfx
# mkjob <name> <lastnode: old|day|new|none> <src: old|mid|young-dir|young-file|none>: a job directory with a src tree of two files below host/ and firmware/
mkjob() {
	local d=$RF/$1 s
	mkdir -p "$d"
	printf 'node\n' > "$d/targets.txt"
	case $2 in
		old) printf 'jogewindows\n' > "$d/lastnode"; touch -d '3 days ago' "$d/lastnode" ;;
		day) printf 'jogewindows\n' > "$d/lastnode"; touch -d '23 hours ago' "$d/lastnode" ;;
		new) printf 'jogewindows\n' > "$d/lastnode" ;;
	esac
	[ "$3" != none ] || return 0
	mkdir -p "$d/src/host/a" "$d/src/firmware/x"
	printf 'one\n' > "$d/src/host/a/b.txt"; printf 'two\n' > "$d/src/firmware/x/y.txt"
	case $3 in mid) s='90 minutes ago' ;; *) s='3 days ago' ;; esac
	find "$d/src" -exec touch -d "$s" {} +
	case $3 in
		young-dir) touch "$d/src" ;;
		young-file) touch -d '30 minutes ago' "$d/src/host/a/b.txt" ;;
	esac
}
rm -rf "$RF"; mkdir -p "$RF"
mkjob s2-p3-gate-g4-build-aaaaaaaa old old          # removed
mkjob s2-m-old-0a1b2c3d old old                     # removed (digits and letters a-f)
mkjob s2-p3-gate-g4-mid-9a8b7c6d old mid            # removed: nothing below src is younger than 60 minutes (90 minutes is past the window)
mkjob s2-p3-gate-g4-fresh-bbbbbbbb old young-dir    # kept: src itself was modified a moment ago (the directory of a job that is in its rsync phase)
mkjob s2-p3-gate-g4-half-b1b2b3b4 old young-file    # kept: one file deep inside src is 30 minutes old
mkjob s2-p3-gate-g3-unit-cccccccc new old           # kept: lastnode is fresh
mkjob s2-p3-gate-g3-day-a1a1a1a1 day old            # kept: lastnode is 23 hours old
mkjob s2-m-nolast-eeeeeeee none old                 # kept: no lastnode
mkjob s2-p3-x-abcdef123 old old                     # kept: 9 hex characters
mkjob s2-p3-x-abcdeg12 old old                      # kept: g is no hex digit
mkjob s2-p3-x-abcdef1 old old                       # kept: 7 hex characters
mkjob s2-p3-gate-g4-nosrc-11111111 old none         # kept: nothing to remove
mkjob kc old old                                    # kept: never kc/
mkjob run1 old old                                  # kept: never run1
mkdir -p "$RF/kc/work/kc-g0/run1/m01"; printf 'ref\n' > "$RF/kc/work/kc-g0/run1/m01/m.jsonl"; touch -d '3 days ago' "$RF/kc/work/kc-g0/run1/m01/m.jsonl"   # a reference
reapfx_list() { (cd "$RF" && find . | LC_ALL=C sort); }
reapfx_list > "$T/reapfx.before"
reapfx_run() { ( PATH=$T/reapbin:$PATH; REAPROOT=$RF; export REAPROOT; . host/tools/kc_gate/lib.sh; DRY=0 kc_reap_src ) 2>&1; }
OUT=$(reapfx_run); RC=$?
[ "$RC" -eq 0 ] && [ -z "$OUT" ] || die "kc_reap_src over the fixture directories: exit $RC, output '$OUT'"
reapfx_list > "$T/reapfx.after"
gone=$(LC_ALL=C comm -23 "$T/reapfx.before" "$T/reapfx.after" | sed -n 's#^\./\([^/]*\)/src$#\1#p' | paste -sd' ')
[ "$gone" = "s2-m-old-0a1b2c3d s2-p3-gate-g4-build-aaaaaaaa s2-p3-gate-g4-mid-9a8b7c6d" ] || die "kc_reap_src removed the src of '$gone'"
pass
# only below the src of those three directories: lastnode and the other files stay, nothing else is touched, nothing is added
out=$(LC_ALL=C comm -23 "$T/reapfx.before" "$T/reapfx.after" | grep -vE '^\./(s2-m-old-0a1b2c3d|s2-p3-gate-g4-build-aaaaaaaa|s2-p3-gate-g4-mid-9a8b7c6d)/src(/|$)')
[ -z "$out" ] || die "kc_reap_src removed more than a src tree: $out"
[ -z "$(LC_ALL=C comm -13 "$T/reapfx.before" "$T/reapfx.after")" ] || die "kc_reap_src added a path"
for d in s2-m-old-0a1b2c3d s2-p3-gate-g4-build-aaaaaaaa s2-p3-gate-g4-mid-9a8b7c6d; do
	[ -f "$RF/$d/lastnode" ] && [ -f "$RF/$d/targets.txt" ] && [ ! -e "$RF/$d/src" ] || die "kc_reap_src: $d does not hold lastnode and targets.txt without src"
done
for d in s2-p3-gate-g4-fresh-bbbbbbbb s2-p3-gate-g4-half-b1b2b3b4; do
	[ -f "$RF/$d/src/host/a/b.txt" ] && [ -f "$RF/$d/src/firmware/x/y.txt" ] || die "kc_reap_src touched the young src of $d"
done
[ -f "$RF/kc/work/kc-g0/run1/m01/m.jsonl" ] && [ -d "$RF/kc/src" ] && [ -d "$RF/run1/src" ] || die "kc_reap_src touched kc/ or run1"
pass
# a second reap finds nothing more to remove
OUT=$(reapfx_run); RC=$?
reapfx_list > "$T/reapfx.again"
[ "$RC" -eq 0 ] && [ -z "$OUT" ] && cmp -s "$T/reapfx.after" "$T/reapfx.again" || die "a second kc_reap_src changed the fixture directories (exit $RC, output '$OUT')"
pass

# the old stage of a dry run prints the suffixed name
dry G0 --only 10
printf '%s\n' "$OUT" | grep -Eq -e '--name s2-p0-old-[0-9a-f]{8} ' || { printf '%s\n' "$OUT" >&2; die "dry G0 --only 10 prints no --name s2-p0-old-<8 hex> "; }
pass

# kc_jt and jt() of kc_p10_cluster.sh against a stub jogelab-test.sh in a temporary root: the stub records its arguments and whether an ssh (the reap) came first.
# Neither reaps per job (finding TRI-01): kc_jt runs no ssh at all, and the P10 driver runs exactly one reap per invocation, before its first job.
stub_jt() {  # <root>
	mkdir -p "$1/host/tools/kc_gate" "$1/host/tools/spikes/kc_timing"
	cp host/tools/kc_gate/lib.sh "$1/host/tools/kc_gate/lib.sh"
	printf '#!/bin/sh\necho "$*" >> "%s/args"\nif [ -s "%s/ssh.args" ]; then echo yes >> "%s/pre"; else echo no >> "%s/pre"; fi\necho "----- run output -----"\necho hi\n' "$T" "$T" "$T" "$T" > "$1/host/tools/jogelab-test.sh"
	chmod +x "$1/host/tools/jogelab-test.sh"
}
R=$T/jtroot
stub_jt "$R"
rm -f "$T/args" "$T/pre"; : > "$T/ssh.args"
OUT=$(cd "$R" && PATH=$T/bin:$PATH LOG=$T/jtlog GP=zz- DRY=0 bash -c 'mkdir -p "$LOG"; . host/tools/kc_gate/lib.sh; kc_jt zz-x "" "echo hi" ""; kc_jt zz-y "" "echo hi" ""' 2>&1); RC=$?
[ "$RC" -eq 0 ] || { printf '%s\n' "$OUT" >&2; die "kc_jt with the stub exited $RC"; }
[ -f "$T/jtlog/zz-x.out" ] || die "kc_jt left no \$LOG/zz-x.out"
[ "$(cat "$T/args")" != "" ] && grep -Eq -e '--name zz-x-[0-9a-f]{8}( |$)' "$T/args" || { cat "$T/args" >&2; die "kc_jt passed no --name zz-x-<8 hex> to jogelab-test.sh"; }
grep -qF -e "--name zz-x-$(sfx "$R")" "$T/args" || die "the --name suffix of kc_jt is not the kc_job_suffix of its root"
printf '%s\n' "$OUT" | grep -qx 'hi' || { printf '%s\n' "$OUT" >&2; die "kc_jt did not print the run output"; }
printf '%s\n' "$OUT" | grep -qF -e '+ JOGELAB_NODE=jogewindows JOGELAB_CPUS=8 JOGELAB_MEM=9000 host/tools/jogelab-test.sh --name zz-x-' || { printf '%s\n' "$OUT" >&2; die "the echoed kc_jt line does not show the suffixed name"; }
[ "$(grep -c . "$T/args")" -eq 2 ] || { cat "$T/args" >&2; die "two kc_jt calls did not start two jobs"; }
[ ! -s "$T/ssh.args" ] || { cat "$T/ssh.args" >&2; die "kc_jt ran an ssh (a per-job reap races a sibling job in its rsync phase)"; }
[ "$(cat "$T/pre")" = "$(printf 'no\nno')" ] || die "a kc_jt job saw an ssh before it started"
pass
R2=$T/p10root
stub_jt "$R2"
cp host/tools/spikes/kc_timing/kc_p10_cluster.sh host/tools/spikes/kc_timing/qemu-env.sh "$R2/host/tools/spikes/kc_timing/"   # the script reads qemu-env.sh when it loads
rm -f "$T/args" "$T/pre"; : > "$T/ssh.args"
(cd "$R2" && PATH=$T/bin:$PATH bash host/tools/spikes/kc_timing/kc_p10_cluster.sh ops-selftest > /dev/null 2>&1)   # prints FAIL lines for the stub, which is fine
grep -Eq -e '--name s2-p10-gch-opstest-jogewindows-[0-9a-f]{8}( |$)' "$T/args" || { cat "$T/args" >&2; die "jt() passed no --name s2-p10-gch-opstest-jogewindows-<8 hex>"; }
grep -qF -e "--name s2-p10-gch-opstest-jogewindows-$(sfx "$R2")" "$T/args" || die "the --name suffix of jt() is not the kc_job_suffix of its root"
[ "$(grep -c . "$T/args")" -eq 2 ] || { cat "$T/args" >&2; die "ops-selftest did not start two jobs (jogewindows, macstudio)"; }
[ "$(grep -c . "$T/ssh.args")" -eq 1 ] || { cat "$T/ssh.args" >&2; die "kc_p10_cluster.sh ran $(grep -c . "$T/ssh.args") ssh lines for two jobs, want exactly one reap"; }
[ "$(cat "$T/pre")" = "$(printf 'yes\nyes')" ] || die "a job of kc_p10_cluster.sh started before the reap ssh"
grep -qF -e '-mmin +1440' "$T/ssh.args" && grep -qF -e '-mmin -60' "$T/ssh.args" || die "kc_p10_cluster.sh left no kc_reap_src ssh line"
pass

# kc_gate.sh calls kc_reap_src exactly once per run (finding TRI-01): after the argument checks, before the first stage, once for all gates of an "all" run and
# never under --dry-run. The stub ssh at the top of this file logs every ssh in $T/gate-ssh.log; the fixture stage inputs of gate G0 fails when the log is
# still empty, so a PASS of G0 also proves that the reap came before the first stage.
GL=$T/gate-ssh.log
FR=$T/fx_reap
fixture "$FR" 'stage_G0_inputs() { if [ -s "'"$GL"'" ]; then echo "x [ok]"; else echo "x [FAIL: no reap before the first stage]"; fi; }'
for s in build unit vectors sweep recorded aarch64 lint; do echo "stage_G1_$s() { echo \"x [ok]\"; }"; done > "$FR/g1.sh"
: > "$GL"
run "$FR" G0
expect "reap before the first stage of G0" "GATE G0: PASS" 0
[ "$(grep -c . "$GL")" -eq 1 ] || { cat "$GL" >&2; die "kc_gate.sh G0 ran $(grep -c . "$GL") ssh lines, want exactly one reap"; }
for w in jogelab 'BatchMode=yes' '-mmin +1440' '-mmin -60' 'rm -rf'; do
	grep -qF -e "$w" "$GL" || { cat "$GL" >&2; die "the ssh line of the kc_gate.sh reap holds no '$w'"; }
done
pass
: > "$GL"
run "$FR" G0 --only 2
[ "$RC" -eq 0 ] && [ "$(grep -c . "$GL")" -eq 1 ] || { printf '%s\n' "$OUT" >&2; die "kc_gate.sh G0 --only 2: exit $RC, $(grep -c . "$GL") ssh lines, want exit 0 and one reap"; }
pass
# two gates, one reap: G0 and G1 both run (and pass) before G2 has no script
: > "$GL"
run "$FR" all
[ "$RC" -eq 1 ] && [ "$(last)" = "GATE G2: FAIL (build)" ] || { printf '%s\n' "$OUT" >&2; die "kc_gate.sh all over the G0 and G1 fixtures: exit $RC, last line '$(last)'"; }
printf '%s\n' "$OUT" | grep -qx "GATE G0: PASS$KSUF" && printf '%s\n' "$OUT" | grep -qx "GATE G1: PASS$KSUF" || { printf '%s\n' "$OUT" >&2; die "kc_gate.sh all did not pass G0 and G1"; }
[ "$(grep -c . "$GL")" -eq 1 ] || { cat "$GL" >&2; die "kc_gate.sh all ran $(grep -c . "$GL") ssh lines for two gates, want exactly one reap"; }
pass
# a usage or argument error exits before the reap
: > "$GL"
for a in "G99" "G0 --only 99" "all --branch" "G0 --track nosuch" "--only 1"; do
	OUT=$(KC_GATE_TEST=1 KC_GATE_SKIP_SHARED=1 KC_GATE_SCRIPTS=$FR $GATE $a 2>&1); RC=$?
	[ "$RC" -eq 2 ] || { printf '%s\n' "$OUT" >&2; die "kc_gate.sh $a: exit $RC, want 2"; }
done
[ ! -s "$GL" ] || { cat "$GL" >&2; die "kc_gate.sh reaped before an argument error"; }
pass
# --dry-run: no ssh at all, for one gate and for all
: > "$GL"
dry G0 --only 1,2
[ "$RC" -eq 0 ] || { printf '%s\n' "$OUT" >&2; die "dry G0 --only 1,2: exit $RC"; }
dry all
[ "$RC" -eq 0 ] || { printf '%s\n' "$OUT" >&2; die "dry all: exit $RC"; }
[ ! -s "$GL" ] || { cat "$GL" >&2; die "kc_gate.sh --dry-run ran an ssh (the reap)"; }
pass


# T0.12: the verdict functions of G0 stage 2 (g0.sh) against canned job outputs, each with its negative
g0call() { bash -c '. host/tools/kc_gate/lib.sh; . host/tools/kc_gate/g0.sh; "$@"' g0call "$@"; }
want_out() {  # <what> <wanted line> <command...>: the one line the command prints
	local what=$1 w=$2 got; shift 2
	got=$("$@" 2>&1) || { printf '%s\n' "$got" >&2; die "$what: the command failed: $got"; }
	[ "$got" = "$w" ] || die "$what: printed '$got', want '$w'"
	pass
}
printf 'noise\nregistry checks: ok (5)\ntest-exes: x\n' > "$T/v.reg"
printf 'noise\nregistry checks: FAIL: x\n' > "$T/v.noreg"
want_out "g0_verdict_has ok" "g0 selftest registry checks: ok (5) [ok]" g0call g0_verdict_has registry "$T/v.reg" "registry checks: ok (5)"
want_out "g0_verdict_has missing line" "g0 selftest registry [FAIL: no line 'registry checks: ok (5)']" g0call g0_verdict_has registry "$T/v.noreg" "registry checks: ok (5)"
want_out "g0_verdict_has missing file" "g0 selftest registry [FAIL: no line 'registry checks: ok (5)']" g0call g0_verdict_has registry "$T/v.nofile" "registry checks: ok (5)"
printf 'x\npaths lint tests: ok (7 checks)\n' > "$T/v.pl"
printf 'Ran 3 tests\n\nOK\n\n' > "$T/v.ok"
printf 'x\ncc_check tests: ok (4 cases)\n' > "$T/v.cc"
printf 'Ran 3 tests\n\nFAILED (failures=1)\n' > "$T/v.bad"
want_out "g0_verdict_last paths lint" "g0 selftest paths lint tests: ok (7 checks) [ok]" g0call g0_verdict_last "paths lint tests" "$T/v.pl" "paths lint tests: ok (7 checks)"
want_out "g0_verdict_last dict" "g0 selftest test_gen_dict.py: OK [ok]" g0call g0_verdict_last test_gen_dict.py "$T/v.ok" OK
want_out "g0_verdict_last cc_check" "g0 selftest cc_check tests: ok (4 cases) [ok]" g0call g0_verdict_last "cc_check tests" "$T/v.cc" "cc_check tests: ok (4 cases)"
want_out "g0_verdict_last failing last line" "g0 selftest test_gen_dict.py [FAIL: last line 'FAILED (failures=1)']" g0call g0_verdict_last test_gen_dict.py "$T/v.bad" OK
want_out "g0_verdict_last wrong line" "g0 selftest cc_check tests [FAIL: last line 'paths lint tests: ok (7 checks)']" g0call g0_verdict_last "cc_check tests" "$T/v.pl" "cc_check tests: ok (4 cases)"
printf 'x\ntest-exes: kc_t0_tests kc_p1_tests kc_p2_tests kc_p3_tests kc_p4_tests \n' > "$T/v.exe"
printf 'test-exes: kc_t0_tests kc_zz_tests\n' > "$T/v.exe.zz"
printf 'test-exes: \n' > "$T/v.exe.empty"
printf 'x\ny\n' > "$T/v.exe.none"
printf 'test-exes: kc_t0_tests kc_p1_tests kc_p2_tests kc_p4_tests\n' > "$T/v.exe.nop3"
want_out "g0_exes_verdict ok" "g0 selftest test executables: kc_t0_tests kc_p1_tests kc_p2_tests kc_p3_tests kc_p4_tests each named by a gate [ok]" g0call g0_exes_verdict "$T/v.exe"
want_out "g0_exes_verdict unknown name" "g0 selftest test executables [FAIL: kc_zz_tests is named by no gate]" g0call g0_exes_verdict "$T/v.exe.zz"
want_out "g0_exes_verdict no name" "g0 selftest test executables [FAIL: no test-exes line or no names]" g0call g0_exes_verdict "$T/v.exe.empty"
want_out "g0_exes_verdict no line" "g0 selftest test executables [FAIL: no test-exes line or no names]" g0call g0_exes_verdict "$T/v.exe.none"
want_out "g0_exes_verdict not built" "g0 selftest test executables [FAIL: kc_p3_tests is named by a gate but not built]" g0call g0_exes_verdict "$T/v.exe.nop3"

# T0.12: the dry run of G0 stage 2 prints the new jobs and commands
OUT=$($GATE G0 --only 2 --dry-run 2>&1); RC=$?
for w in 'g0-t0-[0-9a-f]\{8\}' '--target kc_t0_tests' 'run_registry_checks.sh' 'test_paths_lint.sh' 'test_cc_check.sh' 'g0-self-dict'; do
	printf '%s\n' "$OUT" | grep -q -e "$w" || { printf '%s\n' "$OUT" >&2; die "G0 --only 2 --dry-run prints nothing for '$w'"; }
done
pass

# T0.13: the dry run of G3 stage 4 prints the two jobs of the permanent poller differential, and g3_vp_features reads the counts vp_py.py wrote
OUT=$($GATE G3 --only 4 --dry-run 2>&1); RC=$?
for w in 'vp_py.py' 'kc_vp_run' 'g3-vpy ' 'g3-vp-[0-9a-f]\{8\}'; do
	printf '%s\n' "$OUT" | grep -q -e "$w" || { printf '%s\n' "$OUT" >&2; die "G3 --only 4 --dry-run prints nothing for '$w'"; }
done
pass
g3feat() {  # <feat file>; called only inside $( )
	bash -c '. host/tools/kc_gate/lib.sh; . host/tools/kc_gate/g3.sh; g3_vp_features "$1"; true' _ "$1"
}
printf 'FEAT empty 41\nFEAT modify_after_eof 17\nFEAT null_eof 59\nFEAT hup_without_in 8\n' > "$T/feat.ok"
printf 'FEAT empty 41\nFEAT modify_after_eof 17\nFEAT null_eof 0\nFEAT hup_without_in 8\n' > "$T/feat.null0"
: > "$T/feat.empty"
want_out "g3_vp_features all four counts" "g3 vpoll features: empty 41 modify_after_eof 17 null_eof 59 hup_without_in 8 [ok]" g3feat "$T/feat.ok"
want_out "g3_vp_features a count of 0" "cpp vpoll [FAIL: feature null_eof never generated]" g3feat "$T/feat.null0"
want_out "g3_vp_features an empty file" "cpp vpoll [FAIL: no feature counts]" g3feat "$T/feat.empty"

# G.1: gate G4 milestone A (g4.sh): the branch table, the pure judges and the killed-job rule, against canned job output. No cluster job, no compiler.
# g4_t runs its arguments in a subshell that has sourced lib.sh and g4.sh (the dispatcher's variables are set by hand; kc_partial appends to $LOG/partial.notes);
# G4T_N=2 makes a two-scenario corpus
g4_t() {
	mkdir -p "$T/g4log"
	(
		set -uo pipefail
		LOG=$T/g4log GP=zz- DRY=0 BRANCH=0
		. host/tools/kc_gate/lib.sh
		. host/tools/kc_gate/g4.sh
		KC_CORPUS_N=${G4T_N:-$KC_CORPUS_N}
		"$@"
	)
}
# g4w <what> <wanted output> <cmd...>: the output of the command (through g4_t, unless the command is g4b) must equal the wanted text
g4w() {
	local what=$1 want=$2 got
	shift 2
	case $1 in
		g4b) got=$("$@" 2>&1) ;;
		*) got=$(g4_t "$@" 2>&1) ;;
	esac
	[ "$got" = "$want" ] || die "g4 $what: got '$got'"
	pass
}
# g4b <branch> <cmd...>: the same subshell with BRANCH=1 and the branch name fixed
g4b() {
	local b=$1
	shift
	mkdir -p "$T/g4log"
	(
		set -uo pipefail
		LOG=$T/g4log GP=zz- DRY=0 BRANCH=1
		. host/tools/kc_gate/lib.sh
		. host/tools/kc_gate/g4.sh
		KC_CORPUS_N=${G4T_N:-$KC_CORPUS_N}
		g4_branch_name() { echo "$b"; }
		"$@"
	)
}

# the branch table of contract 8.3 and the two pure functions of Changes 20
g4w "row s3-base" "10,11 -" g4_branch_stages s3-base
g4w "row s3-core" "1,2,3,4,9,10,11 core" g4_branch_stages s3-core
g4w "row s3-mcu" "1,2,3,4,9,10,11 mcu" g4_branch_stages s3-mcu
g4w "row s3-motion" "1,2,3,4,9,10,11 motion" g4_branch_stages s3-motion
g4w "row s3-io" "1,2,3,4,9,10,11 io" g4_branch_stages s3-io
g4w "row s3-misc" "1,2,3,4,9,10,11 misc" g4_branch_stages s3-misc
g4w "row s3-gate" "1,2,3,4,9,10,11 core" g4_branch_stages s3-gate
g4_t g4_branch_stages s3-x > /dev/null 2>&1; [ $? -eq 1 ] || die "g4 unknown branch name did not return 1"
g4w "needs core" "mcu motion io misc" g4_branch_needs s3-core
g4w "needs mcu" "motion io misc" g4_branch_needs s3-mcu
g4w "needs motion" "io misc" g4_branch_needs s3-motion
g4w "needs io" "motion misc" g4_branch_needs s3-io
g4w "needs misc" "motion io" g4_branch_needs s3-misc
g4w "needs gate" "every track" g4_branch_needs s3-gate
g4w "needs base" "every track" g4_branch_needs s3-base
g4w "partial" "partial note: g4 run needs mcu motion io misc (cross-track stage not run on a branch) [ok]" g4b s3-core g4_cross run
g4w "partial of the gate branch" "partial note: g4 san run needs every track (cross-track stage not run on a branch) [ok]" g4b s3-gate g4_cross "san run"
g4w "no partial off a branch" "" g4_cross run
g4w "unknown under --branch" "g4 branch [FAIL: --branch on s3-x: not a track branch of §2.1]" g4b s3-x g4_plan
g4w "plan off a branch" "" g4_plan

# stage 3: the name check (contract 3.9 and 8.2), the group judge and the group count
printf 'core_a\nmcu_b\nmotion_stepper_gear_ratio_default\nscale_x\nmisc_core_c\n' > "$T/names"
g4w "names" "g4 unit names [FAIL: test motion_stepper_gear_ratio_default: io_ inside the name]
g4 unit names [FAIL: test scale_x: no track token at the start]
g4 unit names [FAIL: test misc_core_c: core_ inside the name]" g4_check_names "$T/names"
g4_t g4_check_names "$T/names" > /dev/null; [ $? -eq 1 ] || die "g4 names: a bad list did not return 1"
printf 'core_a\nmcu_b\nmotion_gear_rate_default\nio_c\nmisc_d\n' > "$T/names.ok"
g4w "names clean" "" g4_check_names "$T/names.ok"
g4_t g4_check_names "$T/names.ok"; [ $? -eq 0 ] || die "g4 names: a clean list did not return 0"
g4w "group ok" "g4 unit core: 4 passed, 0 failed, 0 skipped [ok]" g4_judge_group core "group core rc=0 4 passed, 0 failed, 0 skipped" 4
g4w "group skip" "g4 unit mcu [FAIL: unit mcu: 3 passed, 0 failed, 1 skipped]" g4_judge_group mcu "group mcu rc=77 3 passed, 0 failed, 1 skipped" 4
g4w "group none" "g4 unit io [FAIL: unit io: no test matches 'io_']" g4_judge_group io "group io rc=2 no test matches 'io_'" 0
g4w "group count" "g4 unit misc [FAIL: unit misc: 5 passed but --list names 6]" g4_judge_group misc "group misc rc=0 5 passed, 0 failed, 0 skipped" 6
g4w "group zero passed" "g4 unit core [FAIL: unit core: 0 passed, 0 failed, 0 skipped]" g4_judge_group core "group core rc=0 0 passed, 0 failed, 0 skipped" 0
g4w "group exit with a good last line" "g4 unit core [FAIL: unit core: exit 1: 4 passed, 0 failed, 0 skipped]" g4_judge_group core "group core rc=1 4 passed, 0 failed, 0 skipped" 4
g4w "group missing line" "g4 unit motion [FAIL: unit motion: no group line]" g4_judge_group motion "" 2
g4w "group n" "4" g4_group_n "group core rc=0 4 passed, 0 failed, 0 skipped"

# stage 1: the inputs judge over canned sections
g4mk() {  # <file> <ids> <manifest lines> <refs lines>
	{
		echo ids-begin; for i in $2; do echo "$i"; done; echo ids-end
		echo manifest-begin; [ -z "$3" ] || printf '%s\n' "$3"; echo manifest-end
		echo refs-begin; [ -z "$4" ] || printf '%s\n' "$4"; echo refs-end
	} > "$1"
}
G4MOK=$'manifest: ok (450 keys checked, 0 unchecked)\nmanifest rc=0'
g4mk "$T/in.ok" "c00 m01" "$G4MOK" ""
g4mk "$T/in.ids3" "c00 m01 m02" "$G4MOK" ""
g4mk "$T/in.stale" "c00 m01" $'STALE ref/c00/e.jsonl\nmanifest: FAIL (1 problems)\nmanifest rc=1' ""
g4mk "$T/in.unkeyed" "c00 m01" $'UNKEYED ref/c05/m.jsonl\nmanifest: FAIL (1 problems)\nmanifest rc=3' ""
g4mk "$T/in.missing" "c00 m01" $'MISSING ref/m01/k.jsonl\nmanifest: FAIL (1 problems)\nmanifest rc=3' ""
g4mk "$T/in.nofile" "c00 m01" "$G4MOK" "missing m01 objects.jsonl"
g4mk "$T/in.unchecked" "c00 m01" $'manifest: ok (449 keys checked, 1 unchecked)\nmanifest rc=0' ""
g4mk "$T/in.rc2" "c00 m01" "manifest rc=2" ""
g4mk "$T/in.unreadable" "c00 m01" $'unreadable inputs\nmanifest rc=0' ""
g4mk "$T/in.norc" "c00 m01" "manifest: ok (450 keys checked, 0 unchecked)" ""
g4mk "$T/in.both" "c00 m01" $'STALE ref/c00/e.jsonl\nmanifest rc=3' "missing c00 settings.jsonl"
printf 'ids-begin\nc00\nm01\nids-end\nmanifest-begin\nmanifest: ok (450 keys checked, 0 unchecked)\nmanifest rc=0\nmanifest-end\nrefs-begin\n' > "$T/in.cut"
G4T_N=2 g4w "inputs ok" "g4 inputs: 2 scenarios [ok]
g4 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]
g4 inputs: 2 references hold settings.jsonl and objects.jsonl [ok]" g4_judge_inputs "$T/in.ok"
G4T_N=2 g4w "inputs ids" "g4 inputs [FAIL: 3 scenario ids, expected 2]" g4_judge_inputs "$T/in.ids3"
G4T_N=2 g4w "inputs STALE" "g4 inputs [FAIL: manifest STALE ref/c00/e.jsonl]" g4_judge_inputs "$T/in.stale"
G4T_N=2 g4w "inputs UNKEYED" "g4 inputs [FAIL: manifest UNKEYED ref/c05/m.jsonl]" g4_judge_inputs "$T/in.unkeyed"
G4T_N=2 g4w "inputs MISSING" "g4 inputs [FAIL: manifest MISSING ref/m01/k.jsonl]" g4_judge_inputs "$T/in.missing"
G4T_N=2 g4w "inputs reference file" "g4 inputs [FAIL: m01 lacks objects.jsonl]" g4_judge_inputs "$T/in.nofile"
G4T_N=2 g4w "inputs unchecked" "g4 inputs [FAIL: manifest 1 unchecked]" g4_judge_inputs "$T/in.unchecked"
G4T_N=2 g4w "inputs manifest exit" "g4 inputs [FAIL: manifest exit 2]" g4_judge_inputs "$T/in.rc2"
G4T_N=2 g4w "inputs unreadable" "g4 inputs [FAIL: manifest: unreadable inputs]" g4_judge_inputs "$T/in.unreadable"
G4T_N=2 g4w "inputs no manifest rc" "g4 inputs [FAIL: manifest exit unknown]" g4_judge_inputs "$T/in.norc"
G4T_N=2 g4w "inputs manifest before references" "g4 inputs [FAIL: manifest STALE ref/c00/e.jsonl]" g4_judge_inputs "$T/in.both"
G4T_N=2 g4w "inputs cut off references section" "g4 inputs [FAIL: no references section]" g4_judge_inputs "$T/in.cut"

# stage 4: the private-home judge
printf 'pi c00 rc=0\npi m01 rc=0\n' > "$T/pi.ok"
printf 'pi c00 rc=0\npi m01 rc=2\n' > "$T/pi.rc2"
printf 'pi c00 rc=0\n' > "$T/pi.short"
G4T_N=2 g4w "pi ok" "g4 pi: 2 private homes built [ok]" g4_judge_pi "$T/pi.ok"
G4T_N=2 g4w "pi exit" "g4 pi m01 [FAIL: kc_ref exit 2]" g4_judge_pi "$T/pi.rc2"
G4T_N=2 g4w "pi missing line" "g4 pi [FAIL: 1 of 2 private homes built]" g4_judge_pi "$T/pi.short"

# stage 9 (unit part) and stage 8 (unit part)
printf 'asan-init kc_p3_tests 3\nok   core_x\n4 passed, 0 failed, 0 skipped\n' > "$T/san.ok"
printf 'asan-init kc_p3_tests 0\nok   core_x\n4 passed, 0 failed, 0 skipped\n' > "$T/san.noinit"
printf 'asan-init kc_p3_tests 3\nok   core_x\n0 passed, 0 failed, 0 skipped\n' > "$T/san.zero"
printf 'asan-init kc_p3_tests 3\n==1==ERROR: AddressSanitizer: heap-use-after-free\nok   core_x\n4 passed, 0 failed, 0 skipped\n' > "$T/san.report"
printf 'asan-init kc_p3_tests 3\nx.cpp:3:5: runtime error: signed integer overflow\n4 passed, 0 failed, 0 skipped\n' > "$T/san.ubsan"
g4w "san ok" "g4 san unit: 4 passed, 0 failed, 0 skipped [ok]" g4_judge_san_unit "$T/san.ok"
g4w "san no asan_init" "g4 san [FAIL: san no __asan_init in kc_p3_tests]" g4_judge_san_unit "$T/san.noinit"
g4w "san zero tests" "g4 san [FAIL: san unit summary '0 passed, 0 failed, 0 skipped']" g4_judge_san_unit "$T/san.zero"
g4w "san report" "g4 san [FAIL: san report: ==1==ERROR: AddressSanitizer: heap-use-after-free]" g4_judge_san_unit "$T/san.report"
g4w "san ubsan report" "g4 san [FAIL: san report: x.cpp:3:5: runtime error: signed integer overflow]" g4_judge_san_unit "$T/san.ubsan"
printf 'ok   io_thermistor_a\n4 passed, 0 failed, 0 skipped\n' > "$T/th.ok"
printf 'ok   io_thermistor_a\n3 passed, 0 failed, 0 skipped\n' > "$T/th.three"
g4w "thermistor unit" "g4 thermistor unit: 4 passed, 0 failed, 0 skipped [ok]" g4_judge_therm_unit "$T/th.ok"
g4w "thermistor unit of three" "g4 thermistor [FAIL: thermistor unit: 3 passed, 0 failed, 0 skipped]" g4_judge_therm_unit "$T/th.three"

# G.2: stage 5 (run) and the kc_run part of stage 9 (g4_judge_run, g4_judge_san_run and g4_run.sh), against canned output. The done lines carry invented shapes.
G4D1='kc_run: c00 config phase done: objects=278 settings=233 events=701 k=1 m=45 m2=2 startable=true'
G4D2='kc_run: m01 config phase done: objects=120 settings=90 events=300 k=1 m=30 m2=0 startable=true'
G4OK1="g4 run c00: objects=278 settings=233 events=701 k=1 startable=true [ok]"
g4rk() {  # <file> <the rest of the run line of m01 after "run m01 ">: a two-scenario run file whose first scenario is good
	printf 'run c00 rc=0 %s\nsan c00 0\nrun m01 %s\nsan m01 0\n' "$G4D1" "$2" > "$1"
}
g4rk "$T/run.ok" "rc=0 $G4D2"
G4T_N=2 g4w "run ok" "$G4OK1
g4 run m01: objects=120 settings=90 events=300 k=1 startable=true [ok]" g4_judge_run "$T/run.ok"
g4rk "$T/run.rc1" "rc=1 ${G4D2%true}false"
G4T_N=2 g4w "run exit 1 is not startable" "$G4OK1
g4 run m01 [FAIL: not startable]" g4_judge_run "$T/run.rc1"
g4rk "$T/run.rc1t" "rc=1 $G4D2"
G4T_N=2 g4w "run exit 1 whatever the line says" "$G4OK1
g4 run m01 [FAIL: not startable]" g4_judge_run "$T/run.rc1t"
g4rk "$T/run.rc0f" "rc=0 ${G4D2%true}false"
G4T_N=2 g4w "run exit 0 with startable=false" "$G4OK1
g4 run m01 [FAIL: not startable]" g4_judge_run "$T/run.rc0f"
g4rk "$T/run.rc3" "rc=3 kc_run: m01 FAIL: unknown section"
G4T_N=2 g4w "run exit 3" "$G4OK1
g4 run m01 [FAIL: kc_run exit 3: unknown section]" g4_judge_run "$T/run.rc3"
g4rk "$T/run.rc4" "rc=4 kc_run: m01 FAIL: no constructor for section fan"
G4T_N=2 g4w "run exit 4" "$G4OK1
g4 run m01 [FAIL: kc_run exit 4: no constructor for section fan]" g4_judge_run "$T/run.rc4"
g4rk "$T/run.rc2" "rc=2 kc_run: not implemented"
G4T_N=2 g4w "run exit 2 skeleton" "$G4OK1
g4 run m01 [FAIL: kc_run exit 2: kc_run: not implemented]" g4_judge_run "$T/run.rc2"
g4rk "$T/run.rc2d" "rc=2 kc_run: dictionary 'rpi': the config has no [mcu rpi] section"
G4T_N=2 g4w "run exit 2 dictionary" "$G4OK1
g4 run m01 [FAIL: kc_run exit 2: kc_run: dictionary 'rpi': the config has no [mcu rpi] section]" g4_judge_run "$T/run.rc2d"
g4rk "$T/run.wrong" "rc=0 kc_run: m01 gone wrong"
G4T_N=2 g4w "run exit 0 with another last line" "$G4OK1
g4 run m01 [FAIL: kc_run exit 0: kc_run: m01 gone wrong]" g4_judge_run "$T/run.wrong"
g4rk "$T/run.otherid" "rc=0 $G4D1"
G4T_N=2 g4w "run done line of another id" "$G4OK1
g4 run m01 [FAIL: kc_run exit 0: $G4D1]" g4_judge_run "$T/run.otherid"
g4rk "$T/run.bare" "rc=5"
G4T_N=2 g4w "run exit 5 without any output" "$G4OK1
g4 run m01 [FAIL: kc_run exit 5: ]" g4_judge_run "$T/run.bare"
printf 'run c00 rc=0 %s\nsan c00 0\n' "$G4D1" > "$T/run.one"
G4T_N=2 g4w "run one scenario of two" "g4 run [FAIL: 1 scenarios ran, expected 2]" g4_judge_run "$T/run.one"
: > "$T/run.none"
G4T_N=2 g4w "run no scenario" "g4 run [FAIL: 0 scenarios ran, expected 2]" g4_judge_run "$T/run.none"
printf 'run w1_gap0.02 rc=0 kc_run: w1_gap0.02 config phase done: objects=1 settings=2 events=3 k=1 m=4 m2=5 startable=true\n' > "$T/run.dot"
G4T_N=1 g4w "run an id with a dot" "g4 run w1_gap0.02: objects=1 settings=2 events=3 k=1 startable=true [ok]" g4_judge_run "$T/run.dot"

# the san run judge: the order of the outcomes is exit, sanitizer lines, same; the file lines are found by id, whatever their order
g4sk() {  # <file> <asan-init count> <the rest of the run line of m01 after "run m01 "> <san m01> <same m01> [<run line of c00 after "run c00 "> <same c00>]
	printf 'asan-init kc_run %s\nrun c00 %s\nrun m01 %s\nsan c00 0\nsan m01 %s\nsame c00 %s\nsame m01 %s\n' "$2" "${6:-rc=0 $G4D1}" "$3" "$4" "${7:-0}" "$5" > "$1"
}
g4sk "$T/sr.ok" 5 "rc=0 $G4D2" 0 0
g4w "san run ok" "g4 san run c00 [ok]
g4 san run m01 [ok]" g4_judge_san_run "$T/sr.ok"
g4sk "$T/sr.diff" 5 "rc=0 $G4D2" 0 2
g4w "san run output differs" "g4 san run c00 [ok]
g4 san [FAIL: san run m01 output differs from stage 5 in 2 files]" g4_judge_san_run "$T/sr.diff"
g4sk "$T/sr.nostage5" 5 "rc=0 $G4D2" 0 -1
g4w "san run no stage 5 output" "g4 san run c00 [ok]
g4 san [FAIL: san run m01 has no stage 5 output to compare]" g4_judge_san_run "$T/sr.nostage5"
g4sk "$T/sr.report" 5 "rc=0 $G4D2" 2 0
g4w "san run sanitizer report" "g4 san run c00 [ok]
g4 san [FAIL: san run m01 sanitizer report (2 lines)]" g4_judge_san_run "$T/sr.report"
g4sk "$T/sr.rc3" 5 "rc=3 kc_run: m01 FAIL: unknown section" 0 0
g4w "san run exit 3" "g4 san run c00 [ok]
g4 san [FAIL: san run m01 exit 3: kc_run: m01 FAIL: unknown section]" g4_judge_san_run "$T/sr.rc3"
g4sk "$T/sr.noinit" 0 "rc=0 $G4D2" 0 0
g4w "san run no asan-init" "g4 san [FAIL: san no __asan_init in kc_run]" g4_judge_san_run "$T/sr.noinit"
g4sk "$T/sr.before4" 5 "rc=0 $G4D2" 0 0 "rc=4 kc_run: c00 FAIL: no constructor for section fan" -1
g4w "san run exit before the missing output" "g4 san [FAIL: san run c00 exit 4: kc_run: c00 FAIL: no constructor for section fan]
g4 san run m01 [ok]" g4_judge_san_run "$T/sr.before4"
g4sk "$T/sr.order" 5 "rc=0 $G4D2" 2 3
g4w "san run sanitizer lines before same" "g4 san run c00 [ok]
g4 san [FAIL: san run m01 sanitizer report (2 lines)]" g4_judge_san_run "$T/sr.order"
printf 'asan-init kc_run 5\nrun c00 rc=0 %s\nsan c00 0\nsame c00 0\n' "$G4D1" > "$T/sr.norun"
g4w "san run a missing run line" "g4 san run c00 [ok]
g4 san [FAIL: san run m01 exit unknown: no run line]" g4_judge_san_run "$T/sr.norun"
printf 'asan-init kc_run 5\nrun c00 rc=0 %s\nrun m01 rc=0 %s\nsan c00 0\nsan m01 0\nsame c00 0\n' "$G4D1" "$G4D2" > "$T/sr.nosame"
g4w "san run a missing same line" "g4 san run c00 [ok]
g4 san [FAIL: san run m01 has no same line]" g4_judge_san_run "$T/sr.nosame"
# a missing san line is a FAIL, not a 0 (G.5 review carry-over): judged after the exit status and before the same line
printf 'asan-init kc_run 5\nrun c00 rc=0 %s\nrun m01 rc=0 %s\nsan c00 0\nsame c00 0\nsame m01 0\n' "$G4D1" "$G4D2" > "$T/sr.nosan"
g4w "san run a missing san line" "g4 san run c00 [ok]
g4 san [FAIL: san run m01 has no san line]" g4_judge_san_run "$T/sr.nosan"
printf 'asan-init kc_run 5\nrun c00 rc=0 %s\nrun m01 rc=0 %s\nsan c00 0\nsame c00 0\n' "$G4D1" "$G4D2" > "$T/sr.nosan2"
g4w "san run a missing san line before a missing same line" "g4 san run c00 [ok]
g4 san [FAIL: san run m01 has no san line]" g4_judge_san_run "$T/sr.nosan2"
printf 'asan-init kc_run 5\nrun c00 rc=0 %s\nrun m01 rc=3 kc_run: m01 FAIL: x\nsan c00 0\nsame c00 0\n' "$G4D1" > "$T/sr.nosan3"
g4w "san run the exit status before a missing san line" "g4 san run c00 [ok]
g4 san [FAIL: san run m01 exit 3: kc_run: m01 FAIL: x]" g4_judge_san_run "$T/sr.nosan3"

# g4_run.sh over a stub kc_run (a shell script that writes channel files; no compiler, no cluster): the printed lines, the clearing of the out dir,
# the ordering of "all", and the three values of "same" (equal, differing or one-sided files, no plain directory)
mkdir -p "$T/rs/host/test/kc/scenarios/c" "$T/rs/host/test/kc/scenarios/m" "$T/rs/host/test/kc/scenarios/w"
for f in c/c00 m/m01 w/w1_gap0.02; do echo '{}' > "$T/rs/host/test/kc/scenarios/$f.json"; done
cat > "$T/rs/stub_kc_run" <<'STUB'
#!/bin/sh
# stub kc_run: --scenario F --inputs D --pi P --out O; STUB_MODE picks what it writes
while [ $# -gt 0 ]; do
	case $1 in --scenario) f=$2 ;; --out) o=$2 ;; --pi) p=$2 ;; esac
	shift
done
id=$(basename "$f" .json)
mkdir -p "$o"
echo "e of $id" > "$o/e.jsonl"
echo "m of $id${STUB_MODE:+ $STUB_MODE}" > "$o/m.jsonl"
echo "{\"scenario\":\"$id\"}" > "$o/meta.json"
[ "$STUB_MODE" = extra ] && [ "$id" = m01 ] && echo "m2" > "$o/m2.jsonl"
echo "pi was $p"
[ "$id" = m01 ] && [ -n "$STUB_MODE" ] && { echo "==1==ERROR: AddressSanitizer: stub" >&2; echo "x.cpp:1:1: runtime error: stub" >&2; exit 1; }
echo "kc_run: $id config phase done: objects=1 settings=2 events=3 k=1 m=4 m2=0 startable=true"
exit 0
STUB
chmod +x "$T/rs/stub_kc_run"
mkdir -p "$T/rs/o1/zz" && echo stale > "$T/rs/o1/zz/old"
got=$(env HOSTSRC="$T/rs/host" sh host/tools/kc_gate/g4_run.sh "$T/rs/stub_kc_run" "$T/rs/o1" /pi/root /in/dir - all)
want="inputs /in/dir
run c00 rc=0 kc_run: c00 config phase done: objects=1 settings=2 events=3 k=1 m=4 m2=0 startable=true
san c00 0
run m01 rc=0 kc_run: m01 config phase done: objects=1 settings=2 events=3 k=1 m=4 m2=0 startable=true
san m01 0
run w1_gap0.02 rc=0 kc_run: w1_gap0.02 config phase done: objects=1 settings=2 events=3 k=1 m=4 m2=0 startable=true
san w1_gap0.02 0"
[ "$got" = "$want" ] || { printf '%s\n' "$got" >&2; die "g4_run.sh: all, no comparison"; }
[ ! -e "$T/rs/o1/zz" ] && [ -f "$T/rs/o1/m01.log" ] && [ -f "$T/rs/o1/w1_gap0.02/meta.json" ] || die "g4_run.sh: the out dir was not cleared or the logs are missing"
grep -qx 'pi was /pi/root/c00' "$T/rs/o1/c00.log" || die "g4_run.sh: the private home of an id is not <pi root>/<id>"
pass
got=$(env HOSTSRC="$T/rs/host" STUB_MODE=extra sh host/tools/kc_gate/g4_run.sh "$T/rs/stub_kc_run" "$T/rs/o2" /pi/root /in/dir "$T/rs/o1" c00 m01 nosuch)
want="inputs /in/dir
run c00 rc=0 kc_run: c00 config phase done: objects=1 settings=2 events=3 k=1 m=4 m2=0 startable=true
san c00 0
same c00 1
run m01 rc=1 x.cpp:1:1: runtime error: stub
san m01 2
same m01 2
run nosuch rc=2 g4_run: no scenario file nosuch.json"
[ "$got" = "$want" ] || { printf '%s\n' "$got" >&2; die "g4_run.sh: named ids against a plain directory"; }
pass
rm -rf "$T/rs/o1/c00"
got=$(env HOSTSRC="$T/rs/host" sh host/tools/kc_gate/g4_run.sh "$T/rs/stub_kc_run" "$T/rs/o3" /pi/root /in/dir "$T/rs/o1" c00)
[ "$(printf '%s\n' "$got" | tail -n 1)" = "same c00 -1" ] || { printf '%s\n' "$got" >&2; die "g4_run.sh: an absent plain directory is not -1"; }
pass
got=$(env HOSTSRC="$T/rs/host" sh host/tools/kc_gate/g4_run.sh "$T/rs/stub_kc_run" "$T/rs/o1" /pi/root /in/dir "$T/rs/o1b" m01 > /dev/null; echo rc=$?)
[ "$got" = "rc=0" ] || die "g4_run.sh: exit status $got"
pass

# g4_ran: a job with status 0 is silent, any other status (or none) prints the FAIL line first
mkdir -p "$T/g4log"
echo 0 > "$T/g4log/zz-g4-a.rc"; echo 124 > "$T/g4log/zz-g4-b.rc"
g4w "ran ok" "" g4_ran unit zz-g4-a
g4w "ran killed" "g4 unit [FAIL: job zz-g4-b exit 124]" g4_ran unit zz-g4-b
g4w "ran no status" "g4 unit [FAIL: job zz-g4-c exit unknown]" g4_ran unit zz-g4-c

# the killed-job rule, one fixture per stage: the stage runs over canned, complete and good job output, the job named gets status 124 and every other
# job 0. g4k <killed job or none> <stage function>: g4_nj, g4_jt and g4_bg copy $G4CAN/<job>.lines into $LOG instead of running anything
G4CAN=$T/g4can
mkdir -p "$G4CAN"
cp "$T/in.ok" "$G4CAN/inputs.lines"
cp "$T/pi.ok" "$G4CAN/pi.lines"
echo kc_p3_tests > "$G4CAN/build.lines"
echo kc_run > "$G4CAN/runbuild.lines"
cp "$T/san.ok" "$G4CAN/san.lines"
printf 'inputs /shared/inputs\nrun c00 rc=0 %s\nsan c00 0\nrun m01 rc=0 %s\nsan m01 0\n' "$G4D1" "$G4D2" > "$G4CAN/run.lines"
cp "$T/sr.ok" "$G4CAN/sanrun.lines"
{
	echo list-begin; printf '%s\n' core_a mcu_a motion_a io_a misc_a; echo list-end
	for t in core mcu motion io misc; do echo "group $t rc=0 1 passed, 0 failed, 0 skipped"; done
} > "$G4CAN/unit.lines"
g4k() {
	(
		set -uo pipefail
		LOG=$T/g4klog GP=zz- DRY=0 BRANCH=0
		rm -rf "$LOG"; mkdir -p "$LOG"
		. host/tools/kc_gate/lib.sh
		. host/tools/kc_gate/g4.sh
		KC_CORPUS_N=${G4T_N:-$KC_CORPUS_N}
		KJOB=$1
		[ -z "${G4K_BRANCH:-}" ] || { BRANCH=1; g4_branch_name() { echo "$G4K_BRANCH"; }; }
		g4k_put() {
			cp "${G4CAN}/${1#zz-g4-}.lines" "$LOG/$1.lines"
			if [ "$1" = "zz-g4-$KJOB" ]; then echo 124; else echo 0; fi > "$LOG/$1.rc"
		}
		g4_nj() { g4k_put "$1"; }
		g4_jt() { g4k_put "$2"; }
		g4_bg() { g4_jt "$@"; }
		"$2"
	)
}
# g4kill <stage function> <killed job> <stage label> <pass line pattern of that job>
g4kill() {
	local out
	out=$(G4T_N=2 g4k "$2" "$1" 2>&1)
	[ "$(printf '%s\n' "$out" | grep -cxF "g4 $3 [FAIL: job zz-g4-$2 exit 124]")" -eq 1 ] || { printf '%s\n' "$out" >&2; die "g4 killed $1: not one FAIL line for job $2"; }
	if printf '%s\n' "$out" | grep -Eq -e "^$4.*\[ok\]"; then printf '%s\n' "$out" >&2; die "g4 killed $1: the killed job's [ok] line was printed"; fi
	pass
}
# the same stage with no job killed prints the pass line, so the canned output is good (the kill fixtures are not vacuous)
g4good() {
	local out
	out=$(G4T_N=2 g4k none "$1" 2>&1)
	printf '%s\n' "$out" | grep -Eq -e "^$2.*\[ok\]" || { printf '%s\n' "$out" >&2; die "g4 good $1: no line matching '$2 ... [ok]' over the canned output"; }
	printf '%s\n' "$out" | grep -q -e 'exit 124' && { printf '%s\n' "$out" >&2; die "g4 good $1: a job was reported killed"; }
	pass
}
g4kill stage_G4_inputs inputs inputs "g4 inputs:"
g4kill stage_G4_pi pi pi "g4 pi:"
g4kill stage_G4_unit unit unit "g4 unit"
g4kill stage_G4_build build build "g4 build musl"
g4kill stage_G4_build runbuild build "g4 build glibc"
g4kill stage_G4_sanitizers san san "g4 san unit:"
g4good stage_G4_inputs "g4 inputs: 2 scenarios"
g4good stage_G4_pi "g4 pi: 2 private homes built"
g4good stage_G4_unit "g4 unit total: 5 tests in five groups"
g4good stage_G4_build "g4 build musl: kc_p3_tests"
g4good stage_G4_build "g4 build glibc: kc_run"
g4good stage_G4_sanitizers "g4 san unit: 4 passed, 0 failed, 0 skipped"
g4kill stage_G4_run run run "g4 run"
g4kill stage_G4_sanitizers sanrun san "g4 san run"
g4good stage_G4_run "g4 run: inputs /shared/inputs"
g4good stage_G4_run "g4 run c00: objects=278 settings=233 events=701 k=1 startable=true"
g4good stage_G4_run "g4 run m01: objects=120"
g4good stage_G4_sanitizers "g4 san run c00"
g4good stage_G4_sanitizers "g4 san run m01"
# a run job with no inputs line is a FAIL (the stage never prints an inputs line it did not read)
mkdir -p "$T/g4can.noin"; cp "$G4CAN"/*.lines "$T/g4can.noin/"; sed 1d "$G4CAN/run.lines" > "$T/g4can.noin/run.lines"
out=$(G4CAN=$T/g4can.noin G4T_N=2 g4k none stage_G4_run 2>&1)
[ "$out" = "g4 run [FAIL: no inputs line]" ] || { printf '%s\n' "$out" >&2; die "g4 run: a missing inputs line did not fail"; }
pass
# under --branch both stages end in their partial notes before any job (s3-gate needs every track); the unit part of stage 9 still runs
out=$(G4K_BRANCH=s3-gate G4T_N=2 g4k none stage_G4_run 2>&1)
[ "$out" = "partial note: g4 run needs every track (cross-track stage not run on a branch) [ok]" ] || { printf '%s\n' "$out" >&2; die "g4 run: the branch note"; }
pass
out=$(G4K_BRANCH=s3-gate G4T_N=2 g4k none stage_G4_sanitizers 2>&1)
[ "$out" = "g4 san unit: 4 passed, 0 failed, 0 skipped [ok]
partial note: g4 san run needs every track (cross-track stage not run on a branch) [ok]" ] || { printf '%s\n' "$out" >&2; die "g4 san: the branch note after the unit part"; }
pass
# the run strings under --dry-run: single-quoted up to the paths, so the node expands $HOSTSRC and the laptop the paths; no single quote inside
dryrun() {
	(
		LOG=$T/g4dry GP=zz- DRY=1 BRANCH=0
		rm -rf "$LOG"; mkdir -p "$LOG"
		. host/tools/kc_gate/lib.sh
		. host/tools/kc_gate/g4.sh
		"$1"
	) 2>&1 | sed 's/--name \(zz-g4-[a-z]*\)-[0-9a-f]\{8\} /--name \1 /'
}
CLW=/shared/home/hpc/ratos-esp/kc
out=$(dryrun stage_G4_run)
[ "$out" = "+ JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000 host/tools/jogelab-test.sh --name zz-g4-run --target kc_run --run 'sh \$HOSTSRC/tools/kc_gate/g4_run.sh ./kc_run $CLW/work/zz-g4-out $CLW/work/zz-g4-pi/out/pi $CLW/inputs - all'" ] || { printf '%s\n' "$out" >&2; die "g4 run: the dry-run command"; }
pass
out=$(dryrun stage_G4_sanitizers | sed -n '/zz-g4-sanrun/p')
[ "$out" = "+ JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000 host/tools/jogelab-test.sh --name zz-g4-sanrun --target kc_run --run 'cmake -S \$HOSTSRC -B ../san -G Ninja -DKC_SANITIZE=ON >/dev/null && ninja -C ../san kc_run && echo \"asan-init kc_run \$(nm ../san/kc_run | grep -c __asan_init)\" && sh \$HOSTSRC/tools/kc_gate/g4_run.sh ../san/kc_run $CLW/work/zz-g4-sanout $CLW/work/zz-g4-pi/out/pi $CLW/inputs $CLW/work/zz-g4-out c00 m01'" ] || { printf '%s\n' "$out" >&2; die "g4 san run: the dry-run command"; }
pass
out=$(KC_INPUTS=/elsewhere/inputs dryrun stage_G4_run)
case $out in *" /elsewhere/inputs - all'") ;; *) printf '%s\n' "$out" >&2; die "g4 run: KC_INPUTS is not passed on" ;; esac
pass
# a bad name ends stage 3 before any group line; on a branch only the own group is judged and no total is printed
cp "$G4CAN/unit.lines" "$G4CAN/unit.lines.good"
sed 's/^motion_a$/motion_stepper_gear_ratio_default/' "$G4CAN/unit.lines.good" > "$T/unit.badname"
mkdir -p "$T/g4can.bad"; cp "$G4CAN"/*.lines "$T/g4can.bad/"; cp "$T/unit.badname" "$T/g4can.bad/unit.lines"
out=$(G4CAN=$T/g4can.bad G4T_N=2 g4k none stage_G4_unit 2>&1)
[ "$out" = "g4 unit names [FAIL: test motion_stepper_gear_ratio_default: io_ inside the name]" ] || { printf '%s\n' "$out" >&2; die "g4 unit: a bad name did not end the stage alone"; }
pass
out=$(G4K_BRANCH=s3-mcu G4T_N=2 g4k none stage_G4_unit 2>&1)
[ "$out" = "g4 unit mcu: 1 passed, 0 failed, 0 skipped [ok]" ] || { printf '%s\n' "$out" >&2; die "g4 unit: a branch run did not judge its own group alone"; }
pass

# G.3: stage 6 (compare): g4_judge_compare over canned job output (the numbers are invented, the shapes are those of contract 5.4 and amendment 7),
# the killed-job rule, the run string, and g4_compare.sh over a stub `python`.
G4CM_CAN=$'canary c00 self rc=0\ncanary c00 emut rc=1 tag=yes\ncanary c00 smut rc=1 tag=yes\ncanary m01 self rc=0\ncanary m01 emut rc=1 tag=yes\ncanary m01 smut rc=1 tag=yes'
G4CM_PASS="g4 compare canary: self-compare pass, E mutation rejected, settings mutation rejected [ok]"
G4CM_V2='kc_cmp: PASS channels=m,m2,e,k,cfg,obj classes=C cut=config'
G4CM_V1='kc_cmp: PASS channels=m,e,k,cfg,obj classes=C cut=config'
G4CM_C00B=$'kc_cmp m C   45/45 [ok]\nkc_cmp m2 C   2/2 [ok]\nkc_cmp e cut 701/701 [ok]\nkc_cmp k cut 1/1 [ok]\nkc_cmp cfg     233/233 [ok]\nkc_cmp obj     278/278 [ok]\n'"$G4CM_V2"
G4CM_C00M='m=45 m2=2 e=701 k=1 cfg=233 obj=278'
G4CM_C00L='m=45 m2=2'
G4CM_M01B=$'kc_cmp m C   21/21 [ok]\nkc_cmp m2 absent on both [ok]\nkc_cmp e cut 400/400 [ok]\nkc_cmp k cut 1/1 [ok]\nkc_cmp cfg     98/98 [ok]\nkc_cmp obj     36/36 [ok]\n'"$G4CM_V1"
G4CM_M01M='m=21 m2=0 e=400 k=1 cfg=98 obj=36'
G4CM_M01L='m=21 m2=-'
# g4cmblk <id> <kc_cmp lines> <rc> <meta fields> <lines fields> [<normalise rc, default 0>]: one scenario block of the job output
g4cmblk() { printf 'cmp-begin %s\n%s\ncmp rc=%s\ncmp-end %s\nnorm %s rc=%s\nmeta %s %s\nlines %s %s\n' "$1" "$2" "$3" "$1" "$1" "${6:-0}" "$1" "$4" "$1" "$5"; }
G4CM_C00=$(g4cmblk c00 "$G4CM_C00B" 0 "$G4CM_C00M" "$G4CM_C00L")
G4CM_M01=$(g4cmblk m01 "$G4CM_M01B" 0 "$G4CM_M01M" "$G4CM_M01L")
# g4cmw <what> <wanted output> <canary lines> <blocks...>: writes the job output file and checks g4_judge_compare over it (two scenarios)
g4cmw() {
	local what=$1 want=$2 can=$3
	shift 3
	{ printf '%s\n' "$can"; printf '%s\n' "$@"; } > "$T/cm.lines"
	G4T_N=2 g4w "compare $what" "$want" g4_judge_compare "$T/cm.lines"
}
# g4cmc <what> <fail text of c00 or ok> <c00 kc_cmp lines> <c00 rc> <c00 meta> <c00 lines>: c00 varies, m01 is good
g4cmc() {
	local what=$1 res=$2 body=$3 want fin
	want="$G4CM_PASS"$'\n'"$body"$'\n'"g4 compare c00 $res"$'\n'"$G4CM_M01B"$'\ng4 compare m01 [ok]'
	case $res in
		"[ok]") fin="g4 compare: 2 of 2 scenarios equal [ok]" ;;
		*) fin="g4 compare [FAIL: 1 of 2 scenarios equal]" ;;
	esac
	g4cmw "$what" "$want"$'\n'"$fin" "$G4CM_CAN" "$(g4cmblk c00 "$body" "$4" "$5" "$6" "${7:-0}")" "$G4CM_M01"
}
G4CM_GOODC00="$G4CM_C00B"
g4cmw "ok" "$G4CM_PASS
$G4CM_C00B
g4 compare c00 [ok]
$G4CM_M01B
g4 compare m01 [ok]
g4 compare: 2 of 2 scenarios equal [ok]" "$G4CM_CAN" "$G4CM_C00" "$G4CM_M01"
# the canary is judged first, and a failing canary is the only line
g4cmw "canary E mutation passes" "g4 compare canary [FAIL: E mutation]" "${G4CM_CAN/canary c00 emut rc=1 tag=yes/canary c00 emut rc=0 tag=no}" "$G4CM_C00" "$G4CM_M01"
g4cmw "canary settings mutation passes" "g4 compare canary [FAIL: settings mutation]" "${G4CM_CAN/canary m01 smut rc=1 tag=yes/canary m01 smut rc=0 tag=no}" "$G4CM_C00" "$G4CM_M01"
g4cmw "canary self-compare fails" "g4 compare canary [FAIL: self-compare]" "${G4CM_CAN/canary c00 self rc=0/canary c00 self rc=1}" "$G4CM_C00" "$G4CM_M01"
g4cmw "canary rejected for another tag" "g4 compare canary [FAIL: E mutation]" "${G4CM_CAN/canary m01 emut rc=1 tag=yes/canary m01 emut rc=1 tag=no}" "$G4CM_C00" "$G4CM_M01"
g4cmw "canary exit 4 on the mutation" "g4 compare canary [FAIL: settings mutation]" "${G4CM_CAN/canary c00 smut rc=1 tag=yes/canary c00 smut rc=4 tag=no}" "$G4CM_C00" "$G4CM_M01"
g4cmw "canary of the second id" "g4 compare canary [FAIL: E mutation]" "${G4CM_CAN/canary m01 emut rc=1 tag=yes/canary m01 emut rc=0 tag=no}" "$G4CM_C00" "$G4CM_M01"
g4cmw "canary self and mutation both fail" "g4 compare canary [FAIL: self-compare]" "${G4CM_CAN/canary m01 self rc=0/canary m01 self rc=3}"$'\ncanary c00 emut rc=0 tag=no' "$G4CM_C00" "$G4CM_M01"
g4cmw "canary lines missing" "g4 compare canary [FAIL: self-compare]" "" "$G4CM_C00" "$G4CM_M01"
g4cmw "canary one id missing" "g4 compare canary [FAIL: self-compare]" $'canary c00 self rc=0\ncanary c00 emut rc=1 tag=yes\ncanary c00 smut rc=1 tag=yes' "$G4CM_C00" "$G4CM_M01"
# the verdict text
g4cmc "verdict without cfg" "[FAIL: c00 pass line is kc_cmp: PASS channels=m,m2,e,k,obj classes=C cut=config]" "${G4CM_C00B/channels=m,m2,e,k,cfg,obj/channels=m,m2,e,k,obj}" 0 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "one-MCU verdict for c00" "[FAIL: c00 pass line is kc_cmp: PASS channels=m,e,k,cfg,obj classes=C cut=config]" "${G4CM_C00B/"$G4CM_V2"/$G4CM_V1}" 0 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "verdict without the cut" "[FAIL: c00 pass line is kc_cmp: PASS channels=m,m2,e,k,cfg,obj classes=C]" "${G4CM_C00B/ cut=config/}" 0 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "no verdict line" "[FAIL: c00 pass line is (none)]" "${G4CM_C00B%$'\n'*}" 0 "$G4CM_C00M" "$G4CM_C00L"
g4cmw "two-MCU verdict for m01" "$G4CM_PASS
$G4CM_C00B
g4 compare c00 [ok]
${G4CM_M01B/"$G4CM_V1"/$G4CM_V2}
g4 compare m01 [FAIL: m01 pass line is $G4CM_V2]
g4 compare [FAIL: 1 of 2 scenarios equal]" "$G4CM_CAN" "$G4CM_C00" "$(g4cmblk m01 "${G4CM_M01B/"$G4CM_V1"/$G4CM_V2}" 0 "$G4CM_M01M" "$G4CM_M01L")"
# the counts against kc_run
g4cmc "cfg count" "[FAIL: c00 cfg count 232, kc_run 233]" "${G4CM_C00B/233\/233/232/232}" 0 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "obj count" "[FAIL: c00 obj count 277, kc_run 278]" "${G4CM_C00B/278\/278/277/277}" 0 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "e count" "[FAIL: c00 e count 700, kc_run 701]" "${G4CM_C00B/701\/701/700/700}" 0 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "k count" "[FAIL: c00 k count 2, kc_run 1]" "${G4CM_C00B/ 1\/1 / 2/2 }" 0 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "obj n=0" "[FAIL: c00 obj n=0]" "${G4CM_C00B/278\/278/0/0}" 0 "${G4CM_C00M/obj=278/obj=0}" "$G4CM_C00L"
g4cmc "obj n=0 whatever kc_run says" "[FAIL: c00 obj n=0]" "${G4CM_C00B/278\/278/0/0}" 0 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "m n=0" "[FAIL: c00 m n=0]" "${G4CM_C00B/45\/45/0/0}" 0 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "m2 n=0" "[FAIL: c00 m2 n=0]" "${G4CM_C00B/ 2\/2 / 0/0 }" 0 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "a channel line is missing" "[FAIL: c00 cfg n=0]" "$(printf '%s\n' "$G4CM_C00B" | grep -v '^kc_cmp cfg')" 0 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "meta without counts" "[FAIL: c00 no kc_run counts in meta.json]" "$G4CM_C00B" 0 "" "$G4CM_C00L"
g4cmc "meta without one count" "[FAIL: c00 no kc_run counts in meta.json]" "$G4CM_C00B" 0 "m=45 m2=2 e=701 k=1 obj=278" "$G4CM_C00L"
g4cmc "m.jsonl lines" "[FAIL: c00 m.jsonl has 46 lines, class C has 45]" "$G4CM_C00B" 0 "$G4CM_C00M" "m=46 m2=2"
g4cmc "m2.jsonl lines" "[FAIL: c00 m2.jsonl has 3 lines, class C has 2]" "$G4CM_C00B" 0 "$G4CM_C00M" "m=45 m2=3"
g4cmc "m2.jsonl absent" "[FAIL: c00 m2.jsonl has 0 lines, class C has 2]" "$G4CM_C00B" 0 "$G4CM_C00M" "m=45 m2=-"
g4cmc "no lines line" "[FAIL: c00 m.jsonl has 0 lines, class C has 45]" "$G4CM_C00B" 0 "$G4CM_C00M" ""
g4cmc "counts before line counts" "[FAIL: c00 cfg count 232, kc_run 233]" "${G4CM_C00B/233\/233/232/232}" 0 "$G4CM_C00M" "m=46 m2=2"
# the exit status and the tag come first
g4cmc "E events" "[FAIL: E events]" $'kc_cmp m C   45/45 [ok]\nkc_cmp e cut FAIL at line 3: ref `a` got `b` [FAIL: E events]\nkc_cmp: FAIL' 1 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "K text" "[FAIL: K text]" $'kc_cmp e cut 701/701 [ok]\nkc_cmp k cut FAIL at line 0: ref `a` got `b` [FAIL: K text]' 1 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "CFG settings" "[FAIL: CFG settings]" $'kc_cmp cfg FAIL at line 7: ref `x` got `y` [FAIL: CFG settings]' 1 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "OBJ objects" "[FAIL: OBJ objects]" $'kc_cmp obj FAIL at line 7: ref `x` got `y` [FAIL: OBJ objects]' 1 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "the first failing tag" "[FAIL: E events]" $'kc_cmp e cut FAIL at line 3: ref `a 1/2` got `b` [FAIL: E events]\nkc_cmp cfg FAIL at line 7: ref `x` got `y` [FAIL: CFG settings]' 1 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "tag before the verdict text" "[FAIL: E events]" $'kc_cmp e cut FAIL at line 3: ref `a` got `b` [FAIL: E events]' 1 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "exit 4" "[FAIL: kc_cmp exit 4]" "kc_cmp: malformed input: got e.jsonl has no config_end row" 4 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "exit 3" "[FAIL: kc_cmp exit 3]" "kc_cmp: STALE reference ref/c00/e.jsonl" 3 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "exit 2" "[FAIL: kc_cmp exit 2]" "kc_cmp: --cut config does not apply to channel s or t" 2 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "exit 1 without a tag" "[FAIL: kc_cmp exit 1]" "kc_cmp: FAIL" 1 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "exit 4 before the tag" "[FAIL: kc_cmp exit 4]" $'kc_cmp e cut FAIL at line 3: ref `a` got `b` [FAIL: E events]' 4 "$G4CM_C00M" "$G4CM_C00L"
g4cmc "no exit status" "[FAIL: kc_cmp exit unknown]" "$G4CM_C00B" "" "$G4CM_C00M" "$G4CM_C00L"
g4cmc "exit 0 with a failing line" "[FAIL: OBJ objects]" "$G4CM_C00B"$'\nkc_cmp obj FAIL at line 7: ref `x` got `y` [FAIL: OBJ objects]' 0 "$G4CM_C00M" "$G4CM_C00L"
# the exit status of kc_cmp normalise (G.5 review carry-over): judged right after the kc_cmp lines, before the compare exit status and tag, and a
# missing norm line is an unknown exit
g4cmc "normalise exit 2" "[FAIL: c00 normalise exit 2]" "$G4CM_C00B" 0 "$G4CM_C00M" "$G4CM_C00L" 2
g4cmc "normalise exit 1 before the compare tag" "[FAIL: c00 normalise exit 1]" $'kc_cmp e cut FAIL at line 3: ref `a` got `b` [FAIL: E events]' 1 "$G4CM_C00M" "$G4CM_C00L" 1
g4cmc "normalise exit 7 before the compare exit" "[FAIL: c00 normalise exit 7]" "kc_cmp: malformed input: got e.jsonl has no config_end row" 4 "$G4CM_C00M" "$G4CM_C00L" 7
g4cmw "normalise no norm line" "$G4CM_PASS
$G4CM_C00B
g4 compare c00 [FAIL: c00 normalise exit unknown: no norm line]
$G4CM_M01B
g4 compare m01 [ok]
g4 compare [FAIL: 1 of 2 scenarios equal]" "$G4CM_CAN" "$(g4cmblk c00 "$G4CM_C00B" 0 "$G4CM_C00M" "$G4CM_C00L" | grep -v '^norm ')" "$G4CM_M01"
# a scenario with no kc_run output, a scenario missing from the job output, an id that is neither one-MCU nor two-MCU
g4cmw "no kc_run output" "$G4CM_PASS
g4 compare c00 [FAIL: no kc_run output for c00]
$G4CM_M01B
g4 compare m01 [ok]
g4 compare [FAIL: 1 of 2 scenarios equal]" "$G4CM_CAN" "cmp-missing c00" "$G4CM_M01"
g4cmw "one id short" "$G4CM_PASS
$G4CM_C00B
g4 compare c00 [ok]
g4 compare [FAIL: 1 of 2 scenarios equal]" "$G4CM_CAN" "$G4CM_C00"
g4cmw "two ids fail" "$G4CM_PASS
g4 compare c00 [FAIL: no kc_run output for c00]
g4 compare m01 [FAIL: no kc_run output for m01]
g4 compare [FAIL: 0 of 2 scenarios equal]" "$G4CM_CAN" $'cmp-missing c00\ncmp-missing m01'
g4cmw "an id that is neither" "$G4CM_PASS
$G4CM_C00B
g4 compare c00 [ok]
${G4CM_M01B}
g4 compare x99 [FAIL: x99 is neither a one-MCU (m, h or p ids) nor a two-MCU (c00-c04, w1*) scenario]
g4 compare [FAIL: 1 of 2 scenarios equal]" "$G4CM_CAN" "$G4CM_C00" "$(g4cmblk x99 "$G4CM_M01B" 0 "$G4CM_M01M" "$G4CM_M01L")"
# an h and a p id are one-MCU scenarios (plan 3 T0.8): they pass with the one-MCU verdict
for i in h01 p01; do
	printf '%s\n%s\n' "$G4CM_CAN" "$(g4cmblk "$i" "$G4CM_M01B" 0 "$G4CM_M01M" "$G4CM_M01L")" > "$T/cm.$i"
	G4T_N=1 g4w "compare $i" "$G4CM_PASS
$G4CM_M01B
g4 compare $i [ok]
g4 compare: 1 of 1 scenarios equal [ok]" g4_judge_compare "$T/cm.$i"
done
# an id with a dot, and the variants of w1 (two MCUs)
printf '%s\n%s\n' "$G4CM_CAN" "$(g4cmblk w1_gap0.02 "$G4CM_C00B" 0 "$G4CM_C00M" "$G4CM_C00L")" > "$T/cm.dot"
G4T_N=1 g4w "compare an id with a dot" "$G4CM_PASS
$G4CM_C00B
g4 compare w1_gap0.02 [ok]
g4 compare: 1 of 1 scenarios equal [ok]" g4_judge_compare "$T/cm.dot"
printf '%s\n%s\n' "$G4CM_CAN" "$(g4cmblk w1 "$G4CM_C00B" 0 "$G4CM_C00M" "$G4CM_C00L")" > "$T/cm.w1"
G4T_N=1 g4w "compare w1" "$G4CM_PASS
$G4CM_C00B
g4 compare w1 [ok]
g4 compare: 1 of 1 scenarios equal [ok]" g4_judge_compare "$T/cm.w1"
# the one-MCU and two-MCU classes of contract 8.2 row 6 (plan 3 8.5): 12 and 62 of the 74 ids
mc=0; tc=0; oc=0
for i in c00 c01 c02 c03 c04 w1 w1_cost2 w1_gap0.02 w1_gap0.5 w1_gap2.0 w1_r2f0.5 w1_r2f2.5 \
	m01 m02 m03 m04 m05 m06 m07 m08 m09 m10 m11 m12 m13 m14 m15 m16 m17 m18 m19 m20 \
	m21 m22 m23 m24 m25 m26 m27 m28 m29 m30 m31 m32 m33 m34 m35 m36 m37 m38 m39 m40 \
	h01 h02 h03 h04 h05 h06 h07 h08 h09 h10 p01 p02 p03 p04 p05 p06 p07 p08 p09 p10 p11 p12; do
	g4_t g4_cmp_two "$i"; r=$?
	case $r in 0) tc=$((tc + 1)) ;; 1) oc=$((oc + 1)) ;; *) mc=$((mc + 1)) ;; esac
done
[ "$tc $oc $mc" = "12 62 0" ] || die "g4 compare: ids with two MCUs, one MCU and neither are '$tc $oc $mc', want '12 62 0'"
pass
for i in c05 m1 m001 x w2 w h1 p001 h00x; do
	g4_t g4_cmp_two "$i"; [ $? -eq 2 ] || die "g4 compare: id $i is neither one-MCU nor two-MCU"
done
pass
# the stage: the killed-job rule, the good run, the branch note, the run string
{ printf '%s\n' "$G4CM_CAN" "$G4CM_C00" "$G4CM_M01"; } > "$G4CAN/compare.lines"
g4kill stage_G4_compare compare compare "g4 compare"
g4good stage_G4_compare "g4 compare: 2 of 2 scenarios equal"
g4good stage_G4_compare "g4 compare canary: self-compare pass"
g4good stage_G4_compare "g4 compare c00"
out=$(G4T_N=2 g4k none stage_G4_compare 2>&1)
[ "$(printf '%s\n' "$out" | tail -n 1)" = "g4 compare: 2 of 2 scenarios equal [ok]" ] || { printf '%s\n' "$out" >&2; die "g4 compare: the stage over good canned output"; }
pass
out=$(G4K_BRANCH=s3-gate G4T_N=2 g4k none stage_G4_compare 2>&1)
[ "$out" = "partial note: g4 compare needs every track (cross-track stage not run on a branch) [ok]" ] || { printf '%s\n' "$out" >&2; die "g4 compare: the branch note"; }
pass
out=$(dryrun stage_G4_compare)
[ "$out" = "+ bash host/tools/kc_ref/kc_noble.sh --name zz-g4-compare --cpus 4 --time 20 --sync host/tools/kc_gate -- sh host/tools/kc_gate/g4_compare.sh $CLW/work/zz-g4-out" ] || { printf '%s\n' "$out" >&2; die "g4 compare: the dry-run command"; }
pass
out=$(KC_INPUTS=/elsewhere/inputs dryrun stage_G4_compare)
case $out in *" $CLW/work/zz-g4-out") ;; *) printf '%s\n' "$out" >&2; die "g4 compare: the out root is not the run output" ;; esac
pass
out=$( (LOG=$T/g4log GP=zz- DRY=0 BRANCH=0; . host/tools/kc_gate/lib.sh; . host/tools/kc_gate/g4.sh; g4_paths; echo "$G4_GOT") )
[ "$out" = "$CLW/work/zz-g4-compare/out/got" ] || die "g4 compare: G4_GOT is '$out'"
pass

# g4_compare.sh over a stub `python` (a POSIX sh script that stands in for kc_scn.py list, kc_cmp.py normalise and kc_cmp.py compare; no cluster, no
# compiler, no real python): the canary copies and mutations, the missing output, the meta counts, the copy that is normalised once, the lines lines
mkdir -p "$T/cs/bin" "$T/cs/w/host/test/kc/scenarios/c" "$T/cs/w/host/test/kc/ref/c00" "$T/cs/w/host/test/kc/ref/m01"
cat > "$T/cs/bin/python" <<'STUB'
#!/bin/sh
# the stub: python <script> <subcommand> ...
script=$1; sub=$2; shift 2
case $script in
	*kc_scn.py) cat "$STUB_IDS" ;;
	*kc_cmp.py)
		case $sub in
			normalise)
				while [ $# -gt 0 ]; do case $1 in --dir) d=$2 ;; esac; shift; done
				echo normalised >> "$d/norm.count"
				exit ${STUB_NORM_RC:-0}
				;;
			compare)
				gate=; while [ $# -gt 0 ]; do case $1 in --ref) r=$2 ;; --got) g=$2 ;; --gate) gate=$2 ;; esac; shift; done
				[ "$gate" = G4 ] || { echo "stub: kc_cmp compare without --gate G4"; exit 7; }
				echo "stub compare $r $g"
				if ! cmp -s "$r/e.jsonl" "$g/e.jsonl"; then echo "kc_cmp e cut FAIL at line 0: ref \`a\` got \`b\` [FAIL: E events]"; exit 1; fi
				if ! cmp -s "$r/settings.jsonl" "$g/settings.jsonl"; then echo "kc_cmp cfg FAIL at line 0: ref \`a\` got \`b\` [FAIL: CFG settings]"; exit 1; fi
				echo "kc_cmp: PASS"
				exit ${STUB_CMP_RC:-0}
				;;
		esac
		;;
esac
STUB
for id in c00 m01; do
	d=$T/cs/w/host/test/kc/ref/$id
	printf '{"i":0,"ev":"timer"}\n{"i":1,"ev":"config_end","k":1}\n' > "$d/e.jsonl"
	printf '{"i":0,"sec":"mcu","opt":"serial"}\n{"i":1,"sec":"mcu","opt":"baud"}\n' > "$d/settings.jsonl"
	printf '{"i":0,"name":"gcode"}\n' > "$d/objects.jsonl"
	printf 'k0\n' > "$d/k.jsonl"
	printf 'm0\nm1\nm2\n' > "$d/m.jsonl"
	echo '{"scenario":"x"}' > "$d/meta.json"
done
printf 'r2a\nr2b\n' > "$T/cs/w/host/test/kc/ref/c00/m2.jsonl"
printf 'c00\nm01\nm02\n' > "$T/cs/ids"
mkdir -p "$T/cs/out/c00" "$T/cs/out/m01" "$T/cs/kcw" "$T/cs/in/dict"
printf 'm0\nm1\n' > "$T/cs/out/c00/m.jsonl"; printf 'a\nb\nc\n' > "$T/cs/out/c00/m2.jsonl"
printf '{"scenario":"c00","mode":"core","end":"config_done","startable":true,"n":{"m":45,"m2":2,"e":701,"k":1,"cfg":233,"obj":278}}\n' > "$T/cs/out/c00/meta.json"
printf 'm0\n' > "$T/cs/out/m01/m.jsonl"
for id in c00 m01; do cp "$T/cs/w/host/test/kc/ref/$id/e.jsonl" "$T/cs/w/host/test/kc/ref/$id/settings.jsonl" "$T/cs/out/$id/"; done
printf '{"scenario":"m01","mode":"core","end":"config_done","startable":true,"n":{"m":21,"m2":0,"e":400,"k":1,"cfg":98,"obj":36}}\n' > "$T/cs/out/m01/meta.json"
cs_run() {  # <env assignments...>: g4_compare.sh from the fake worktree root, the stub python first on the PATH
	(cd "$T/cs/w" && env PATH="$T/cs/bin:$PATH" KC_WORK="$T/cs/kcw" KC_INPUTS="$T/cs/in" STUB_IDS="$T/cs/ids" "$@" sh "$ROOT/host/tools/kc_gate/g4_compare.sh" "$T/cs/out")
}
chmod +x "$T/cs/bin/python"
[ "$(cd "$T/cs/w" && env PATH="$T/cs/bin:$PATH" sh -c "command -v python")" = "$T/cs/bin/python" ] || die "g4_compare.sh: the stub python is not first on the PATH"
got=$(cs_run STUB_X=1 2>&1); rc=$?
[ "$rc" -eq 0 ] || { printf '%s\n' "$got" >&2; die "g4_compare.sh: exit status $rc"; }
want="canary c00 self rc=0
canary c00 emut rc=1 tag=yes
canary c00 smut rc=1 tag=yes
canary m01 self rc=0
canary m01 emut rc=1 tag=yes
canary m01 smut rc=1 tag=yes
cmp-begin c00
stub compare host/test/kc/ref/c00 $T/cs/kcw/out/got/c00
kc_cmp: PASS
cmp rc=0
cmp-end c00
norm c00 rc=0
meta c00 m=45 m2=2 e=701 k=1 cfg=233 obj=278
lines c00 m=2 m2=3
cmp-begin m01
stub compare host/test/kc/ref/m01 $T/cs/kcw/out/got/m01
kc_cmp: PASS
cmp rc=0
cmp-end m01
norm m01 rc=0
meta m01 m=21 m2=0 e=400 k=1 cfg=98 obj=36
lines m01 m=1 m2=-
cmp-missing m02"
[ "$got" = "$want" ] || { printf '%s\n' "$got" >&2; die "g4_compare.sh: the labelled lines"; }
pass
# the canary copies carry the mutation and nothing else, and the references are untouched
[ "$(sed -n 1p "$T/cs/kcw/canary/m01/e.jsonl")" = '{"i":0,"ev":"timer"}' ] || die "g4_compare.sh: the last canary copy (settings mutation) has a changed E row"
[ "$(sed -n 1p "$T/cs/kcw/canary/m01/settings.jsonl")" = '{"i":0,"sec":"mcu","opt":"zserial"}' ] || die "g4_compare.sh: the settings mutation of the last canary copy"
[ "$(sed -n 1p "$T/cs/w/host/test/kc/ref/c00/e.jsonl")" = '{"i":0,"ev":"timer"}' ] || die "g4_compare.sh: a reference was changed"
[ ! -e "$T/cs/kcw/canary/m01/m2.jsonl" ] && [ -f "$T/cs/kcw/canary/m01/meta.json" ] && [ -f "$T/cs/kcw/canary/m01/objects.jsonl" ] || die "g4_compare.sh: the canary copy of m01 has the wrong files"
pass
# the got copies are normalised once, a rerun starts from a clean copy, and the kc_run directory is never normalised
cs_run STUB_X=1 > /dev/null 2>&1
[ "$(wc -l < "$T/cs/kcw/out/got/c00/norm.count" | tr -d ' ')" = 1 ] || die "g4_compare.sh: a rerun normalised the got copy twice"
[ ! -e "$T/cs/out/c00/norm.count" ] || die "g4_compare.sh: the kc_run directory was normalised in place"
[ ! -e "$T/cs/kcw/out/got/m02" ] || die "g4_compare.sh: a got copy exists for an id without output"
pass
got=$(cs_run STUB_CMP_RC=4 2>&1 | grep -c '^cmp rc=4$')
[ "$got" = 2 ] || die "g4_compare.sh: the exit status of kc_cmp compare is not reported"
pass
# the exit status of kc_cmp normalise is reported per scenario (G.5 review carry-over), and the compare still runs after a failed normalise
got=$(cs_run STUB_NORM_RC=3 2>&1)
[ "$(printf '%s\n' "$got" | grep -c '^norm .* rc=3$')" = 2 ] && [ "$(printf '%s\n' "$got" | grep -c '^cmp rc=0$')" = 2 ] || { printf '%s\n' "$got" >&2; die "g4_compare.sh: the exit status of kc_cmp normalise is not reported"; }
[ "$(printf '%s\n' "$got" | grep '^norm ' | paste -sd' ')" = "norm c00 rc=3 norm m01 rc=3" ] || die "g4_compare.sh: the norm lines are not one per scenario with output"
pass
# a mutation that does not change anything is reported as tag=no (the canary is not vacuous)
printf '{"i":0,"ev":3}\n{"i":1,"ev":"config_end","k":1}\n' > "$T/cs/w/host/test/kc/ref/m01/e.jsonl"
got=$(cs_run STUB_X=1 2>&1 | grep '^canary m01 emut')
[ "$got" = "canary m01 emut rc=0 tag=no" ] || die "g4_compare.sh: an inert E mutation is '$got'"
pass

# GS-1: every kc_cmp compare of g4_compare.sh passes --gate G4 (the allow-list expiry is enforced at G4); the stub refuses a call without it (exit 7), so a copy of
# the script with the flag stripped must show the refusal in all eight calls (six canary runs, two scenarios), and the real script passes the flag twice
sed 's/ --gate G4//' host/tools/kc_gate/g4_compare.sh > "$T/cs/g4c_noflag.sh"
got=$(cd "$T/cs/w" && env PATH="$T/cs/bin:$PATH" KC_WORK="$T/cs/kcw" KC_INPUTS="$T/cs/in" STUB_IDS="$T/cs/ids" sh "$T/cs/g4c_noflag.sh" "$T/cs/out" 2>&1)
[ "$(printf '%s\n' "$got" | grep -c '^stub: kc_cmp compare without --gate G4$')" = 2 ] && [ "$(printf '%s\n' "$got" | grep -c ' rc=7')" = 8 ] || { printf '%s\n' "$got" >&2; die "g4_compare.sh without --gate G4 is not refused by the stub"; }
[ "$(grep -c -e '--gate G4' host/tools/kc_gate/g4_compare.sh)" -ge 2 ] || die "g4_compare.sh: the script does not pass --gate G4 in both compare calls"
pass

# GS-4: g4_pi.sh over a stub `python` (kc_ref.py --scenario F --pi-only --inputs D) and a stub `cp` (the script copies /home/pi, which no test may touch): the rc
# line per scenario, rc=1 when the "private home built for <id>" line is missing or the copy fails, the pidetail lines (the last three log lines), the cleared out dir
mkdir -p "$T/pw/bin" "$T/pw/w/host/test/kc/scenarios/a" "$T/pw/w/host/test/kc/scenarios/b" "$T/pw/kcw/out/pi/zz" "$T/pw/in"
for id in c00 m01 w1x; do printf '{"id":"%s"}\n' "$id" > "$T/pw/w/host/test/kc/scenarios/$([ "$id" = c00 ] && echo a || echo b)/$id.json"; done
cat > "$T/pw/bin/python" <<'STUB'
#!/bin/sh
# python host/tools/kc_ref/kc_ref.py --scenario F --pi-only --inputs D: STUB_PI_NOLINE=<id> leaves out the success line, STUB_PI_RC=<id>:<n> exits n for that id
while [ $# -gt 0 ]; do case $1 in --scenario) f=$2 ;; esac; shift; done
id=$(basename "$f" .json)
echo "stub ref start $id"; echo "stub ref line 2"; echo "stub ref line 3"
[ "${STUB_PI_NOLINE:-}" = "$id" ] || echo "kc_ref: private home built for $id"
echo "stub ref last"
case ${STUB_PI_RC:-} in "$id":*) exit "${STUB_PI_RC#*:}" ;; esac
exit 0
STUB
cat > "$T/pw/bin/cp" <<'STUB'
#!/bin/sh
# the copy of /home/pi: logs its arguments, fails for the target of STUB_CP_FAIL=<id>
echo "cp $*" >> "$KC_WORK/cp.log"
case $* in *"/out/pi/${STUB_CP_FAIL:-no-such-id}") exit 1 ;; esac
exit 0
STUB
chmod +x "$T/pw/bin/python" "$T/pw/bin/cp"
pi_run() {  # <env assignments...>: g4_pi.sh from the fake worktree root
	(cd "$T/pw/w" && env PATH="$T/pw/bin:$PATH" KC_WORK="$T/pw/kcw" KC_INPUTS="$T/pw/in" "$@" sh "$ROOT/host/tools/kc_gate/g4_pi.sh" 2>&1; echo "exit=$?")
}
rm -f "$T/pw/kcw/cp.log"
got=$(pi_run STUB_X=1)
want="pi c00 rc=0
pi m01 rc=0
pi w1x rc=0
exit=0"
[ "$got" = "$want" ] || { printf '%s\n' "$got" >&2; die "g4_pi.sh: the plain run"; }
[ ! -e "$T/pw/kcw/out/pi/zz" ] || die "g4_pi.sh: the out dir was not cleared"
[ "$(cat "$T/pw/kcw/cp.log")" = "cp -a /home/pi $T/pw/kcw/out/pi/c00
cp -a /home/pi $T/pw/kcw/out/pi/m01
cp -a /home/pi $T/pw/kcw/out/pi/w1x" ] || die "g4_pi.sh: the copy of the private home is not 'cp -a /home/pi <out>/<id>'"
pass
got=$(pi_run STUB_PI_NOLINE=m01)
want="pi c00 rc=0
pi m01 rc=1
pidetail m01 stub ref line 2
pidetail m01 stub ref line 3
pidetail m01 stub ref last
pi w1x rc=0
exit=0"
[ "$got" = "$want" ] || { printf '%s\n' "$got" >&2; die "g4_pi.sh: a missing 'private home built' line is not rc=1 with its detail"; }
pass
got=$(pi_run STUB_CP_FAIL=m01)
want="pi c00 rc=0
pi m01 rc=1
pidetail m01 stub ref line 3
pidetail m01 kc_ref: private home built for m01
pidetail m01 stub ref last
pi w1x rc=0
exit=0"
[ "$got" = "$want" ] || { printf '%s\n' "$got" >&2; die "g4_pi.sh: a failed cp -a is not rc=1"; }
pass
got=$(pi_run STUB_PI_RC=w1x:3)
want="pi c00 rc=0
pi m01 rc=0
pi w1x rc=3
pidetail w1x stub ref line 3
pidetail w1x kc_ref: private home built for w1x
pidetail w1x stub ref last
exit=0"
[ "$got" = "$want" ] || { printf '%s\n' "$got" >&2; die "g4_pi.sh: the exit status of kc_ref.py is not reported"; }
pass

# GS-4: g4_inputs.sh over a stub `python` (kc_scn.py list, kc_cmp.py manifest --check) and a fake reference tree: the three labelled sections in order, the manifest
# exit status line, and one "missing <id> <file>" line per absent settings.jsonl or objects.jsonl
mkdir -p "$T/ip/bin" "$T/ip/w/host/test/kc/ref/c00" "$T/ip/w/host/test/kc/ref/m01" "$T/ip/w/host/test/kc/ref/w1x" "$T/ip/kcw" "$T/ip/in"
printf 'c00\nm01\nw1x\n' > "$T/ip/ids"
for f in settings.jsonl objects.jsonl; do : > "$T/ip/w/host/test/kc/ref/c00/$f"; done
: > "$T/ip/w/host/test/kc/ref/m01/settings.jsonl"
cat > "$T/ip/bin/python" <<'STUB'
#!/bin/sh
script=$1; sub=$2
case $script in
	*kc_scn.py) cat "$STUB_IDS" ;;
	*kc_cmp.py) [ "$sub" = manifest ] && { echo "$STUB_MANIFEST_LINE"; exit "${STUB_MANIFEST_RC:-0}"; } ;;
esac
STUB
chmod +x "$T/ip/bin/python"
in_run() {  # <env assignments...>: g4_inputs.sh from the fake worktree root
	(cd "$T/ip/w" && env PATH="$T/ip/bin:$PATH" KC_WORK="$T/ip/kcw" KC_INPUTS="$T/ip/in" STUB_IDS="$T/ip/ids" "$@" sh "$ROOT/host/tools/kc_gate/g4_inputs.sh" 2>&1; echo "exit=$?")
}
got=$(in_run STUB_MANIFEST_LINE="manifest: ok (3 files)")
want="ids-begin
c00
m01
w1x
ids-end
manifest-begin
manifest: ok (3 files)
manifest rc=0
manifest-end
refs-begin
missing m01 objects.jsonl
missing w1x settings.jsonl
missing w1x objects.jsonl
refs-end
exit=0"
[ "$got" = "$want" ] || { printf '%s\n' "$got" >&2; die "g4_inputs.sh: the sections and the missing lines"; }
[ "$(cat "$T/ip/kcw/g4.ids")" = "$(cat "$T/ip/ids")" ] || die "g4_inputs.sh: the id list is not kept in \$KC_WORK/g4.ids"
pass
got=$(in_run STUB_MANIFEST_LINE="STALE host/x" STUB_MANIFEST_RC=1 | sed -n '/^manifest-begin$/,/^manifest-end$/p')
want="manifest-begin
STALE host/x
manifest rc=1
manifest-end"
[ "$got" = "$want" ] || { printf '%s\n' "$got" >&2; die "g4_inputs.sh: the manifest exit status is not in the lines"; }
pass

# G.4: stage 7 (labels) and stage 8 (thermistor): g4_judge_labels, g4_judge_therm, the stages over canned job output, the run strings, and g4_therm.sh
# over invented files. The label and counts shapes are those of contract 5.5 and 8.2.
printf 'label <anon>\nlabel GCodeMove.cmd_G1\nlabel MCU._connect\nlabels: 3 distinct\n' > "$T/lb.ref"
printf 'label GCodeMove.cmd_G1\nlabel <anon>\n' > "$T/lb.two"
printf 'label MCU._connect\nlabel Extra.x\nlabel GCodeMove.cmd_G1\nlabel <anon>\n' > "$T/lb.all"
g4w "labels one missing" "g4 labels [FAIL: 1 reference labels not in the table: label MCU._connect]" g4_judge_labels "$T/lb.ref" "$T/lb.two"
g4w "labels all present, unsorted, one extra" "g4 labels: 3 reference labels, all in the table [ok]" g4_judge_labels "$T/lb.ref" "$T/lb.all"
printf 'e.jsonl x\nlabels: 0 distinct\n' > "$T/lb.none"
g4w "labels no reference labels" "g4 labels [FAIL: no reference labels]" g4_judge_labels "$T/lb.none" "$T/lb.all"
g4w "labels an empty reference file" "g4 labels [FAIL: no reference labels]" g4_judge_labels /dev/null "$T/lb.all"
printf 'label g.a\nlabel f.a\nlabel e.a\nlabel d.a\nlabel c.a\nlabel b.a\nlabel a.a\nlabels: 7 distinct\n' > "$T/lb.seven"
printf 'label g.a\n' > "$T/lb.g"
g4w "labels six missing print the first five" "g4 labels [FAIL: 6 reference labels not in the table: label a.a; label b.a; label c.a; label d.a; label e.a]" g4_judge_labels "$T/lb.seven" "$T/lb.g"
g4w "labels the count is the whole difference" "g4 labels [FAIL: 7 reference labels not in the table: label a.a; label b.a; label c.a; label d.a; label e.a]" g4_judge_labels "$T/lb.seven" /dev/null
g4w "labels an absent table file" "g4 labels [FAIL: 3 reference labels not in the table: label <anon>; label GCodeMove.cmd_G1; label MCU._connect]" g4_judge_labels "$T/lb.ref" "$T/lb.absent"
# bytewise order on both sides (an uppercase label sorts before a lowercase one), duplicates count once, other lines of either file are ignored
printf 'label z.b\nlabel Z.a\nlabel a.c\nlabel Z.a\nlabels: 3 distinct\n' > "$T/lb.case.ref"
printf 'noise\nlabel a.c\nlabel z.b\nlabel Z.a\nlabels: 3 distinct\nlabelx y\n' > "$T/lb.case.tab"
g4w "labels bytewise order, duplicates, noise" "g4 labels: 3 reference labels, all in the table [ok]" g4_judge_labels "$T/lb.case.ref" "$T/lb.case.tab"
printf 'label A.b c\nlabel A.b\nlabels: 2 distinct\n' > "$T/lb.sp.ref"; printf 'label A.b\n' > "$T/lb.sp.tab"
g4w "labels a label with a space" "g4 labels [FAIL: 1 reference labels not in the table: label A.b c]" g4_judge_labels "$T/lb.sp.ref" "$T/lb.sp.tab"
printf 'label A.bc\nlabels: 1 distinct\n' > "$T/lb.pf.ref"
g4w "labels a prefix is not the label" "g4 labels [FAIL: 1 reference labels not in the table: label A.bc]" g4_judge_labels "$T/lb.pf.ref" "$T/lb.sp.tab"
# the "labels: <n> distinct" summary of kc_cmp labels against the label lines read (G.5 review carry-over): a mismatch either way or a missing
# summary is a FAIL, judged after the empty check and before the table comparison
printf 'label <anon>\nlabel GCodeMove.cmd_G1\nlabel MCU._connect\nlabels: 4 distinct\n' > "$T/lb.sum4"
g4w "labels the summary says more" "g4 labels [FAIL: labels summary says 4 distinct, 3 label lines read]" g4_judge_labels "$T/lb.sum4" "$T/lb.all"
printf 'label <anon>\nlabel GCodeMove.cmd_G1\nlabel MCU._connect\nlabels: 2 distinct\n' > "$T/lb.sum2"
g4w "labels the summary says fewer" "g4 labels [FAIL: labels summary says 2 distinct, 3 label lines read]" g4_judge_labels "$T/lb.sum2" "$T/lb.all"
printf 'label <anon>\nlabel GCodeMove.cmd_G1\nlabel MCU._connect\n' > "$T/lb.nosum"
g4w "labels no summary line" "g4 labels [FAIL: labels summary line missing, 3 label lines read]" g4_judge_labels "$T/lb.nosum" "$T/lb.all"
printf 'label <anon>\nlabel GCodeMove.cmd_G1\nlabel MCU._connect\nlabels: x distinct\n' > "$T/lb.sumx"
g4w "labels a non-numeric summary" "g4 labels [FAIL: labels summary line missing, 3 label lines read]" g4_judge_labels "$T/lb.sumx" "$T/lb.all"
g4w "labels the summary is judged before the table" "g4 labels [FAIL: labels summary says 4 distinct, 3 label lines read]" g4_judge_labels "$T/lb.sum4" "$T/lb.two"

printf 'therm heater_bed got=1 ref=1\ntherm extruder got=1 ref=1\ntherm bare1 got=1 ref=1\n' > "$T/tm.ok"
G4TM_OK="g4 thermistor heater_bed min_value=12005 max_value=32303 [ok]
g4 thermistor extruder min_value=652 max_value=32332 [ok]
g4 thermistor bare1 min_value=1290 max_value=32303 [ok]"
g4w "therm all three" "$G4TM_OK" g4_judge_therm "$T/tm.ok"
printf 'therm heater_bed got=1 ref=1\ntherm extruder got=0 ref=1\ntherm bare1 got=1 ref=1\n' > "$T/tm.got0"
g4w "therm got 0" "g4 thermistor heater_bed min_value=12005 max_value=32303 [ok]
g4 thermistor extruder [FAIL: thermistor extruder got holds 0 matching lines]
g4 thermistor bare1 min_value=1290 max_value=32303 [ok]" g4_judge_therm "$T/tm.got0"
printf 'therm heater_bed got=1 ref=1\ntherm extruder got=1 ref=1\ntherm bare1 got=1 ref=2\n' > "$T/tm.ref2"
g4w "therm reference 2" "g4 thermistor heater_bed min_value=12005 max_value=32303 [ok]
g4 thermistor extruder min_value=652 max_value=32332 [ok]
g4 thermistor bare1 [FAIL: thermistor bare1 reference holds 2 matching lines]" g4_judge_therm "$T/tm.ref2"
printf 'therm heater_bed got=2 ref=1\ntherm extruder got=1 ref=1\ntherm bare1 got=1 ref=1\n' > "$T/tm.got2"
g4w "therm got 2" "g4 thermistor heater_bed [FAIL: thermistor heater_bed got holds 2 matching lines]
g4 thermistor extruder min_value=652 max_value=32332 [ok]
g4 thermistor bare1 min_value=1290 max_value=32303 [ok]" g4_judge_therm "$T/tm.got2"
printf 'therm heater_bed got=1 ref=1\ntherm extruder got=1 ref=1\ntherm bare1 got=- ref=1\n' > "$T/tm.nofile"
g4w "therm got file missing" "g4 thermistor heater_bed min_value=12005 max_value=32303 [ok]
g4 thermistor extruder min_value=652 max_value=32332 [ok]
g4 thermistor bare1 [FAIL: thermistor bare1 got: no file (run stage 6 first)]" g4_judge_therm "$T/tm.nofile"
printf 'therm heater_bed got=1 ref=-\ntherm extruder got=1 ref=1\ntherm bare1 got=1 ref=1\n' > "$T/tm.noref"
g4w "therm reference file missing" "g4 thermistor heater_bed [FAIL: thermistor heater_bed reference: no file]
g4 thermistor extruder min_value=652 max_value=32332 [ok]
g4 thermistor bare1 min_value=1290 max_value=32303 [ok]" g4_judge_therm "$T/tm.noref"
printf 'therm heater_bed got=0 ref=0\ntherm extruder got=1 ref=1\ntherm bare1 got=1 ref=1\n' > "$T/tm.both0"
g4w "therm got is judged before the reference" "g4 thermistor heater_bed [FAIL: thermistor heater_bed got holds 0 matching lines]
g4 thermistor extruder min_value=652 max_value=32332 [ok]
g4 thermistor bare1 min_value=1290 max_value=32303 [ok]" g4_judge_therm "$T/tm.both0"
printf 'therm heater_bed got=1 ref=1\ntherm extruder got=1 ref=1\n' > "$T/tm.short"
g4w "therm a spec without a line" "g4 thermistor heater_bed min_value=12005 max_value=32303 [ok]
g4 thermistor extruder min_value=652 max_value=32332 [ok]
g4 thermistor bare1 [FAIL: thermistor bare1 has no result line]" g4_judge_therm "$T/tm.short"
g4w "therm an empty file" "g4 thermistor heater_bed [FAIL: thermistor heater_bed has no result line]
g4 thermistor extruder [FAIL: thermistor extruder has no result line]
g4 thermistor bare1 [FAIL: thermistor bare1 has no result line]" g4_judge_therm /dev/null
printf 'therm heater_bed got=x ref=1\ntherm extruder got=1 ref=1\ntherm bare1 got=1 ref=1\n' > "$T/tm.nan"
g4w "therm a non-numeric count" "g4 thermistor heater_bed [FAIL: thermistor heater_bed got holds x matching lines]
g4 thermistor extruder min_value=652 max_value=32332 [ok]
g4 thermistor bare1 min_value=1290 max_value=32303 [ok]" g4_judge_therm "$T/tm.nan"
# the table: name:id:oid:min:max of contract 7
[ "$(bash -c '. host/tools/kc_gate/lib.sh; . host/tools/kc_gate/g4.sh; echo "$G4_THERM"')" = "heater_bed:c00:18:12005:32303 extruder:c00:26:652:32332 bare1:m01:13:1290:32303" ] || die "g4 thermistor: G4_THERM is not the table of contract 8.2 row 8"
pass

# the stages: killed-job rule, good run, branch notes, run strings
G4CAN_MAIN=$G4CAN
cp "$T/lb.ref" "$G4CAN/labels.lines"
{ echo kc_run; cat "$T/lb.all"; } > "$G4CAN/runbuild.lines"
g4kill stage_G4_labels labels labels "g4 labels:"
g4kill stage_G4_labels runbuild labels "g4 labels:"
g4good stage_G4_labels "g4 labels: 3 reference labels, all in the table"
out=$(G4T_N=2 g4k none stage_G4_labels 2>&1)
[ "$out" = "g4 labels: 3 reference labels, all in the table [ok]" ] || { printf '%s\n' "$out" >&2; die "g4 labels: the stage over good canned output"; }
pass
# a reference label the table lacks fails the stage with the label named
mkdir -p "$T/g4can.lb"; cp "$G4CAN"/*.lines "$T/g4can.lb/"; cp "$T/lb.two" "$T/g4can.lb/runbuild.lines"
out=$(G4CAN=$T/g4can.lb G4T_N=2 g4k none stage_G4_labels 2>&1)
[ "$out" = "g4 labels [FAIL: 1 reference labels not in the table: label MCU._connect]" ] || { printf '%s\n' "$out" >&2; die "g4 labels: a missing label did not fail the stage"; }
pass
out=$(G4K_BRANCH=s3-gate G4T_N=2 g4k none stage_G4_labels 2>&1)
[ "$out" = "partial note: g4 labels needs every track (cross-track stage not run on a branch) [ok]" ] || { printf '%s\n' "$out" >&2; die "g4 labels: the branch note"; }
pass
out=$(dryrun stage_G4_labels)
[ "$out" = "+ bash host/tools/kc_ref/kc_noble.sh --name zz-g4-labels -- python host/tools/kc_cmp/kc_cmp.py labels --cut config --ref host/test/kc/ref/*
+ JOGELAB_NODE=jogelab-vm JOGELAB_CPUS=4 JOGELAB_MEM=3000 host/tools/jogelab-test.sh --name zz-g4-runbuild --target kc_run --run './kc_run --list-labels'" ] || { printf '%s\n' "$out" >&2; die "g4 labels: the dry-run commands"; }
pass

mkdir -p "$T/g4can.th"; cp "$G4CAN"/*.lines "$T/g4can.th/"
cp "$T/th.ok" "$T/g4can.th/unit.lines"
cp "$T/tm.ok" "$T/g4can.th/therm.lines"
G4CAN=$T/g4can.th
g4kill stage_G4_thermistor therm thermistor "g4 thermistor heater_bed"
g4kill stage_G4_thermistor unit thermistor "g4 thermistor unit:"
g4good stage_G4_thermistor "g4 thermistor unit: 4 passed, 0 failed, 0 skipped"
g4good stage_G4_thermistor "g4 thermistor heater_bed min_value=12005 max_value=32303"
g4good stage_G4_thermistor "g4 thermistor extruder min_value=652 max_value=32332"
g4good stage_G4_thermistor "g4 thermistor bare1 min_value=1290 max_value=32303"
out=$(G4T_N=2 g4k none stage_G4_thermistor 2>&1)
[ "$out" = "g4 thermistor unit: 4 passed, 0 failed, 0 skipped [ok]
$G4TM_OK" ] || { printf '%s\n' "$out" >&2; die "g4 thermistor: the stage over good canned output"; }
pass
# a failing unit part ends the stage before the greps; a failing grep line fails the stage
cp "$T/th.three" "$T/g4can.th/unit.lines"
out=$(G4T_N=2 g4k none stage_G4_thermistor 2>&1)
[ "$out" = "g4 thermistor [FAIL: thermistor unit: 3 passed, 0 failed, 0 skipped]" ] || { printf '%s\n' "$out" >&2; die "g4 thermistor: a failing unit part did not end the stage"; }
pass
cp "$T/th.ok" "$T/g4can.th/unit.lines"
cp "$T/tm.got0" "$T/g4can.th/therm.lines"
out=$(G4T_N=2 g4k none stage_G4_thermistor 2>&1)
[ "$out" = "g4 thermistor unit: 4 passed, 0 failed, 0 skipped [ok]
g4 thermistor heater_bed min_value=12005 max_value=32303 [ok]
g4 thermistor extruder [FAIL: thermistor extruder got holds 0 matching lines]
g4 thermistor bare1 min_value=1290 max_value=32303 [ok]" ] || { printf '%s\n' "$out" >&2; die "g4 thermistor: a failing grep line"; }
pass
cp "$T/tm.ok" "$T/g4can.th/therm.lines"
# on a branch: s3-gate needs every track and runs no unit part; s3-io runs the four tests, then the note
out=$(G4K_BRANCH=s3-gate G4T_N=2 g4k none stage_G4_thermistor 2>&1)
[ "$out" = "partial note: g4 thermistor needs every track (cross-track stage not run on a branch) [ok]" ] || { printf '%s\n' "$out" >&2; die "g4 thermistor: the s3-gate branch note"; }
pass
out=$(G4K_BRANCH=s3-io G4T_N=2 g4k none stage_G4_thermistor 2>&1)
[ "$out" = "g4 thermistor unit: 4 passed, 0 failed, 0 skipped [ok]
partial note: g4 thermistor needs motion misc (cross-track stage not run on a branch) [ok]" ] || { printf '%s\n' "$out" >&2; die "g4 thermistor: the s3-io branch note"; }
pass
G4CAN=$G4CAN_MAIN
out=$(dryrun stage_G4_thermistor | tail -n 1)
[ "$out" = "+ bash host/tools/kc_ref/kc_noble.sh --name zz-g4-therm --sync host/tools/kc_gate -- sh host/tools/kc_gate/g4_therm.sh $CLW/work/zz-g4-compare/out/got heater_bed:c00:18:12005:32303 extruder:c00:26:652:32332 bare1:m01:13:1290:32303" ] || { printf '%s\n' "$out" >&2; die "g4 thermistor: the dry-run command"; }
pass

# g4_therm.sh over invented files: the pattern counts exactly the init query_analog_in of the spec on both sides
mkdir -p "$T/th/w/host/test/kc/ref/c00" "$T/th/w/host/test/kc/ref/m01" "$T/th/got/c00"
tl() {  # <oid> <min> <max> <range_check_count> [sample_count]: one m.jsonl line
	printf '{"i":1,"name":"query_analog_in","args":[],"cls":"C","text":"query_analog_in oid=%s clock=198240000 sample_ticks=168000 sample_count=%s rest_ticks=50400000 min_value=%s max_value=%s range_check_count=%s"}\n' "$1" "${5:-8}" "$2" "$3" "$4"
}
{
	tl 16 0 32760 0; tl 18 12005 32303 4; tl 26 652 32332 4
	tl 180 12005 32303 4; tl 18 12006 32303 4; tl 18 112005 32303 4; tl 18 12005 322303 4; tl 18 12005 32303 40; tl 18 12005 32303 4 80
	printf '{"i":2,"name":"set_next_step_dir","text":"mention oid=18 min_value=12005 max_value=32303"}\n'
} > "$T/th/got/c00/m.jsonl"
cp "$T/th/got/c00/m.jsonl" "$T/th/w/host/test/kc/ref/c00/m.jsonl"
{ tl 13 1290 32303 4; tl 14 1290 32303 4; } > "$T/th/w/host/test/kc/ref/m01/m.jsonl"
THS=$(bash -c '. host/tools/kc_gate/lib.sh; . host/tools/kc_gate/g4.sh; echo "$G4_THERM"')
th_run() { (cd "$T/th/w" && sh "$ROOT/host/tools/kc_gate/g4_therm.sh" "$@"); }
got=$(th_run "$T/th/got" $THS; echo "rc=$?")
[ "$got" = "therm heater_bed got=1 ref=1
therm extruder got=1 ref=1
therm bare1 got=- ref=1
rc=0" ] || { printf '%s\n' "$got" >&2; die "g4_therm.sh: the counts over invented files (the m01 got file is missing)"; }
pass
mkdir -p "$T/th/got/m01"
{ tl 13 1290 32303 4; tl 13 1290 32303 4; } > "$T/th/got/m01/m.jsonl"
echo "mutated" >> "$T/th/w/host/test/kc/ref/c00/m.jsonl"
tl 26 652 32332 4 >> "$T/th/w/host/test/kc/ref/c00/m.jsonl"
rm "$T/th/w/host/test/kc/ref/m01/m.jsonl"
got=$(th_run "$T/th/got" $THS)
[ "$got" = "therm heater_bed got=1 ref=1
therm extruder got=1 ref=2
therm bare1 got=2 ref=-" ] || { printf '%s\n' "$got" >&2; die "g4_therm.sh: duplicate lines and a missing reference file"; }
pass
: > "$T/th/got/c00/m.jsonl"
got=$(th_run "$T/th/got" heater_bed:c00:18:12005:32303)
[ "$got" = "therm heater_bed got=0 ref=1" ] || { printf '%s\n' "$got" >&2; die "g4_therm.sh: an empty got file is not 0"; }
pass
got=$(th_run "$T/th/got" 2>&1; echo "rc=$?")
case $got in *usage*"rc=2") ;; *) printf '%s\n' "$got" >&2; die "g4_therm.sh: no spec is not a usage error" ;; esac
pass
got=$(th_run "$T/th/got" heater_bed:c00:18:12005 2>&1; echo "rc=$?")
case $got in *"malformed spec"*"rc=2") ;; *) printf '%s\n' "$got" >&2; die "g4_therm.sh: a short spec is not a usage error" ;; esac
pass
got=$(th_run "$T/th/got" heater_bed:c00:18:x:32303 2>&1; echo "rc=$?")
case $got in *"malformed spec"*"rc=2") ;; *) printf '%s\n' "$got" >&2; die "g4_therm.sh: a non-numeric spec is not a usage error" ;; esac
pass
sh -n host/tools/kc_gate/g4_therm.sh || die "g4_therm.sh: sh -n"
pass

# plan 3 T0.9 (contract 5.6, Changes 11): kc_fuzz_dropped_check <family> <n> <sha256> of lib.sh against the drop pins of the screen. The pinned
# n and sha (T0.9: both families dropped no seed, so --list-dropped prints nothing: 0 lines, the sha256 of the empty input) pass; n plus one or
# another sha fails with the contract line and return 1, per family.
fdc() { OUT=$(bash -c '. host/tools/kc_gate/lib.sh; kc_fuzz_dropped_check "$@"' _ "$@" 2>&1); RC=$?; }
FD_SHA0=e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855
FD_SHA1=$(printf '1\n' | sha256sum | cut -d' ' -f1)   # a --list-dropped output of the one seed 1
for fam in moves surf; do
	fdc "$fam" 0 "$FD_SHA0"
	{ [ "$OUT" = "fuzz $fam dropped seeds equal the pin [ok]" ] && [ "$RC" -eq 0 ]; } || die "kc_fuzz_dropped_check $fam with the pin: exit $RC, '$OUT'"
	pass
	fdc "$fam" 1 "$FD_SHA0"
	{ [ "$OUT" = "fuzz $fam [FAIL: dropped seeds changed after Task 0]" ] && [ "$RC" -eq 1 ]; } || die "kc_fuzz_dropped_check $fam with n plus one: exit $RC, '$OUT'"
	pass
	fdc "$fam" 0 "$FD_SHA1"
	{ [ "$OUT" = "fuzz $fam [FAIL: dropped seeds changed after Task 0]" ] && [ "$RC" -eq 1 ]; } || die "kc_fuzz_dropped_check $fam with another sha: exit $RC, '$OUT'"
	pass
	fdc "$fam" 1 "$FD_SHA1"
	{ [ "$OUT" = "fuzz $fam [FAIL: dropped seeds changed after Task 0]" ] && [ "$RC" -eq 1 ]; } || die "kc_fuzz_dropped_check $fam with one seed more: exit $RC, '$OUT'"
	pass
done

# plan 3 T0.10 (contract 8.5 g0.sh row, 5.5, Changes 13): the two g0.sh edits. (a) The dry run of G0 stage 4 plans three screening jobs m, hp, cw
# (names, selectors, --cpus 4 --time 25 each, RESET='1' in the first only).
OUT=$(LOG=$T/g0real GP=zz- DRY=1 bash -c '. host/tools/kc_gate/lib.sh; . host/tools/kc_gate/g0.sh; mkdir -p "$LOG"; stage_G0_real' 2>&1)
got=$(printf '%s\n' "$OUT" | sed -n 's/^+ .* --name \(zz-g0-real-[a-z]*\) .*/\1/p' | paste -sd' ')
[ "$got" = "zz-g0-real-m zz-g0-real-hp zz-g0-real-cw" ] || { printf '%s\n' "$OUT" >&2; die "G0 stage 4 dry run: screening jobs '$got'"; }
[ "$(printf '%s\n' "$OUT" | grep -c -e '^+ .* --name zz-g0-real-[a-z]* --cpus 4 --time 25 -- ')" -eq 3 ] || { printf '%s\n' "$OUT" >&2; die "G0 stage 4 dry run: a screening job without --cpus 4 --time 25"; }
pass
got=$(printf '%s\n' "$OUT" | grep '^SEL=' | paste -sd' ')
[ "$got" = "SEL='^m[0-9]' SEL='^[hp][0-9]' SEL='-v ^[mhp][0-9]'" ] || { printf '%s\n' "$OUT" >&2; die "G0 stage 4 dry run: selectors '$got'"; }
got=$(printf '%s\n' "$OUT" | grep '^RESET=' | paste -sd' ')
[ "$got" = "RESET='1' RESET='' RESET=''" ] || { printf '%s\n' "$OUT" >&2; die "G0 stage 4 dry run: RESET lines '$got'"; }
pass

# (b) g0_sens_judge <variant> <log>, the stage 7 verdict loop, over a canned job log; and the sandbox text of stage 7 (the script g0_sens_one hands
# to kc_noble.sh, with bash replaced by a stub that prints its arguments) holds the numexcl call of g0h.py
sj() { bash -c '. host/tools/kc_gate/lib.sh; . host/tools/kc_gate/g0.sh; g0_sens_judge "$@"' _ "$@" 2>&1; }
mkdir -p "$T/sj"
printf '%s\n' sens-begin 'sens fma w1 run=0 cmp=1 excluded' 'sens fma m05 run=0 cmp=1 accepted' 'sensdetail fma m05 last line of the m05 log' \
	'sens fma m01 run=0 cmp=0 accepted' 'sens fma w1_cost2 run=0 cmp=0 excluded' 'sens pow2mul m02 run=0 cmp=1 accepted' sens-end > "$T/sj/fma.out"
got=$(sj fma "$T/sj/fma.out")
[ "$got" = "sensitivity w1 fma differs (run=0 cmp=1) from base (excluded, informational) [ok]
    m05 last line of the m05 log
sensitivity m05 fma [FAIL: fma differs (run=0 cmp=1) from base on m05 (accepted)]
sensitivity m01 fma equals base [ok]
sensitivity w1_cost2 fma equals base (excluded, informational) [ok]" ] || { printf '%s\n' "$got" >&2; die "g0_sens_judge: the verdict lines of a canned fma log"; }
pass
OUT=$(LOG=$T/sj GP=zz- bash -c '. host/tools/kc_gate/lib.sh; . host/tools/kc_gate/g0.sh; bash() { printf "%s\n" "$@"; }; g0_sens_one fma; cat "$LOG/zz-g0-sens-fma.out"' 2>&1)
printf '%s\n' "$OUT" | grep -q -e '^--name$' || { printf '%s\n' "$OUT" >&2; die "g0_sens_one: the bash stub saw no kc_noble.sh call"; }
printf '%s\n' "$OUT" | grep -qF -e 'python $KC_WORK/g0h.py numexcl host/test/kc/acceptance.json' || { printf '%s\n' "$OUT" >&2; die "g0_sens_one: the sandbox script has no numexcl call"; }
pass
# the verdict part of the stage 7 sandbox text (from the committed summary on) runs under sh with canned stand-ins for its two Python calls and ids:
# an id that numexcl lists is excluded although its committed word is accepted, and g0_sens_judge then prints it as informational; without the
# listing the same difference fails. Nothing before that line runs (no reference, no job).
SENS_TAIL=$(bash -c '. host/tools/kc_gate/lib.sh; . host/tools/kc_gate/g0.sh; printf "%s" "$G0_SENS"' | sed -n '/screen.py summarize --committed/,$p')
[ -n "$SENS_TAIL" ] || die "G0_SENS: no committed summary line"
sens_tail() {  # <ids numexcl lists>: the verdict lines of the canned stage 7 tail for variant fma
	local K=$T/sj/kw
	rm -rf "$K" && mkdir -p "$K/out"
	printf 'm01 run=0 cmp=0\n' > "$K/out/sens-m01.res"
	printf 'p05 run=0 cmp=1\n' > "$K/out/sens-p05.res"
	printf 'w1_cost2 run=0 cmp=1\n' > "$K/out/sens-w1_cost2.res"
	printf 'p05 differs\n' > "$K/out/sens-p05.txt"
	NE=$1 KC_WORK=$K V=fma sh -c 'python() { case $1 in host/tools/kc_ref/screen.py) printf "committed m01 accepted\ncommitted p05 accepted\ncommitted w1_cost2 excluded\n" ;;
		$KC_WORK/g0h.py) [ "$2" = numexcl ] && [ "$3" = host/test/kc/acceptance.json ] && printf "%s" "$NE" ;; *) echo "unexpected python $*" >&2; return 9 ;; esac; }
		ids() { printf "m01\np05\nw1_cost2\n"; }
		'"$SENS_TAIL" > "$K/fma.out" 2>&1
	sj fma "$K/fma.out"
}
got=$(sens_tail 'p05
')
[ "$got" = "sensitivity m01 fma equals base [ok]
sensitivity p05 fma differs (run=0 cmp=1) from base (excluded, informational) [ok]
sensitivity w1_cost2 fma differs (run=0 cmp=1) from base (excluded, informational) [ok]" ] || { printf '%s\n' "$got" >&2; die "stage 7 tail: an id with numeric_exclusion is not informational"; }
pass
got=$(sens_tail '')
[ "$got" = "sensitivity m01 fma equals base [ok]
    p05 p05 differs
sensitivity p05 fma [FAIL: fma differs (run=0 cmp=1) from base on p05 (accepted)]
sensitivity w1_cost2 fma differs (run=0 cmp=1) from base (excluded, informational) [ok]" ] || { printf '%s\n' "$got" >&2; die "stage 7 tail: an id without numeric_exclusion that differs does not fail"; }
pass

# (c) g0_acc_compare <acc dir>, the stage 4 acceptance comparison, over canned acc-job output for the corpus ids (cwd: a root whose
# host/test/kc/acceptance.json exists, so the compare path runs). The committed lines come from "accepted" only, so p05 (which may carry a
# numeric_exclusion note) is accepted on both sides: equal words pass; one differing word fails and names the id.
acc_chk() {  # <committed word of p05>: the lines and the status of g0_acc_compare
	local R=$T/acc id w
	rm -rf "$R" && mkdir -p "$R/a" "$R/root/host/test/kc"
	echo '{}' > "$R/root/host/test/kc/acceptance.json"
	printf '%s\n' "$IDS" > "$R/a/ids.txt"
	for id in $IDS; do
		w=accepted; [ "$id" = w1_cost2 ] && w=excluded
		echo "acceptance $id $w [ok]" >> "$R/a/acc.lines"
		[ "$id" = p05 ] && w=$1
		echo "committed $id $w" >> "$R/a/committed.lines"
	done
	(cd "$R/root" && bash -c '. "$0/host/tools/kc_gate/lib.sh"; . "$0/host/tools/kc_gate/g0.sh"; g0_acc_compare "$1"' "$ROOT" "$R/a" 2>&1)
}
OUT=$(acc_chk accepted)
printf '%s\n' "$OUT" | grep -qxF "real committed acceptance.json verdicts equal this run's [ok]" || { printf '%s\n' "$OUT" >&2; die "g0_acc_compare: equal verdict words do not pass"; }
[ "$(printf '%s\n' "$OUT" | grep -c '^acceptance .* \[ok\]$')" -eq "$NEXP" ] || { printf '%s\n' "$OUT" >&2; die "g0_acc_compare: not $NEXP acceptance lines"; }
printf '%s\n' "$OUT" | grep -qxF 'acceptance p05 accepted [ok]' || { printf '%s\n' "$OUT" >&2; die "g0_acc_compare: no p05 line"; }
printf '%s\n' "$OUT" | grep -qxF 'real w1 accepted [ok]' || { printf '%s\n' "$OUT" >&2; die "g0_acc_compare: no w1 line"; }
printf '%s\n' "$OUT" | grep -q 'FAIL' && { printf '%s\n' "$OUT" >&2; die "g0_acc_compare: a FAIL with equal verdict words"; }
pass
OUT=$(acc_chk excluded; echo "rc=$?")
[ "$OUT" = "real acceptance [FAIL: acceptance verdict differs: p05]
rc=1" ] || { printf '%s\n' "$OUT" >&2; die "g0_acc_compare: a differing verdict word of p05"; }
pass

# (d) g2_judge_cmp <job output> <min> <m ids...>, the G2 stage 2 comparison table (contract Changes 147), over canned compare-job output for W1,
# m01 (class S in its reference: path (a), as before) and m21 (no class S in its reference: path (b) accepts it only when the replay holds none
# either and then judges the non-S classes; path (c) fails it when the replay holds some). The counts are invented; the line shapes are the job's.
G2JC_W1=$'rpi w1 m2_lines=2 m_lines=9000 ref_m2=yes\nnorm w1 rc=0\nmeta w1 C=40 S=5124 T7=135 T10=10 T13=10\nscount w1 ref=5124 got=5124
cmpS w1 rc=0\ncmpS-line w1 kc_cmp m S  5124/5124 [ok]\ncmpS-line w1 kc_cmp: PASS channels=m classes=S\ncmpN w1 rc=0 classes=C,T7,T10,T13
cmpN-line w1 kc_cmp m C  40/40 [ok]\ncmpN-line w1 kc_cmp m T7  135/135 [ok]\ncmpN-line w1 kc_cmp m T10  10/10 [ok]\ncmpN-line w1 kc_cmp m T13  10/10 [ok]
cmpN-line w1 kc_cmp: PASS channels=m classes=C,T7,T10,T13\ncmpM2 w1 rc=0\ncmpM2-line w1 kc_cmp m2 C  2/2 [ok]\ncmpM2-line w1 kc_cmp: PASS channels=m2'
G2JC_W1OK="g2 replay w1 kc_cmp m S 5124/5124, kc_cmp: PASS [ok]
g2 replay w1 non-S records compared=195
g2 replay w1 kc_cmp m T7 135/135, T10 10/10, T13 10/10 (pass-through of Python-sent T messages) [ok]
g2 replay w1 classes C,T7,T10,T13 --p1-only: 4 class lines, kc_cmp: PASS [ok]
g2 replay w1 rpi guard records: 2 moved from the replay's m.jsonl to m2.jsonl, kc_cmp m2 2/2 and rule P6 [ok]"
G2JC_M01=$'norm m01 rc=0\nmeta m01 C=21 S=180\nscount m01 ref=180 got=180\ncmpS m01 rc=0\ncmpS-line m01 kc_cmp m S  180/180 [ok]
cmpS-line m01 kc_cmp: PASS channels=m classes=S\ncmpN m01 rc=0 classes=C\ncmpN-line m01 kc_cmp m C  21/21 [ok]\ncmpN-line m01 kc_cmp: PASS channels=m classes=C'
G2JC_M01OK="g2 replay m01 kc_cmp m S 180/180, kc_cmp: PASS [ok]
g2 replay m01 non-S records compared=21
g2 replay m01 classes C --p1-only: 1 class lines, kc_cmp: PASS [ok]"
# m21 with the scount line given as the argument (the job runs no class-S compare when the reference holds none)
g2jc_m21() { printf 'norm m21 rc=0\nmeta m21 C=21\n%s\ncmpN m21 rc=%s classes=C\ncmpN-line m21 kc_cmp m C  21/21 [ok]\ncmpN-line m21 kc_cmp: PASS channels=m classes=C\n' "$1" "${2:-0}"; }
# g2jc <what> <wanted output> <m21 block> [<W1 block>]: the judge over W1, m01 and the given m21 block, minimum 2
g2jc() {
	local got
	printf '%s\n%s\n%s\n' "${4:-$G2JC_W1}" "$G2JC_M01" "$3" > "$T/g2jc.out"
	got=$( (BRANCH=0; . host/tools/kc_gate/lib.sh; . host/tools/kc_gate/g2.sh; g2_judge_cmp "$T/g2jc.out" 2 m01 m21) 2>&1)
	[ "$got" = "$2" ] || { printf '%s\n' "$got" >&2; die "g2_judge_cmp $1"; }
	pass
}
G2JC_M21NS="g2 replay m21 non-S records compared=21
g2 replay m21 classes C --p1-only: 1 class lines, kc_cmp: PASS [ok]"
# (b): no class S on either side, then the non-S classes as today; m21 counts toward the M-class tapes compared
g2jc "(b) no class S on either side" "$G2JC_W1OK
$G2JC_M01OK
g2 replay m21 S: none in the reference or the replay [ok]
$G2JC_M21NS
g2 replay M-class tapes compared 2 (minimum 2) [ok]" "$(g2jc_m21 'scount m21 ref=0 got=0')"
# (b) still judges the non-S classes: a failing class-C compare fails the id, which then does not count
g2jc "(b) then a failing non-S compare" "$G2JC_W1OK
$G2JC_M01OK
g2 replay m21 S: none in the reference or the replay [ok]
    cmpN-line m21 kc_cmp m C  21/21 [ok]
    cmpN-line m21 kc_cmp: PASS channels=m classes=C
g2 replay m21 non-S [FAIL: kc_cmp --classes C --p1-only: 'cmpN m21 rc=1 classes=C']
g2 replay M-class tapes compared 1 of 2 [FAIL: a tape above did not compare]" "$(g2jc_m21 'scount m21 ref=0 got=0' 1)"
# (c): the reference holds no class S, the replay holds 3 records of it
g2jc "(c) class S in the replay alone" "$G2JC_W1OK
$G2JC_M01OK
g2 replay m21 S [FAIL: the replay has 3 class-S records, the reference none]
g2 replay M-class tapes compared 1 of 2 [FAIL: a tape above did not compare]" "$(g2jc_m21 'scount m21 ref=0 got=3')"
# a reference without class S but no readable replay count is not (b)
g2jc "no replay count" "$G2JC_W1OK
$G2JC_M01OK
g2 replay m21 S [FAIL: no class-S count of the replay: 'scount m21 ref=0 got=']
g2 replay M-class tapes compared 1 of 2 [FAIL: a tape above did not compare]" "$(g2jc_m21 'scount m21 ref=0 got=')"
# (a) as before: a reference with class S needs the class-S compare, so a missing one fails (no scount line at all takes this path too)
g2jc "(a) class S in the reference and no class-S compare" "$G2JC_W1OK
$G2JC_M01OK
g2 replay m21 S [FAIL: kc_cmp --classes S: 'no line']
g2 replay M-class tapes compared 1 of 2 [FAIL: a tape above did not compare]" "$(g2jc_m21 'scount m21 ref=7 got=0')"
g2jc "(a) without an scount line" "$G2JC_W1OK
$G2JC_M01OK
g2 replay m21 S [FAIL: kc_cmp --classes S: 'no line']
g2 replay M-class tapes compared 1 of 2 [FAIL: a tape above did not compare]" "$(g2jc_m21 'meta-only m21')"
# W1 always takes path (a): its reference holds 5124 class-S records and its judge checks that number
g2jc "W1 without class S is not (b)" "g2 replay w1 S [FAIL: kc_cmp --classes S: 'no line']
$G2JC_M01OK
g2 replay m21 S: none in the reference or the replay [ok]
$G2JC_M21NS
g2 replay M-class tapes compared 2 (minimum 2) [ok]" "$(g2jc_m21 'scount m21 ref=0 got=0')" "$(printf '%s\n' "$G2JC_W1" | grep -v '^cmpS' | sed 's/^scount w1 .*/scount w1 ref=0 got=0/')"

# plan 3 gate track G.1 (contract 8.1, 8.4, 2.1; Changes 59, 62, 80): the shared library g5_lib.sh of G5, G6 and G7 and the table g5_tab of g5.sh.
# Fixture helpers of the whole gate track (pure bash, no job, no cluster):
#   gxt <cmd...>               runs <cmd> in a subshell with set -uo pipefail, LOG=$T/gxlog (its partial.notes removed first), GP=zz-, DRY=${GXD:-0},
#                              BRANCH=${GXB:-0}, after sourcing lib.sh, g5_lib.sh, g5.sh (and g6.sh, g7.sh when they exist) and running gx_set ${GXG:-5},
#                              KC_CORPUS_N=${GXN:-...}, GX_PROGRAMS=${GXP:-...} and eval "${GXE:-}" (a test may override any table variable that way)
#   gxw <what> <wanted> <cmd...>  gxt's stdout must equal <wanted>, else "gx <what>: got '<out>'"; then pass
#   gxb <branch> <cmd...>      gxt with GXB=1, gx_branch_name printing <branch> and kc_hand_off_present true for the words of $GXHO only
#   gxv <NAME>                 prints the value of the variable <NAME>
#   gxdiff                     the ids of $GX_IDS whose gx_sobj differs from $GX_SOBJ, space separated
gxt() {
	(
		set -uo pipefail
		mkdir -p "$T/gxlog"
		rm -f "$T/gxlog/partial.notes"
		LOG=$T/gxlog GP=zz- DRY=${GXD:-0} BRANCH=${GXB:-0}
		. host/tools/kc_gate/lib.sh
		. host/tools/kc_gate/g5_lib.sh
		. host/tools/kc_gate/g5.sh
		if [ -f host/tools/kc_gate/g6.sh ]; then . host/tools/kc_gate/g6.sh; fi
		if [ -f host/tools/kc_gate/g7.sh ]; then . host/tools/kc_gate/g7.sh; fi
		if [ -n "${GXBR:-}" ]; then
			gx_branch_name() { echo "$GXBR"; }
			kc_hand_off_present() { case " ${GXHO:-} " in *" $1 "*) return 0 ;; esac; return 1; }
		fi
		gx_set "${GXG:-5}"
		KC_CORPUS_N=${GXN:-$KC_CORPUS_N}
		GX_PROGRAMS=${GXP:-$GX_PROGRAMS}
		eval "${GXE:-}"
		"$@"
	)
}
gxw() {
	local what=$1 want=$2 got
	shift 2
	got=$(gxt "$@")
	[ "$got" = "$want" ] || die "gx $what: got '$got'"
	pass
}
gxb() { local b=$1; shift; GXB=1 GXBR=$b gxt "$@"; }
gxv() { printf '%s\n' "${!1}"; }
gxdiff() {
	local id d=""
	for id in $GX_IDS; do [ "$(gx_sobj "$id")" = "$GX_SOBJ" ] || d+=${d:+ }$id; done
	printf '%s\n' "$d"
}
# the branch table of contract 2.1 and 8.4: the unit tokens a branch judges in full (14 track branches), an unknown name
for gxtr in run wrt mva mvk mve gcm mod mcu sta hom msh; do
	gxw "group s4-$gxtr" "p4t0 p4$gxtr" gx_branch_group "s4-$gxtr"
done
gxw "group s4-base" "p4t0" gx_branch_group s4-base
gxw "group s4-num" "p4t0" gx_branch_group s4-num
gxw "group s4-gate" "p4t0" gx_branch_group s4-gate
gxt gx_branch_group s4-x > /dev/null 2>&1; [ $? -eq 1 ] || die "gx unknown branch did not return 1"; pass
gxw "unknown branch" "g5 branch [FAIL: --branch on s4-x: not a track branch of 2.1]" gxb s4-x gx_plan
gxw "plan off a branch" "" gx_plan
# the hand-off rule (8.4): a partial note on a branch without the hand-off, nothing with it or off a branch
gxw "need without HO-A" "partial note: g5 ckpt needs HO-A (cross-track stage not run on a branch) [ok]" gxb s4-run gx_need HO-A ckpt
GXHO="HO-A" gxw "need with HO-A" "" gxb s4-run gx_need HO-A ckpt
gxw "need off a branch" "" gx_need HO-B run
# the KC_IDS knob (8.4, Changes 59): honoured only on a branch, a partial there; an id outside the gate fails; ignored off a branch
KC_IDS=m01,m02 gxw "KC_IDS on a branch" "g5 run: ids restricted to m01,m02 (branch run, not a verdict) [ok]
partial note: g5 run: ids restricted to m01,m02 (cross-track stage not run on a branch) [ok]" gxb s4-run gx_ids run
KC_IDS=m99 gxw "KC_IDS unknown id" "g5 run [FAIL: KC_IDS names m99, not a scenario of this gate]" gxb s4-run gx_ids run
KC_IDS=m01 gxw "KC_IDS off a branch" "g5 run: KC_IDS=m01 ignored (not a branch run) [info]" gx_ids run
# the DRY rule (Changes 80): under DRY gx_need prints an [info] line, records no partial note and returns 0
GXD=1 gxw "need dry on a branch without HO-B" "g5 run would be partial: needs HO-B [info]" gxb s4-run gx_need HO-B run
gx_dry_probe() { gx_need HO-B run > /dev/null; echo "rc=$? notes=$([ -s "$LOG/partial.notes" ] && echo yes || echo no)"; }
GXD=1 gxw "need dry rc and notes" "rc=0 notes=no" gxb s4-run gx_dry_probe
# the table pins of contract 8.1 for G5 (a table edit must fail a fixture)
gxw "g5 default list" "toolhead,gcode_move,extruder" gxv GX_SOBJ
gxw "g5 no override" "" gxdiff
gxw "g5 ids" "$(printf 'm%02d ' $(seq 1 40) | sed 's/ $//')" gxv GX_IDS
gxw "g5 groups" "p4t0 p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta" gxv GX_GROUPS
gxw "g5 canary" "m01:gcode_move:idle_timeout" gxv GX_CANARY
gxw "g5 san ids" "m01 m17 m33" gxv GX_SAN_IDS
gxw "g5 homes" "1" gxv GX_HOMES
gxw "g5 need" "HO-B" gxv GX_NEED

# plan 3 gate track G.2 (contract 8.2 row 3, 8.1, 3.7, 8.4; Changes 58): stage 3 unit of G5. The name check (the contract's own two examples), one
# fixture per FAIL row of the group judge and of the unit judge, the partial note of a branch, and the dry stage on and off a branch.
printf 'p4run_a\np4mva_move_p4run_x\nmove_calc\np4hom_b\n' > "$T/gxnames"
gxw "names" "g5 unit names [FAIL: test p4mva_move_p4run_x: p4run_ inside the name]
g5 unit names [FAIL: test move_calc: no track token at the start]" gx_check_names "$T/gxnames"
gxw "group ok" "g5 unit p4run: 4 passed, 0 failed, 0 skipped [ok]" gx_judge_group p4run "group p4run rc=0 4 passed, 0 failed, 0 skipped" 4
gxw "group skipped" "g5 unit p4mva [FAIL: unit p4mva: 3 passed, 0 failed, 1 skipped]" gx_judge_group p4mva "group p4mva rc=77 3 passed, 0 failed, 1 skipped" 4
gxw "group count" "g5 unit p4mve [FAIL: unit p4mve: 5 passed but --list names 6]" gx_judge_group p4mve "group p4mve rc=0 5 passed, 0 failed, 0 skipped" 6
gxw "group exit" "g5 unit p4run [FAIL: unit p4run: exit 1: 4 passed, 0 failed, 0 skipped]" gx_judge_group p4run "group p4run rc=1 4 passed, 0 failed, 0 skipped" 4
gxw "group zero" "g5 unit p4run [FAIL: unit p4run: 0 passed, 0 failed, 0 skipped]" gx_judge_group p4run "group p4run rc=0 0 passed, 0 failed, 0 skipped" 0
gxw "group missing" "g5 unit p4mod [FAIL: unit p4mod: no group line]" gx_judge_group p4mod "" 2
# canned job output: the list (p4hom_d is a token of a later gate: name-checked, not counted), then the group lines
printf 'list-begin\np4run_a\np4run_b\np4wrt_c\np4hom_d\nlist-end\ngroup p4run rc=0 2 passed, 0 failed, 0 skipped\ngroup p4wrt rc=0 1 passed, 0 failed, 0 skipped\n' > "$T/gx.unit"
printf 'group p4run rc=0 2 passed, 0 failed, 0 skipped\n' > "$T/gx.nolist"
printf 'list-begin\np4run_a\np4run_b\nmove_calc\nlist-end\ngroup p4run rc=0 2 passed, 0 failed, 0 skipped\n' > "$T/gx.badname"
GXE='GX_GROUPS="p4run p4wrt"' gxw "unit ok" "g5 unit p4run: 2 passed, 0 failed, 0 skipped [ok]
g5 unit p4wrt: 1 passed, 0 failed, 0 skipped [ok]
g5 unit total: 3 tests in 2 groups [ok]" gx_judge_unit "$T/gx.unit" "p4run p4wrt" 1
gxw "unit no list" "g5 unit [FAIL: no test list]" gx_judge_unit "$T/gx.nolist" "p4run" 1
GXE='GX_GROUPS="p4run p4wrt"' gxw "unit total" "g5 unit p4run: 2 passed, 0 failed, 0 skipped [ok]
g5 unit [FAIL: unit total: 2 of 3]" gx_judge_unit "$T/gx.unit" "p4run" 1   # only p4run judged while p4wrt_c is listed
gxw "unit on a branch" "g5 unit p4run: 2 passed, 0 failed, 0 skipped [ok]" gx_judge_unit "$T/gx.unit" "p4run" 0
gxw "unit bad name stops" "g5 unit names [FAIL: test move_calc: no track token at the start]" gx_judge_unit "$T/gx.badname" "p4run" 1   # no group line is judged
gxw "unit partial" "partial note: g5 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta (cross-track stage not run on a branch) [ok]" gxb s4-gate gx_unit_partial
out=$(GXD=1 gxt stage_G5_unit 2>&1); printf '%s\n' "$out" | command grep -q -e '--name zz-g5-unit-' && printf '%s\n' "$out" | command grep -q -e '--target kc_p4_tests' && ! printf '%s\n' "$out" | command grep -q 'FAIL' || die "gx unit dry: $out"; pass
# on a branch the stage runs the tokens of GX_GROUPS that are in gx_branch_group (8.2 row 3: per token of the gate's group list): on s4-hom G5
# runs p4t0 alone (p4hom is a token of G6, never judged by G5), on s4-run p4t0 and p4run
out=$(GXD=1 gxb s4-hom stage_G5_unit 2>&1); printf '%s\n' "$out" | command grep -q -F 'for t in p4t0; do' && ! printf '%s\n' "$out" | command grep -q -e 'p4hom' -e 'FAIL' || die "gx unit dry on s4-hom: $out"; pass
out=$(GXD=1 gxb s4-run stage_G5_unit 2>&1); printf '%s\n' "$out" | command grep -q -F 'for t in p4t0 p4run; do' && ! printf '%s\n' "$out" | command grep -q 'FAIL' || die "gx unit dry on s4-run: $out"; pass
# off a branch (the merged tree accepts no partial): the unit partial is empty and the stage names EVERY token of GX_GROUPS, never the gx_branch_group subset
gxw "unit partial off a branch" "" gx_unit_partial
out=$(GXD=1 gxt stage_G5_unit 2>&1); for t in p4t0 p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta; do printf '%s\n' "$out" | command grep -q -e "\b$t\b" || die "gx unit dry off a branch: no $t in: $out"; done; pass

# plan 3 gate track G.3 (contract 8.2 rows 1, 2, 4, 8.3, 5.6; Changes 11): the judges of stage 1 inputs and stage 4 pi over canned output of
# g5_inputs.sh and g5_pi.sh, one fixture per FAIL row. Two scenarios (GXN=2) and the invented drop pin 3 / 64 times "a" (the real pins of lib.sh
# are not read here); kc_fuzz_dropped_check of lib.sh decides the pin (Changes 11).
GXA=$(printf 'a%.0s' $(seq 64))
GXPIN="KC_FUZZ_DROPPED_MOVES_N=3 KC_FUZZ_DROPPED_MOVES_SHA=$GXA"
gx_in() {  # <file> <ids> <manifest lines> <refs lines> [<fuzz lines>]: a canned g5_inputs.sh output (each list "\n"-separated, printf %b)
	{
		printf 'ids-begin\n%b\nids-end\nmanifest-begin\n%b\nmanifest-end\nrefs-begin\n' "$2" "$3"
		[ -z "$4" ] || printf '%b\n' "$4"
		echo refs-end
		[ -z "${5:-}" ] || printf 'fuzz-begin\n%b\nfuzz-end\n' "$5"
	} > "$1"
}
GXMOK='manifest: ok (882 keys checked, 0 unchecked)\nmanifest rc=0'
GXFOK="check rc=0 kc_fuzz_moves: ok (1000 seeds)\ndropped n=3 sha=$GXA"
gx_in "$T/gx.in.ok" 'm01\nm02' "$GXMOK" "" "$GXFOK"
gx_in "$T/gx.in.ids" 'm01\nm02\nm03' "$GXMOK" "" "$GXFOK"
gx_in "$T/gx.in.stale" 'm01\nm02' 'STALE ref/m01/e.jsonl\nmanifest: FAIL (1 problems)\nmanifest rc=3' "" "$GXFOK"
gx_in "$T/gx.in.unkeyed" 'm01\nm02' 'UNKEYED kc_ref/new.py\nmanifest: FAIL (1 problems)\nmanifest rc=3' "" "$GXFOK"
gx_in "$T/gx.in.missing" 'm01\nm02' 'MISSING scenarios/m/m02.json\nmanifest: FAIL (1 problems)\nmanifest rc=3' "" "$GXFOK"
gx_in "$T/gx.in.unch" 'm01\nm02' 'UNCHECKED vectors/x.sha256\nmanifest: ok (881 keys checked, 1 unchecked)\nmanifest rc=0' "" "$GXFOK"
gx_in "$T/gx.in.lacks" 'm01\nm02' "$GXMOK" 'missing m02 t.tape.jsonl' "$GXFOK"
gx_in "$T/gx.in.chk" 'm01\nm02' "$GXMOK" "" "check rc=3 kc_fuzz_moves: FAIL (domain)\ndropped n=3 sha=$GXA"
gx_in "$T/gx.in.dn" 'm01\nm02' "$GXMOK" "" "check rc=0 kc_fuzz_moves: ok (1000 seeds)\ndropped n=4 sha=$GXA"
gx_in "$T/gx.in.ds" 'm01\nm02' "$GXMOK" "" "check rc=0 kc_fuzz_moves: ok (1000 seeds)\ndropped n=3 sha=$(printf 'b%.0s' $(seq 64))"
gx_in "$T/gx.in.ok6" 'm01\nm02' "$GXMOK" ""
GXN=2 GXE=$GXPIN gxw "inputs ok" "g5 inputs: 2 scenarios [ok]
g5 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]
g5 inputs: 2 references hold s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl [ok]
g5 inputs: fuzz moves: 1000 seeds, generator deterministic [ok]
g5 inputs: fuzz moves: 3 dropped seeds match the pin [ok]" gx_judge_inputs "$T/gx.in.ok" moves
GXN=2 GXE=$GXPIN gxw "inputs ids" "g5 inputs [FAIL: 3 scenario ids, expected 2]" gx_judge_inputs "$T/gx.in.ids" moves
GXN=2 GXE=$GXPIN gxw "inputs STALE" "g5 inputs [FAIL: manifest STALE ref/m01/e.jsonl]" gx_judge_inputs "$T/gx.in.stale" moves
GXN=2 GXE=$GXPIN gxw "inputs UNKEYED" "g5 inputs [FAIL: manifest UNKEYED kc_ref/new.py]" gx_judge_inputs "$T/gx.in.unkeyed" moves
GXN=2 GXE=$GXPIN gxw "inputs MISSING" "g5 inputs [FAIL: manifest MISSING scenarios/m/m02.json]" gx_judge_inputs "$T/gx.in.missing" moves
GXN=2 GXE=$GXPIN gxw "inputs unchecked" "g5 inputs [FAIL: manifest 1 unchecked]" gx_judge_inputs "$T/gx.in.unch" moves
GXN=2 GXE=$GXPIN gxw "inputs lacks" "g5 inputs [FAIL: m02 lacks t.tape.jsonl]" gx_judge_inputs "$T/gx.in.lacks" moves
GXN=2 GXE=$GXPIN gxw "inputs fuzz check" "g5 inputs [FAIL: fuzz generator check: kc_fuzz_moves: FAIL (domain)]" gx_judge_inputs "$T/gx.in.chk" moves
GXN=2 GXE=$GXPIN gxw "inputs dropped n" "g5 inputs [FAIL: dropped seeds changed after Task 0]" gx_judge_inputs "$T/gx.in.dn" moves   # n=4, pin 3
GXN=2 GXE=$GXPIN gxw "inputs dropped sha" "g5 inputs [FAIL: dropped seeds changed after Task 0]" gx_judge_inputs "$T/gx.in.ds" moves   # the sha differs
GXN=2 GXE="GX_TAG=g6" gxw "inputs no fuzz" "g6 inputs: 2 scenarios [ok]
g6 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]
g6 inputs: 2 references hold s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl [ok]" gx_judge_inputs "$T/gx.in.ok6" -
printf 'pi fuzz rc=0\npi m01 rc=0\npi m02 rc=0\n' > "$T/gx.pi.ok"
printf 'pi fuzz rc=0\npi m01 rc=0\npi m02 rc=2\npidetail m02 kc_ref: error\n' > "$T/gx.pi.rc2"
printf 'pi fuzz rc=0\npi m01 rc=0\npi m01 rc=0\n' > "$T/gx.pi.short"
gxw "pi ok" "g5 pi: 3 private homes built [ok]" gx_judge_pi "$T/gx.pi.ok" 3
gxw "pi exit" "g5 pi m02 [FAIL: kc_ref exit 2]" gx_judge_pi "$T/gx.pi.rc2" 3
gxw "pi short" "g5 pi [FAIL: 2 of 3 private homes built]" gx_judge_pi "$T/gx.pi.short" 3   # a duplicated pi line does not count twice

# plan 3 gate track G.4 (contract 8.2 rows 5, 7, 8, 8.1, 5.3, 4.6; D29; Changes 59): the compare block of g5_cmp.sh, its judge gx_judge_cmp_id (mode
# scn of stage compare, mode fz of stage fuzz) and the checkpoint judge gx_judge_ckpt of stage 5, over canned blocks; one fixture per FAIL row.
#   gxcb <file> <id> [<key>=<value>]...   a canned g5_cmp.sh block of <id>; the defaults are the m01 block (refcls C,D10,D11,D15,S, the four channel
#                                         lines and the verdict with the G5 list, cmp rc=0, norm rc=0, end eof_restart, virtual_end 5 against the
#                                         reference's 5.0, kcmp rc=0); keys refcls, body (the compare output, printf %b), rc, norm, meta and refmeta
#                                         (the fields after the id), kcmp (- leaves the kcmp line out, as --no-k does)
gxcb() {
	local f=$1 id=$2 kv refcls=C,D10,D11,D15,S rc=0 norm=0 kcmp=0 meta="end=eof_restart virtual_end=5" refmeta="end=eof_restart virtual_end=5.0"
	local body="$GXCL\n$GXCV"
	shift 2
	for kv in "$@"; do
		case ${kv%%=*} in
			refcls | body | rc | norm | meta | refmeta | kcmp) printf -v "${kv%%=*}" '%s' "${kv#*=}" ;;
			*) die "gxcb: unknown key in $kv" ;;
		esac
	done
	{
		echo "refcls $id $refcls"
		echo "cmp-begin $id"
		printf '%b\n' "$body"
		echo "cmp rc=$rc"
		echo "cmp-end $id"
		echo "norm $id rc=$norm"
		echo "meta $id $meta"
		echo "refmeta $id $refmeta"
		[ "$kcmp" = - ] || echo "kcmp $id rc=$kcmp"
	} > "$f"
}
GXCL='kc_cmp m C 12/12 [ok]\nkc_cmp m D10 3/3 [ok]\nkc_cmp t tape 180/180 [ok]\nkc_cmp s status 4/4 [ok]'
GXCV='kc_cmp: PASS channels=m,t,s classes=C,D10,D11,D15,S s-objects=toolhead,gcode_move,extruder'
GXCP=$(printf '%b\n%s' "$GXCL" "$GXCV")   # the printed kc_cmp lines of the m01 block
GXCPL='kc_cmp: PASS channels=m,t,s classes=C s-objects=toolhead'
GXC0='kc_cmp m C 12/12 [ok]\nkc_cmp m D10 3/3 [ok]\nkc_cmp t tape 0/0 [ok]\nkc_cmp s status 4/4 [ok]'
gxcb "$T/gx.cmp.ok" m01
gxcb "$T/gx.cmp.tag" m01 rc=1 body='kc_cmp t [FAIL: T tape]\n  gline: 3'
gxcb "$T/gx.cmp.pass" m01 body="$GXCL\n$GXCPL"
gxcb "$T/gx.cmp.n0" m01 body="$GXC0\n$GXCV"
gxcb "$T/gx.cmp.end" m01 meta="end=error_exit virtual_end=5"
gxcb "$T/gx.cmp.ve" m01 meta="end=eof_restart virtual_end=5.5"
gxcb "$T/gx.cmp.x3" m01 rc=3 body='STALE ref/m01/s.jsonl'
gxcb "$T/gx.cmp.nopass" fm0001 body="$GXCL"
gxw "cmp ok" "$GXCP
g5 compare m01 [ok]" gx_judge_cmp_id "$T/gx.cmp.ok" m01 scn
gxw "cmp tag" "kc_cmp t [FAIL: T tape]
  gline: 3
g5 compare m01 [FAIL: T tape]" gx_judge_cmp_id "$T/gx.cmp.tag" m01 scn
gxw "cmp pass line" "$(printf '%b' "$GXCL")
$GXCPL
g5 compare m01 [FAIL: m01 pass line is $GXCPL]" gx_judge_cmp_id "$T/gx.cmp.pass" m01 scn
gxw "cmp n=0" "$(printf '%b' "$GXC0")
$GXCV
g5 compare m01 [FAIL: m01 t n=0]" gx_judge_cmp_id "$T/gx.cmp.n0" m01 scn
gxw "cmp end" "$GXCP
g5 compare m01 [FAIL: m01 end error_exit, reference eof_restart]" gx_judge_cmp_id "$T/gx.cmp.end" m01 scn
gxw "cmp virtual_end" "$GXCP
g5 compare m01 [FAIL: m01 virtual_end 5.5, reference 5.0]" gx_judge_cmp_id "$T/gx.cmp.ve" m01 scn
gxw "cmp exit 3" "g5 compare m01 [FAIL: kc_cmp exit 3]" gx_judge_cmp_id "$T/gx.cmp.x3" m01 scn   # the STALE line is no kc_cmp line
gxw "cmp fuzz form" "g5 fuzz fm0001 [FAIL: pass line is (none)]" gx_judge_cmp_id "$T/gx.cmp.nopass" fm0001 fz
# the checkpoint: the run line of job ckpt and the --no-k block of job ckptcmp (channels m,t, no --s-objects; refcls C)
printf 'run m21 rc=0 kc_run: m21 run done: end=eof_restart virtual_end=5 lines=1 m=21 m2=0 s=0 t=212 k=0 e=0\n' > "$T/gx.ck.run"
printf 'run m21 rc=4 kc_run: m21 FAIL: ToolHead._flush_handler: main state: plan 3\n' > "$T/gx.ck.run4"
printf 'run m21 rc=0 kc_run: m21 run done: end=error_exit virtual_end=5 lines=1 m=21 m2=0 s=0 t=212 k=0 e=0\n' > "$T/gx.ck.runerr"
gxcb "$T/gx.ck.cmp" m21 refcls=C kcmp=- body='kc_cmp t tape 212/212 [ok]\nkc_cmp m C 21/21 [ok]\nkc_cmp: PASS channels=m,t classes=C'
gxcb "$T/gx.ck.tag" m21 refcls=C kcmp=- rc=1 body='kc_cmp t [FAIL: T tape]\n  gline: -'
gxcb "$T/gx.ck.pass" m21 refcls=C kcmp=- body='kc_cmp t tape 212/212 [ok]\nkc_cmp m C 21/21 [ok]\nkc_cmp m S 4/4 [ok]\nkc_cmp: PASS channels=m,t classes=C,S'
GXKR='g5 ckpt: m21 ran, end=eof_restart, t=212 rows [ok]'
gxw "ckpt ok" "$GXKR
g5 ckpt: m21 tape and M classes equal [ok]" gx_judge_ckpt "$T/gx.ck.run" "$T/gx.ck.cmp"
gxw "ckpt tag" "$GXKR
g5 ckpt [FAIL: T tape]
  gline: -" gx_judge_ckpt "$T/gx.ck.run" "$T/gx.ck.tag"
gxw "ckpt kc_run exit" "g5 ckpt [FAIL: kc_run exit 4: ToolHead._flush_handler: main state: plan 3]" gx_judge_ckpt "$T/gx.ck.run4" "$T/gx.ck.cmp"
gxw "ckpt end" "g5 ckpt [FAIL: m21 ended error_exit, expected eof_restart]" gx_judge_ckpt "$T/gx.ck.runerr" "$T/gx.ck.cmp"   # kc_run exit 0, compare equal: the end alone fails
gxw "ckpt pass line" "$GXKR
g5 ckpt [FAIL: ckpt pass line is kc_cmp: PASS channels=m,t classes=C,S]" gx_judge_ckpt "$T/gx.ck.run" "$T/gx.ck.pass"   # refcls says C
# plan 3 final review (gate, g5_lib.sh:634): stage ckpt clears its output directory before kc_run, as g5_run.sh clears <out>/<id> (kc_run only
# creates --out, and g5_cmp.sh copies the whole <got-root>/m21 into the compare, so a file of an earlier run under the same prefix would be compared
# as this build's). The run string that gx_ckpt sends is run by sh in a scratch build directory, with a stub kc_run that writes m.jsonl alone (a
# build that stopped writing the tape), over an out directory that still holds the t.tape.jsonl of an earlier run; the canned compare job prints
# what it would copy, then hands the judge the m21 block above.
mkdir -p "$T/gxck/build" "$T/gxck/work/zz-g5-ckout/m21"
printf '%s\n' '#!/bin/sh' 'while [ $# -gt 0 ]; do if [ "$1" = --out ]; then o=$2; fi; shift; done' 'mkdir -p "$o" && echo "{}" > "$o/m.jsonl"' \
	'echo "kc_run: m21 run done: end=eof_restart virtual_end=5 lines=1 m=21 m2=0 s=0 t=212 k=0 e=0"' > "$T/gxck/build/kc_run"
chmod +x "$T/gxck/build/kc_run"
echo stale > "$T/gxck/work/zz-g5-ckout/m21/t.tape.jsonl"
gx_ckclear_probe() {
	gx_jt() { (cd "$T/gxck/build" && HOSTSRC=$T/gxck/src sh -c "$4") > "$LOG/$2.lines" 2>&1; echo $? > "$LOG/$2.rc"; }
	gx_nj() { echo "got m21: $(cd "$GX_CKOUT/m21" && LC_ALL=C ls -A | paste -sd' ' -)"; cp "$T/gx.ck.cmp" "$LOG/$1.lines"; echo 0 > "$LOG/$1.rc"; }
	gx_ckpt
}
GXE='GX_CL=$T/gxck' gxw "ckpt out dir cleared before the run" "got m21: m.jsonl
$GXKR
g5 ckpt: m21 tape and M classes equal [ok]" gx_ckclear_probe
# plan 3 gate fix (the B.22 concern: the trap of Changes 79 in the verdict checks of the compare judges, with the fixture rule of Changes 118):
# gx_judge_cmp_id and gx_judge_ckpt count the verdict line with grep -c, never test it with grep -q. Under the set -uo pipefail of kc_gate.sh,
# `printf '%s\n' "$block" | grep -qxF "$verdict"` lets grep exit at the verdict while bash's builtin printf is still writing the block (it writes a
# multi-line block in several write() calls), so printf dies by SIGPIPE (141) and a passing compare reads "[FAIL: pass line is <the verdict
# itself>]" (fs0899 of the B.22 G7 run: 275 bytes, the verdict in write 7 of 8, 1 judgement in about 3,100). Here the verdict is the FIRST
# line of a block of 1.5 times twice the pipe capacity (16 pages): grep exits after one read of at most one pipe-full, and printf cannot put the rest
# into the pipe before that, so the grep -q line fails every time (and a count reads the whole pipe).
GXPP=$(( 32 * $(getconf PAGESIZE 2> /dev/null || echo 4096) ))   # twice the default pipe capacity: 128 KiB with 4 KiB pages
printf -v GXBB "$GXCL\n%.0s" $(seq $(( GXPP / 64 )))   # the four channel lines of the m01 block (96 bytes) repeated: 1.5 times GXPP
gxcb "$T/gx.cmp.big" fm0001 body="$GXCV"$'\n'"${GXBB%$'\n'}"
gx_big_probe() { local out; out=$(gx_judge_cmp_id "$T/gx.cmp.big" fm0001 fz); echo "rc=$? out=$out"; }   # inside $( ) as gx_judge_fzcmp calls it
gxw "cmp verdict on top of a long block" "rc=0 out=" gx_big_probe
printf -v GXBB 'kc_cmp t tape 212/212 [ok]\nkc_cmp m C 21/21 [ok]\n%.0s' $(seq $(( GXPP / 32 )))   # 49 bytes repeated: 1.5 times GXPP
gxcb "$T/gx.ck.big" m21 refcls=C kcmp=- body='kc_cmp: PASS channels=m,t classes=C'$'\n'"${GXBB%$'\n'}"
gxw "ckpt verdict on top of a long block" "$GXKR
g5 ckpt: m21 tape and M classes equal [ok]" gx_judge_ckpt "$T/gx.ck.run" "$T/gx.ck.big"
# the same check of g4_judge_cmp_id (plan 3 gate fix 2, contract entry 157: g4.sh counts its verdict line too), under g4_t's set -uo pipefail and
# called as g4_judge_compare calls it (its status and its last line decide): the verdict on the first line of the m01 block, then its channel lines
printf -v GXBB "${G4CM_M01B%"$G4CM_V1"}%.0s" $(seq $(( GXPP / 96 )))   # the six channel lines of the m01 block (154 bytes) repeated: 1.6 times GXPP
g4cmblk m01 "$G4CM_V1"$'\n'"${GXBB%$'\n'}" 0 "$G4CM_M01M" "$G4CM_M01L" > "$T/cm.big"
g4_big_probe() { local out; out=$(g4_judge_cmp_id "$T/cm.big" m01); echo "rc=$? last=${out##*$'\n'}"; }
g4w "compare verdict on top of a long block" "rc=0 last=g4 compare m01 [ok]" g4_big_probe

# plan 3 gate track G.6 (contract 8.2 row 6, 4.6, 8.4; Changes 59): the run judge gx_judge_run of stage 6 over canned g5_run.sh output (the last
# stdout lines of kc_run as 4.6 gives them); one fixture per FAIL row, the KC_IDS rows are G.1's (gx_ids).
#   gxrk <file> <id> <rc> <text after "kc_run: <id> "> <expect.end>   appends the run, expect and san lines of one id (the inputs line first when
#                                                                       <file> is new), as g5_run.sh prints them
GXRD='run done: end=eof_restart virtual_end=5 lines=4 m=30 m2=0 s=4 t=212 k=3 e=88'
gxrk() {
	[ -f "$1" ] || echo "inputs /in" > "$1"
	printf 'run %s rc=%s kc_run: %s %s\nexpect %s %s\nsan %s 0\n' "$2" "$3" "$2" "$4" "$2" "$5" "$2" >> "$1"
}
rm -f "$T"/gx.run.*
gxrk "$T/gx.run.ok" m01 0 "$GXRD" eof_restart; gxrk "$T/gx.run.ok" m02 0 "$GXRD" eof_restart
gxrk "$T/gx.run.x5" m01 5 "FAIL: virtual time limit" eof_restart; gxrk "$T/gx.run.x5" m02 0 "$GXRD" eof_restart
gxrk "$T/gx.run.end" m01 4 "${GXRD/end=eof_restart/end=error_exit}" eof_restart
gxrk "$T/gx.run.err" m24 0 "run done: end=error_exit virtual_end=5 lines=6 m=21 m2=0 s=6 t=40 k=1 e=88" error_exit
gxrk "$T/gx.run.one" m01 0 "$GXRD" eof_restart
gxrk "$T/gx.run.dup" m01 0 "$GXRD" eof_restart; gxrk "$T/gx.run.dup" m01 0 "$GXRD" eof_restart
gxrk "$T/gx.run.np" m01 4 "FAIL: MotionReport.shutdown: plan 4" eof_restart
gxrk "$T/gx.run.endk" m01 4 "FAIL: ended error_exit, expected eof_restart" eof_restart   # the line kc_run prints on an other end (Changes 17)
gxrk "$T/gx.run.endn" m01 4 "FAIL: ended eof_restart, expected error_exit" -   # no expect.end read: kc_run's own
gxw "run ok" "g5 run m01: end=eof_restart lines=4 s=4 t=212 [ok]
g5 run m02: end=eof_restart lines=4 s=4 t=212 [ok]" gx_judge_run "$T/gx.run.ok" m01 m02
gxw "run exit 5" "g5 run m01 [FAIL: kc_run exit 5: virtual time limit]" gx_judge_run "$T/gx.run.x5" m01   # the m02 lines are not judged
gxw "run ended otherwise" "g5 run m01 [FAIL: m01 ended error_exit, expected eof_restart]" gx_judge_run "$T/gx.run.end" m01
gxw "run ended otherwise, kc_run shape" "g5 run m01 [FAIL: m01 ended error_exit, expected eof_restart]" gx_judge_run "$T/gx.run.endk" m01
gxw "run ended otherwise, no expect" "g5 run m01 [FAIL: m01 ended eof_restart, expected error_exit]" gx_judge_run "$T/gx.run.endn" m01
gxw "run expected error_exit" "g5 run m24: end=error_exit lines=6 s=6 t=40 [ok]" gx_judge_run "$T/gx.run.err" m24
gxw "run not a scenario" "g5 run [FAIL: 1 scenarios ran, expected 2]" gx_judge_run "$T/gx.run.one" m01 m02   # g5_run.sh prints nothing for a spec it cannot find
gxw "run duplicate" "g5 run [FAIL: 1 scenarios ran, expected 2]" gx_judge_run "$T/gx.run.dup" m01 m02   # distinct ids
gxw "run NotPorted" "g5 run m01 [FAIL: kc_run exit 4: MotionReport.shutdown: plan 4]" gx_judge_run "$T/gx.run.np" m01

# plan 3 gate track G.7 (contract 8.2 row 7, 8.1, 5.3; Changes 61): the canary judge gx_judge_canary over the five lines of g5_cmp.sh --canary (one
# fixture per criterion, the T criterion twice: a mutation that passes, and a T FAIL without the gline: line of PH9), and the compare judge
# gx_judge_compare of stage 7 (canary first, the per-id judge of G.4, the count line, the K summary [info] that never decides and survives a FAIL).
#   gxcan <file> [<line> <replacement>]   the five canary lines of a sound comparator, with <line> replaced by <replacement>
GXCAN='canary self rc=0 tag=-
canary tmut rc=1 tag=yes gline=yes
canary sframe rc=1 tag=yes
canary slisted rc=1 tag=yes
canary sunlisted rc=0 tag=-'
gxcan() {
	if [ $# -ge 3 ]; then printf '%s\n' "${GXCAN/"$2"/$3}" > "$1"; else printf '%s\n' "$GXCAN" > "$1"; fi
}
GXCANOK='g5 compare canary: self-compare pass, T mutation rejected, S framing and listed-object mutations rejected, unlisted-object mutation accepted [ok]'
gxcan "$T/gx.can.ok"
gxcan "$T/gx.can.self" 'canary self rc=0 tag=-' 'canary self rc=1 tag=no'
gxcan "$T/gx.can.t0" 'canary tmut rc=1 tag=yes gline=yes' 'canary tmut rc=0 tag=- gline=no'
gxcan "$T/gx.can.tg" 'canary tmut rc=1 tag=yes gline=yes' 'canary tmut rc=1 tag=yes gline=no'
gxcan "$T/gx.can.sl" 'canary slisted rc=1 tag=yes' 'canary slisted rc=0 tag=-'
gxcan "$T/gx.can.su" 'canary sunlisted rc=0 tag=-' 'canary sunlisted rc=1 tag=yes'
gxw "canary ok" "$GXCANOK" gx_judge_canary "$T/gx.can.ok"
gxw "canary self" "g5 compare canary [FAIL: self-compare]" gx_judge_canary "$T/gx.can.self"
gxw "canary T" "g5 compare canary [FAIL: T mutation]" gx_judge_canary "$T/gx.can.t0"
gxw "canary T gline" "g5 compare canary [FAIL: T mutation]" gx_judge_canary "$T/gx.can.tg"   # a T FAIL without the gline: line of PH9
gxw "canary S" "g5 compare canary [FAIL: S mutation]" gx_judge_canary "$T/gx.can.sl"   # the projection does not see the listed object (G16)
gxw "canary unlisted" "g5 compare canary [FAIL: unlisted mutation]" gx_judge_canary "$T/gx.can.su"
# the job output of stage 7: the canary lines, then the blocks of m01 and m02 (gxcb of G.4)
gxcb "$T/gx.cmpa.m01" m01
gxcb "$T/gx.cmpa.m02" m02
gxcb "$T/gx.cmpa.m02k" m02 kcmp=1
gxcb "$T/gx.cmpa.m02t" m02 rc=1 body='kc_cmp t [FAIL: T tape]\n  gline: 3'
cat "$T/gx.can.ok" "$T/gx.cmpa.m01" "$T/gx.cmpa.m02" > "$T/gx.cmpall.ok"
cat "$T/gx.can.ok" "$T/gx.cmpa.m01" "$T/gx.cmpa.m02k" > "$T/gx.cmpall.k"
cat "$T/gx.can.ok" "$T/gx.cmpa.m01" "$T/gx.cmpa.m02t" > "$T/gx.cmpall.one"
cat "$T/gx.can.t0" "$T/gx.cmpa.m01" "$T/gx.cmpa.m02" > "$T/gx.cmpall.can"
gxw "compare ok" "$GXCANOK
$GXCP
g5 compare m01 [ok]
$GXCP
g5 compare m02 [ok]
g5 compare: 2 of 2 scenarios equal [ok]
g5 compare k: 2 of 2 scenarios equal on K [info]" gx_judge_compare "$T/gx.cmpall.ok" m01 m02
gxw "compare k difference" "$GXCANOK
$GXCP
g5 compare m01 [ok]
$GXCP
g5 compare m02 [ok]
g5 compare: 2 of 2 scenarios equal [ok]
g5 compare k: 1 of 2 scenarios equal on K (first difference: m02) [info]" gx_judge_compare "$T/gx.cmpall.k" m01 m02   # K never decides (D32)
gxw "compare one failing" "$GXCANOK
$GXCP
g5 compare m01 [ok]
kc_cmp t [FAIL: T tape]
  gline: 3
g5 compare m02 [FAIL: T tape]
g5 compare [FAIL: 1 of 2 scenarios equal]
g5 compare k: 2 of 2 scenarios equal on K [info]" gx_judge_compare "$T/gx.cmpall.one" m01 m02   # the K summary stays after a FAIL
gxw "compare canary stops" "g5 compare canary [FAIL: T mutation]" gx_judge_compare "$T/gx.cmpall.can" m01 m02   # nothing else printed

# plan 3 gate track G.8 (contract 8.2 row 9, 2.4, 8.4; Changes 59): the judges of stage 9 over canned job lines, the unit part on g4's san.* files
# with kc_p4_tests (gx_judge_san_unit), the kc_run part on the sanitized g5_run.sh job (gx_judge_san_run: its same count is over s.jsonl and
# t.tape.jsonl against the plain run of stage run); one fixture per FAIL row.
#   gxsr <file> <same of m01> <same of m17>   the sanitized run job over m01 and m17: asan-init kc_run 9, both runs exit 0 with no sanitizer line
printf 'asan-init kc_p4_tests 3\nok   p4t0_x\n12 passed, 0 failed, 0 skipped\n' > "$T/gx.su.ok"
printf 'asan-init kc_p4_tests 0\nok   p4t0_x\n12 passed, 0 failed, 0 skipped\n' > "$T/gx.su.noinit"
printf 'asan-init kc_p4_tests 3\n==1==ERROR: AddressSanitizer: heap-use-after-free\nok   p4t0_x\n12 passed, 0 failed, 0 skipped\n' > "$T/gx.su.report"
printf 'asan-init kc_p4_tests 3\nx.cpp:3:5: runtime error: signed integer overflow\n12 passed, 0 failed, 0 skipped\n' > "$T/gx.su.ubsan"
printf 'asan-init kc_p4_tests 3\nok   p4t0_x\n0 passed, 0 failed, 0 skipped\n' > "$T/gx.su.zero"
gxsr() {
	{
		printf 'asan-init kc_run 9\ninputs /in\n'
		printf 'run m01 rc=0 kc_run: m01 %s\nexpect m01 eof_restart\nsan m01 0\nsame m01 %s\n' "$GXRD" "$2"
		printf 'run m17 rc=0 kc_run: m17 %s\nexpect m17 eof_restart\nsan m17 0\nsame m17 %s\n' "$GXRD" "$3"
	} > "$1"
}
gxsr "$T/gx.sr.ok" 0 0
gxsr "$T/gx.sr.diff" 0 1
gxsr "$T/gx.sr.noplain" -1 0
gxw "san unit ok" "g5 san unit: 12 passed, 0 failed, 0 skipped [ok]" gx_judge_san_unit "$T/gx.su.ok"
gxw "san unit no init" "g5 san [FAIL: san no __asan_init in kc_p4_tests]" gx_judge_san_unit "$T/gx.su.noinit"
gxw "san unit report" "g5 san [FAIL: san report: ==1==ERROR: AddressSanitizer: heap-use-after-free]" gx_judge_san_unit "$T/gx.su.report"
gxw "san unit ubsan" "g5 san [FAIL: san report: x.cpp:3:5: runtime error: signed integer overflow]" gx_judge_san_unit "$T/gx.su.ubsan"
gxw "san unit zero" "g5 san [FAIL: san unit summary '0 passed, 0 failed, 0 skipped']" gx_judge_san_unit "$T/gx.su.zero"
gxw "san run ok" "g5 san run m01 [ok]
g5 san run m17 [ok]" gx_judge_san_run "$T/gx.sr.ok" m01 m17
gxw "san run differs" "g5 san [FAIL: san run m17: s or t differs from the plain run]" gx_judge_san_run "$T/gx.sr.diff" m17   # same m17 1
gxw "san run no plain" "g5 san [FAIL: san run m01: no plain run output]" gx_judge_san_run "$T/gx.sr.noplain" m01   # same m01 -1

# plan 3 gate track G.9 (contract 5.6, 8.2 row 8, 8.3; Changes 59): the judges of the first two steps of the fuzz stage over canned g5_fuzz.sh
# output, gx_judge_fzref over the RESULT lines of the reference shards (kc_fuzz_ref.sh) and gx_judge_fzdet over the detres and det lines of the
# determinism job; one fixture per FAIL row. The surf fixtures set GX_FUZZ=surf GX_TAG=g7 by hand (G.14 defines g7_tab, then GXG=7 finds them).
#   gxfd <file> [<line> <replacement>]...   the determinism job of a sound core: 20 "detres a" and 20 "detres b" lines (fm0001-fm0020, rc=0
#                                            end=eof_restart), then 20 "det <id> rc=0 tag=- pass=yes"; each <line> replaced, an empty replacement
#                                            removes it
printf 'RESULT fm%04d rc=0 end=eof_restart ms=660 pi=-\n' $(seq 1 1000) > "$T/gx.fz.ok"
printf 'RESULT fm0001 rc=0 end=eof_restart ms=660 pi=-\nRESULT fm0007 rc=3 end=error_exit ms=660 pi=-\n' > "$T/gx.fz.ended"
{ printf 'RESULT fm%04d rc=0 end=eof_restart ms=660 pi=-\n' $(seq 1 999); echo 'RESULT fm0999 rc=0 end=eof_restart ms=660 pi=-'; } > "$T/gx.fz.short"
printf 'RESULT fs%04d rc=0 end=eof_restart ms=660 pi=ok\n' $(seq 1 1000) > "$T/gx.fs.ok"
printf 'RESULT fs0001 rc=0 end=eof_restart ms=660 pi=ok\nRESULT fs0003 rc=0 end=eof_restart ms=660 pi=-\n' > "$T/gx.fs.nohome"
gxfd() {
	local f=$1 txt
	shift
	txt=$(printf 'detres a RESULT fm%04d rc=0 end=eof_restart ms=660 pi=-\n' $(seq 1 20); printf 'detres b RESULT fm%04d rc=0 end=eof_restart ms=660 pi=-\n' $(seq 1 20); printf 'det fm%04d rc=0 tag=- pass=yes\n' $(seq 1 20))
	while [ $# -ge 2 ]; do
		txt=${txt/"$1"/$2}
		shift 2
	done
	printf '%s\n' "$txt" | sed '/^$/d' > "$f"
}
gxfd "$T/gx.det.ok"
gxfd "$T/gx.det.tag" 'det fm0004 rc=0 tag=- pass=yes' 'det fm0004 rc=1 tag=S status pass=no'
gxfd "$T/gx.det.short" 'detres a RESULT fm0011 rc=0 end=eof_restart ms=660 pi=-' '' 'detres b RESULT fm0011 rc=0 end=eof_restart ms=660 pi=-' '' 'det fm0011 rc=0 tag=- pass=yes' ''
gxfd "$T/gx.det.x4" 'det fm0004 rc=0 tag=- pass=yes' 'det fm0004 rc=4 tag=- pass=no'
gxfd "$T/gx.det.nob" 'det fm0009 rc=0 tag=- pass=yes' 'det fm0009 rc=4 tag=- pass=no'
gxfd "$T/gx.det.nopass" 'det fm0004 rc=0 tag=- pass=yes' 'det fm0004 rc=0 tag=- pass=no'
gxfd "$T/gx.det.run" 'detres b RESULT fm0009 rc=0 end=eof_restart' 'detres b RESULT fm0009 rc=3 end=error_exit' 'det fm0009 rc=0 tag=- pass=yes' 'det fm0009 rc=4 tag=- pass=no'
gxw "fz ref ok" "g5 fuzz reference: 1000 programs, 0 failed [ok]" gx_judge_fzref "$T/gx.fz.ok"
gxw "fz ref ended" "g5 fuzz fm0007 [FAIL: reference ended error_exit]" gx_judge_fzref "$T/gx.fz.ended"   # rc=3 end=error_exit; "-" when no end
gxw "fz ref short" "g5 fuzz [FAIL: 999 programs, expected 1000]" gx_judge_fzref "$T/gx.fz.short"   # a repeated id does not count twice
GXE="GX_FUZZ=surf GX_TAG=g7" gxw "fz surf ok" "g7 fuzz reference: 1000 programs, 1000 homes, 0 failed [ok]" gx_judge_fzref "$T/gx.fs.ok"   # pi=ok on every line
GXE="GX_FUZZ=surf GX_TAG=g7" gxw "fz surf no home" "g7 fuzz fs0003 [FAIL: fs0003 has no home]" gx_judge_fzref "$T/gx.fs.nohome"   # pi=-
gxw "fz det ok" "g5 fuzz determinism: 20 programs rerun, equal on m t s [ok]" gx_judge_fzdet "$T/gx.det.ok"
gxw "fz det tag" "g5 fuzz [FAIL: fuzz determinism fm0004 S status]" gx_judge_fzdet "$T/gx.det.tag"
gxw "fz det short" "g5 fuzz [FAIL: fuzz determinism 19 of 20 programs compared]" gx_judge_fzdet "$T/gx.det.short"   # the lines of fm0011 are absent: no per-id FAIL line precedes the count line
gxw "fz det exit 4 no tag" "g5 fuzz [FAIL: fuzz determinism fm0004 exit 4]" gx_judge_fzdet "$T/gx.det.x4"   # det fm0004 rc=4 tag=- pass=no: a kc_cmp exit with no FAIL tag
gxw "fz det missing second dir" "g5 fuzz [FAIL: fuzz determinism fm0009 exit 4]" gx_judge_fzdet "$T/gx.det.nob"   # b/fm0009 missing: only the det line (rc=4) is canned; its detres b line is the next fixture
gxw "fz det no pass line" "g5 fuzz [FAIL: fuzz determinism fm0004 no pass line]" gx_judge_fzdet "$T/gx.det.nopass"   # det fm0004 rc=0 tag=- pass=no
gxw "fz det reference run" "g5 fuzz [FAIL: fuzz determinism run b fm0009 ended error_exit rc=3]" gx_judge_fzdet "$T/gx.det.run"   # reported before the det line's exit 4

# plan 3 gate track G.10 (contract 8.2 row 8, 8.3, 2.4; G9; Changes 59): the judges of the last two steps of the fuzz stage, gx_judge_fzrun over the
# run lines of the kc_run batch (g5_run.sh) and gx_judge_fzcmp over the compare blocks of the compare shards (g5_cmp.sh --no-k --all, the blocks
# built by gxcb of G.4); one fixture per FAIL row, PROGRAMS overridden to 2 (GXP=2) so that the canned files stay short. The failing program is
# canned in a second file, as the second of the four job files.
fzr() { printf 'run %s rc=0 kc_run: %s run done: end=eof_restart virtual_end=5 lines=40 m=30 m2=0 s=40 t=212 k=3 e=88\nexpect %s eof_restart\nsan %s 0\n' "$1" "$1" "$1" "$1"; }
{ echo "inputs /canned/inputs"; fzr fm0001; fzr fm0002; } > "$T/gx.fr.ok"
{ echo "inputs /canned/inputs"; fzr fm0001; } > "$T/gx.fr.1"
printf 'inputs /canned/inputs\nrun fm0002 rc=4 kc_run: fm0002 FAIL: MotionReport.shutdown: plan 4\nexpect fm0002 eof_restart\nsan fm0002 0\n' > "$T/gx.fr.exit"
printf 'inputs /canned/inputs\nrun fm0002 rc=4 kc_run: fm0002 FAIL: ended error_exit, expected eof_restart\nexpect fm0002 eof_restart\nsan fm0002 0\n' > "$T/gx.fr.ended"
gxcb "$T/gx.fc.1" fm0001 kcmp=-
gxcb "$T/gx.fc.2" fm0002 kcmp=-
cat "$T/gx.fc.1" "$T/gx.fc.2" > "$T/gx.fc.ok"
gxcb "$T/gx.fc.tag" fm0002 kcmp=- rc=1 body='kc_cmp s [FAIL: S status]'
gxcb "$T/gx.fc.n0" fm0002 kcmp=- body="$GXC0\n$GXCV"
gxcb "$T/gx.fc.end" fm0002 kcmp=- meta="end=error_exit virtual_end=5"
GXP=2 gxw "fz run ok" "g5 fuzz run: 2 programs [ok]" gx_judge_fzrun "$T/gx.fr.ok"
GXP=2 gxw "fz run exit" "g5 fuzz fm0002 [FAIL: kc_run exit 4: MotionReport.shutdown: plan 4]" gx_judge_fzrun "$T/gx.fr.1" "$T/gx.fr.exit"
GXP=2 gxw "fz run ended" "g5 fuzz fm0002 [FAIL: ended error_exit, expected eof_restart]" gx_judge_fzrun "$T/gx.fr.1" "$T/gx.fr.ended"   # kc_run's shape of an other end
GXP=2 gxw "fz run short" "g5 fuzz [FAIL: 1 programs, expected 2]" gx_judge_fzrun "$T/gx.fr.1" "$T/gx.fr.1"   # Changes 59: fm0002 has no run line (g5_run.sh prints nothing for a missing spec); the repeated file does not count twice
GXP=2 gxw "fz cmp ok" "g5 fuzz compare: 2 of 2 programs equal [ok]" gx_judge_fzcmp "$T/gx.fc.ok"
GXP=2 gxw "fz cmp short" "g5 fuzz [FAIL: 1 programs, expected 2]" gx_judge_fzcmp "$T/gx.fc.1" "$T/gx.fc.1"   # Changes 59: fm0002 has no block (g5_cmp.sh --all skips a ref without s.jsonl); the repeated file does not count twice
GXP=2 gxw "fz cmp tag" "kc_cmp s [FAIL: S status]
g5 fuzz fm0002 [FAIL: S status]
g5 fuzz compare [FAIL: fuzz compare 1 of 2 programs equal]" gx_judge_fzcmp "$T/gx.fc.1" "$T/gx.fc.tag"
GXP=2 gxw "fz cmp n0" "g5 fuzz fm0002 [FAIL: t n=0]
g5 fuzz compare [FAIL: fuzz compare 1 of 2 programs equal]" gx_judge_fzcmp "$T/gx.fc.1" "$T/gx.fc.n0"
GXP=2 gxw "fz cmp end" "g5 fuzz fm0002 [FAIL: end error_exit, reference eof_restart]
g5 fuzz compare [FAIL: fuzz compare 1 of 2 programs equal]" gx_judge_fzcmp "$T/gx.fc.1" "$T/gx.fc.end"

# plan 3 gate track G.12 (contract 8.3, 8.1, 8.4, 6.3, D31; Changes 149): the table g6_tab of g6.sh and the T-class rule of gx_judge_cmp_id. The
# literal pins of 8.3: the G6 --s-objects list, the four probe overrides h07-h10 and that no other G6 scenario has one (the G5 list and its
# no-override pin are G.1's, the G7 ones G.14's); the table pins of 8.1; the pi, compare and canary lines with the g6 tag; the T-class rule (every
# T<n> class of the reference's self-compare needs a printed "kc_cmp m T<n> <c>/<c> [ok]" line, checked after the verdict line); the hand-off and
# unit partial notes of a branch.
GXG=6 gxw "g6 default list" "toolhead,gcode_move,extruder,query_endstops" gx_sobj h01
for gxid in h07 h08 h09 h10; do
	GXG=6 gxw "g6 probe list $gxid" "toolhead,gcode_move,extruder,query_endstops,probe" gx_sobj "$gxid"
done
GXG=6 gxw "g6 no other override" "h07 h08 h09 h10" gxdiff
GXG=6 gxw "g6 groups" "p4t0 p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom" gxv GX_GROUPS
printf 'pi h%02d rc=0\n' $(seq 1 10) > "$T/gx.pi6.ok"
GXG=6 gxw "g6 pi line" "g6 pi: 10 private homes built [ok]" gx_judge_pi "$T/gx.pi6.ok" 10
# h01 of a homing scenario: two trsync classes T1 and T2 in the reference; the missing case drops the line of T2 while the verdict still names it
GX6L='kc_cmp m C 12/12 [ok]\nkc_cmp m S 4/4 [ok]\nkc_cmp m T1 30/30 [ok]\nkc_cmp m T2 3/3 [ok]\nkc_cmp t tape 180/180 [ok]\nkc_cmp s status 4/4 [ok]'
GX6V='kc_cmp: PASS channels=m,t,s classes=C,S,T1,T2 s-objects=toolhead,gcode_move,extruder,query_endstops'
GX6M=$(printf '%b' "$GX6L" | grep -v ' T2 ')
GX6L7='kc_cmp m C 12/12 [ok]\nkc_cmp m S 6/6 [ok]\nkc_cmp m T1 41/41 [ok]\nkc_cmp t tape 230/230 [ok]\nkc_cmp s status 6/6 [ok]'
GX6V7='kc_cmp: PASS channels=m,t,s classes=C,S,T1 s-objects=toolhead,gcode_move,extruder,query_endstops,probe'
gxcb "$T/gx.t.ok" h01 refcls=C,S,T1,T2 body="$GX6L\n$GX6V"
gxcb "$T/gx.t.miss" h01 refcls=C,S,T1,T2 body="$GX6M\n$GX6V"
gxcb "$T/gx.t.h07" h07 refcls=C,S,T1 body="$GX6L7\n$GX6V7"
GXG=6 gxw "g6 T class ok" "$(printf '%b\n%s' "$GX6L" "$GX6V")
g6 compare h01 [ok]" gx_judge_cmp_id "$T/gx.t.ok" h01 scn
GXG=6 gxw "g6 T class missing" "$GX6M
$GX6V
g6 compare h01 [FAIL: h01 no T class]" gx_judge_cmp_id "$T/gx.t.miss" h01 scn
gxcan "$T/gx.can6.ok"
cat "$T/gx.can6.ok" "$T/gx.t.ok" "$T/gx.t.h07" > "$T/gx.cmp6.ok"
GX6CAN='g6 compare canary: self-compare pass, T mutation rejected, S framing and listed-object mutations rejected, unlisted-object mutation accepted [ok]'
GXN=2 GXG=6 gxw "g6 compare line" "$GX6CAN
$(printf '%b\n%s' "$GX6L" "$GX6V")
g6 compare h01 [ok]
$(printf '%b\n%s' "$GX6L7" "$GX6V7")
g6 compare h07 [ok]
g6 compare: 2 of 2 scenarios equal [ok]
g6 compare k: 2 of 2 scenarios equal on K [info]" gx_judge_compare "$T/gx.cmp6.ok" h01 h07   # h07 with the probe list (D31)
GXG=6 gxw "g6 canary line" "$GX6CAN" gx_judge_canary "$T/gx.can6.ok"
GXG=6 gxw "g6 san ids" "h01 h07" gxv GX_SAN_IDS
GXG=6 gxw "g6 ids" "h01 h02 h03 h04 h05 h06 h07 h08 h09 h10" gxv GX_IDS
GXG=6 gxw "g6 canary" "h01:query_endstops:idle_timeout" gxv GX_CANARY
GXG=6 gxw "g6 need" "HO-B" gxv GX_NEED
GXG=6 gxw "g6 branch needs" "partial note: g6 run needs HO-B (cross-track stage not run on a branch) [ok]" gxb s4-hom gx_need HO-B run
GXG=6 gxw "g6 unit partial" "partial note: g6 unit needs p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom (cross-track stage not run on a branch) [ok]" gxb s4-gate gx_unit_partial   # on s4-gate only p4t0 is judged

# plan 3 gate track G.14 (contract 8.3, 8.1, 8.4, 6.4, 5.6, D28, D31; Changes 149): the table g7_tab of g7.sh and the surf paths of the shared
# judges under the g7 tag. The literal pins of 8.3: the G7 --s-objects list over the nine ids without an override (one check), the three
# overrides p01 probe, p09 cfg and p12 exclude_object, and that no other G7 scenario has one (the G5 and G6 pins are G.1's and G.12's); the
# inputs judge with the family surf against an invented surf drop pin of 5 seeds (the real pins of lib.sh are not read here; the dropped case
# matches the moves pin and differs from the surf pin, so the judge must read the pin of its family); the pi, fuzz and canary lines with the g7
# tag, the fuzz run and compare judges at the full GX_PROGRAMS of 1000 over the surf ids fs<seed> in four job files; the hand-off note of a
# branch; the table pins of 8.1. The 1000-program compare replaces the per-program judge gx_judge_cmp_id by a stand-in that only checks the mode
# fz (the real one spawns about twenty processes per program, a minute of the 2-core laptop for 1000): what it pins is the count over four job
# files and the g7 tag; the real per-program judge with the G7 list in mode fz runs in the G7 full-run fixture above (eight programs), and its
# FAIL rows are G.4's and G.10's.
for p in p02 p03 p04 p05 p06 p07 p08 p10 p11; do out=$(GXG=7 gxt gx_sobj $p 2>&1); [ "$out" = "toolhead,gcode_move,extruder,bed_mesh" ] || die "gx g7 default list: got '$out'"; done; pass   # one check over the nine ids without an override
GXG=7 gxw "g7 p01" "toolhead,gcode_move,extruder,bed_mesh,probe" gx_sobj p01
GXG=7 gxw "g7 p09" "toolhead,gcode_move,extruder,bed_mesh,cfg" gx_sobj p09
GXG=7 gxw "g7 p12" "toolhead,gcode_move,extruder,bed_mesh,exclude_object" gx_sobj p12
GXG=7 gxw "g7 overrides" "p01 p09 p12" gxdiff
GXG=7 gxw "g7 groups" "p4t0 p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom p4msh" gxv GX_GROUPS
GXB64=$(printf 'b%.0s' $(seq 64))
GXPIN7="KC_FUZZ_DROPPED_SURF_N=5 KC_FUZZ_DROPPED_SURF_SHA=$GXA KC_FUZZ_DROPPED_MOVES_N=5 KC_FUZZ_DROPPED_MOVES_SHA=$GXB64"
gx_in "$T/gx.in7.ok" 'p01\np02' "$GXMOK" "" "check rc=0 kc_fuzz_surf: ok (1000 seeds)\ndropped n=5 sha=$GXA"
gx_in "$T/gx.in7.ds" 'p01\np02' "$GXMOK" "" "check rc=0 kc_fuzz_surf: ok (1000 seeds)\ndropped n=5 sha=$GXB64"
GXN=2 GXG=7 GXE=$GXPIN7 gxw "g7 inputs surf" "g7 inputs: 2 scenarios [ok]
g7 inputs: manifest check, 0 unkeyed 0 missing 0 stale [ok]
g7 inputs: 2 references hold s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl [ok]
g7 inputs: fuzz surf: 1000 seeds, generator deterministic [ok]
g7 inputs: fuzz surf: 5 dropped seeds match the pin [ok]" gx_judge_inputs "$T/gx.in7.ok" surf    # pins KC_FUZZ_DROPPED_SURF_N=5 and _SHA
GXN=2 GXG=7 GXE=$GXPIN7 gxw "g7 inputs dropped" "g7 inputs [FAIL: dropped seeds changed after Task 0]" gx_judge_inputs "$T/gx.in7.ds" surf   # the sha of the moves pin, not of the surf pin
printf 'pi p%02d rc=0\n' $(seq 1 12) > "$T/gx.pi7.ok"
GXG=7 gxw "g7 pi line" "g7 pi: 12 private homes built [ok]" gx_judge_pi "$T/gx.pi7.ok" 12
# the four job files of the kc_run batch and of the compare shards: job j holds the programs fs<250j+1> to fs<250j+250>
for gxj in 0 1 2 3; do
	awk -v a=$((250 * gxj + 1)) -v b=$((250 * gxj + 250)) 'BEGIN {
		print "inputs /canned/inputs"
		for (i = a; i <= b; i++) {
			id = sprintf("fs%04d", i)
			print "run " id " rc=0 kc_run: " id " run done: end=eof_restart virtual_end=5 lines=40 m=30 m2=0 s=40 t=212 k=3 e=88"
			print "expect " id " eof_restart"
			print "san " id " 0"
		}
	}' > "$T/gx.fr7.$gxj"
	awk -v a=$((250 * gxj + 1)) -v b=$((250 * gxj + 250)) 'BEGIN { for (i = a; i <= b; i++) printf "refcls fs%04d C,S\n", i }' > "$T/gx.fc7.$gxj"
done
GXG=7 gxw "g7 fuzz run" "g7 fuzz run: 1000 programs [ok]" gx_judge_fzrun "$T/gx.fr7.0" "$T/gx.fr7.1" "$T/gx.fr7.2" "$T/gx.fr7.3"
GXG=7 GXE='gx_judge_cmp_id() { [ "$3" = fz ]; }' gxw "g7 fuzz compare" "g7 fuzz compare: 1000 of 1000 programs equal [ok]" gx_judge_fzcmp "$T/gx.fc7.0" "$T/gx.fc7.1" "$T/gx.fc7.2" "$T/gx.fc7.3"
gxfd "$T/gx.det7.fm"
sed 's/fm\([0-9][0-9]*\)/fs\1/g; s/pi=-$/pi=ok/' "$T/gx.det7.fm" > "$T/gx.det7.ok"   # the surf ids, each reference run with its home
GXG=7 gxw "g7 fuzz determinism" "g7 fuzz determinism: 20 programs rerun, equal on m t s [ok]" gx_judge_fzdet "$T/gx.det7.ok"
gxcan "$T/gx.can7.ok"
GXG=7 gxw "g7 canary line" "g7 compare canary: self-compare pass, T mutation rejected, S framing and listed-object mutations rejected, unlisted-object mutation accepted [ok]" gx_judge_canary "$T/gx.can7.ok"
GXG=7 gxw "g7 needs HO-C" "partial note: g7 fuzz needs HO-C (cross-track stage not run on a branch) [ok]" gxb s4-msh gx_need HO-C fuzz
GXG=7 gxw "g7 san ids" "p03 p09" gxv GX_SAN_IDS
GXG=7 gxw "g7 canary" "p03:bed_mesh:idle_timeout" gxv GX_CANARY
GXG=7 gxw "g7 ids" "p01 p02 p03 p04 p05 p06 p07 p08 p09 p10 p11 p12" gxv GX_IDS
GXG=7 gxw "g7 homes" "0" gxv GX_HOMES
echo "gate tests: ok ($n checks)"
