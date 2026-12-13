#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Gate dispatcher of stage 2 "kc" (Klipper-shaped core): lists and runs the stages of G0 to G7 and GCH. One command from the laptop;
# every compile, test, reference run and Python job is a cluster job (host/tools/jogelab-test.sh, tools/jogelab-py.sh, host/tools/kc_ref/
# kc_noble.sh); the laptop only drives ssh and reads git. Contract: docs/superpowers/plans/2026-12-02-stage2-plan1-contract.md section 5.4;
# G5, G6 and G7: docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md section 8.
#
#   host/tools/kc_gate.sh G0|G1|G2|G3|G4|G5|G6|G7|GCH|all [--track p0|p1|p2|p3|p4|p10|m] [--branch] [--dry-run] [--force] [--only N[,N...]]
#
#   --track     selects the default job prefix from KC_TRACKS of lib.sh: s2-p0- (the default), s2-p1-, s2-p2-, s2-p3- (G4 on a track branch),
#               s2-p4- (G5, G6, G7 on a track branch), s2-p10-, s2-m- (merged tree)
#   --branch    pre-merge run on a track branch: kc_partial notes are accepted and printed as "GATE <id>: PASS (partial: ...)"; rejected with
#               --track m and with all (a merged-tree run never accepts a partial)
#   --dry-run   print every stage and every command without running anything
#   --force     tells the gate scripts to regenerate what they would otherwise reuse (the variable FORCE is 1)
#   --only      run only these stage numbers of one gate (decimal numbers without a leading zero; "--only 01" exits 2). When every stage passes no
#               verdict is printed ("gate: stages N done (partial run, no verdict)"); a failing stage still prints "GATE <id>: FAIL (<stage>)" and exits 1
#   GATE_PREFIX (environment) overrides the default prefix; it must match ^[A-Za-z0-9][A-Za-z0-9._-]*$ (an empty value is an error, exit 2). It is
#               put in front of every cluster job and copy name and exported (with GP) right after it is computed, so child scripts never reuse
#               another track's job or work names.
#   GATE_TOOLS (environment) is the directory of jogelab-py.sh and jogelab-shard.sh (default: tools/ beside the worktrees); GCH_FW_DIR (environment)
#               is the firmware directory of gate GCH. Both are printed at the top like the KC_* variables when set.
#   JOGELAB_NODE (environment, default jogewindows) is the node of the C++ jobs; kc_jt (lib.sh) fills CPUS and MEM from one table.
#   Before the first stage (never under --dry-run) the dispatcher calls kc_reap_src of lib.sh once: one ssh that deletes the old source copies of
#   finished job directories on the cluster (24 hours past the last start, nothing below src modified in the last 60 minutes). kc_jt reaps nothing.
#   Test knobs (KC_GATE_SCRIPTS, KC_GATE_SKIP_SHARED, KC_G2_MIN_SCENARIOS, KC_GCH_QEMU, KC_SWEEP_SCALE) are honoured only with KC_GATE_TEST=1;
#   without it the dispatcher prints "gate: ignoring test knob <name>" and runs normally. Every active KC_* variable is printed at the top.
#               With a test knob active every "GATE <id>: PASS..." line (and "GATE all: PASS") ends with " (test knobs active: <names>, not a verdict)".
#
# The stage protocol (lib.sh) and the output conventions of host/tools/cfg_oracle/gate.sh apply: every table line ends in [ok] or
# [FAIL: <criterion>]; the stages run in order and the run stops at the first stage that fails; the last line is "GATE <id>: PASS" (with
# " (partial: <notes>)" on a branch) or "GATE <id>: FAIL (<stage>)". all runs G0 to GCH, stops at the first gate that fails (exit 1) and
# ends with "GATE all: PASS".
set -uo pipefail
cd "$(git rev-parse --show-toplevel)" || exit 2
ROOT=$(pwd)
TOOLS=${GATE_TOOLS:-$(cd "$ROOT/.." && pwd)/tools}   # tools/jogelab-py.sh and jogelab-shard.sh live beside the worktrees
KG=host/tools/kc_gate
. "$ROOT/$KG/lib.sh"   # the tables (KC_GATES, KC_TRACKS, KC_STAGES_*) are needed by usage() below

usage() {
	local g t gl="" tl=""   # the gate and track lists of the usage text read the tables of lib.sh
	for g in $KC_GATES; do gl+=${gl:+|}$g; done
	for t in $KC_TRACKS; do tl+=${tl:+|}${t%%:*}; done
	echo "usage: kc_gate.sh $gl|all [--track $tl] [--branch] [--dry-run] [--force] [--only N[,N...]]" >&2
	exit 2
}

GATE=""; TRACK=p0; BRANCH=0; DRY=0; FORCE=0; ONLY=""
while [ $# -gt 0 ]; do
	case "$1" in
		--track) [ $# -ge 2 ] || usage; TRACK=$2; shift 2 ;;
		--branch) BRANCH=1; shift ;;
		--dry-run) DRY=1; shift ;;
		--force) FORCE=1; shift ;;
		--only) [ $# -ge 2 ] || usage; ONLY=$2; shift 2 ;;
		-*) usage ;;
		*) [ -z "$GATE" ] || usage; GATE=$1; shift ;;
	esac
done

case " $KC_GATES all " in *" $GATE "*) [ -n "$GATE" ] || usage ;; *) echo "kc_gate: unknown gate '$GATE'" >&2; usage ;; esac
PFX=$(kc_track_prefix "$TRACK") || { echo "kc_gate: unknown track '$TRACK'" >&2; usage; }
if [ "$BRANCH" = 1 ] && { [ "$TRACK" = m ] || [ "$GATE" = all ]; }; then
	echo "kc_gate: --branch is a per-track option (the merged-tree run never accepts a partial)" >&2
	exit 2
fi
if [ -n "$ONLY" ]; then
	[ "$GATE" != all ] || { echo "kc_gate: --only needs one gate, not all" >&2; exit 2; }
	vn=KC_STAGES_$GATE; nst=$(echo ${!vn} | wc -w)
	case $ONLY in *[!0-9,]* | "" | ,* | *,) echo "kc_gate: bad --only list '$ONLY'" >&2; exit 2 ;; esac
	for k in ${ONLY//,/ }; do
		case $k in 0[0-9]*) echo "kc_gate: --only $k: a stage number has no leading zero" >&2; exit 2 ;; esac
		{ [ "$k" -ge 1 ] && [ "$k" -le "$nst" ]; } || { echo "kc_gate: --only $k: $GATE has stages 1 to $nst" >&2; exit 2; }
	done
fi

# test knobs only with KC_GATE_TEST=1; the dispatcher never lets a weakened gate hide. KNOBS lists the active ones for the verdict lines (GM6)
KNOBS=""
for k in KC_GATE_SCRIPTS KC_GATE_SKIP_SHARED KC_G2_MIN_SCENARIOS KC_GCH_QEMU KC_SWEEP_SCALE; do
	if [ -n "${!k:-}" ]; then
		if [ "${KC_GATE_TEST:-}" != 1 ]; then
			echo "gate: ignoring test knob $k"
			unset "$k"
		else
			KNOBS+=${KNOBS:+, }$k
		fi
	fi
done
for k in $(compgen -e | grep '^KC_' | sort); do echo "gate: override $k=${!k}"; done
for k in GATE_TOOLS GCH_FW_DIR; do [ -z "${!k:-}" ] || echo "gate: override $k=${!k}"; done   # GM5: the two non-KC_ overrides
KSUF=""
[ -z "$KNOBS" ] || KSUF=" (test knobs active: $KNOBS, not a verdict)"
SCRIPTS=${KC_GATE_SCRIPTS:-$ROOT/$KG}

GP=${GATE_PREFIX-$PFX}   # an empty GATE_PREFIX is an error, not a request for the default (GM8)
if ! [[ $GP =~ ^[A-Za-z0-9][A-Za-z0-9._-]*$ ]]; then
	echo "kc_gate: bad GATE_PREFIX '$GP' (letters, digits, . _ -, starting with a letter or digit)" >&2
	exit 2
fi
export GATE_PREFIX=$GP GP
export JOGELAB_NODE=${JOGELAB_NODE:-jogewindows}
LOG=$(mktemp -d "${TMPDIR:-/tmp}/kc-gate.XXXXXX") || exit 2
echo "gate: job prefix $GP, tables and job output in $LOG"

# The one reap of old job source copies of a run (kc_reap_src of lib.sh): serial, before the first stage, so before any job. kc_jt reaps nothing,
# because a reap between two jobs of a parallel stage (g3.sh, g4.sh start several side by side) could remove the src of a sibling job that is
# still in its rsync phase. A --dry-run prints commands only and never reaches the cluster.
[ "$DRY" = 1 ] || kc_reap_src

want() { [ -z "$ONLY" ] || case ",$ONLY," in *",$1,"*) return 0 ;; *) return 1 ;; esac; }
KC_CUR_STAGE=""
kc_skip_shared() { echo "$KC_CUR_STAGE skipped (test) [ok]"; }

# run_stage <gate> <n> <name>: prints the header and the stage's lines (also into $LOG/<gate>-<n>.table); returns 0 when the stage passes
run_stage() {
	local g=$1 n=$2 name=$3 tbl=$LOG/$1-$2.table fn rc
	echo
	echo "=== stage $n: $name"
	KC_CUR_STAGE=$name
	case $name in
		paths|old) if [ "${KC_GATE_SKIP_SHARED:-}" = 1 ]; then fn=kc_skip_shared; else fn=kc_stage_$name; fi ;;
		*) fn=stage_${g}_$name ;;
	esac
	if ! declare -F "$fn" > /dev/null; then
		if [ "$DRY" = 1 ]; then echo "(stage not implemented yet: no function $fn)"; return 0; fi
		echo "$name [FAIL: stage not implemented]" | tee "$tbl"
		return 1
	fi
	"$fn" 2>&1 | tee "$tbl"
	rc=${PIPESTATUS[0]}
	[ "$DRY" = 1 ] && return "$rc"
	if [ "$rc" -ne 0 ]; then
		echo "stage $name [FAIL: returned $rc]" | tee -a "$tbl"
		return 1
	fi
	if grep -q '\[FAIL' "$tbl"; then return 1; fi
	if ! grep -Eq '\[ok\][[:space:]]*$' "$tbl"; then
		echo "stage $name [FAIL: no [ok] line]" | tee -a "$tbl"
		return 1
	fi
	return 0
}

# run_gate <gate>: all stages (or --only ones) in order, stopping at the first failure; prints the verdict line
run_gate() {
	local g=$1 vn=KC_STAGES_$1 n=0 name notes s
	: > "$LOG/partial.notes"
	echo
	echo "=== gate $g"
	s=$SCRIPTS/$(kc_gate_script "$g")
	if [ -f "$s" ]; then
		. "$s" || { echo "kc_gate: cannot load $s" >&2; exit 2; }
	elif [ "$DRY" != 1 ]; then
		echo "gate: no script $s (stages will not be implemented)"
	fi
	for name in ${!vn}; do
		n=$((n + 1))
		want "$n" || continue
		if ! run_stage "$g" "$n" "$name"; then
			echo
			echo "GATE $g: FAIL ($name)"
			return 1
		fi
	done
	[ "$DRY" = 1 ] && return 0
	[ -n "$ONLY" ] && return 0
	notes=$(awk 'NR > 1 { printf ", " } { printf "%s", $0 }' "$LOG/partial.notes")
	echo
	if [ -n "$notes" ]; then echo "GATE $g: PASS (partial: $notes)$KSUF"; else echo "GATE $g: PASS$KSUF"; fi
	return 0
}

if [ "$GATE" = all ]; then gates=$KC_GATES; else gates=$GATE; fi
for g in $gates; do
	run_gate "$g" || exit 1
done
echo
if [ "$DRY" = 1 ]; then echo "gate: dry run, nothing executed"; exit 0; fi
if [ -n "$ONLY" ]; then echo "gate: stages $ONLY done (partial run, no verdict)"; exit 0; fi
[ "$GATE" = all ] && echo "GATE all: PASS$KSUF"
exit 0
