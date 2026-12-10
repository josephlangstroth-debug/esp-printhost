# SPDX-License-Identifier: GPL-3.0-only
# Gate G5 (moves: m01-m40, the 1,000 moves fuzz programs) of the kc gate dispatcher (host/tools/kc_gate.sh). Sourced by the dispatcher, never run.
# Plan 3 contract (docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md) sections 8.1-8.4; the stage table is KC_STAGES_G5 of lib.sh
# (9 stages plus the shared paths and old, which run_stage of kc_gate.sh routes to kc_stage_paths and kc_stage_old of lib.sh).
# The job helpers, the branch table, the hand-off rule and the KC_IDS knob are the shared library g5_lib.sh (gx_*, also used by g6.sh and g7.sh);
# this file holds the table of the gate (g5_tab, read through gx_set 5) and its stage functions.
#
# Stage stubs of T0.12 that the gate track has not filled yet. Each stub stage returns 0 under --dry-run (the DRY line: run_stage returns the
# function's rc under --dry-run too, and kc_partial off a branch returns 1); otherwise it prints a partial note, which a --branch run accepts and
# the merged tree rejects. The real stage functions follow the DRY rule of g5_lib.sh (Changes 80); each is a one-line wrapper "gx_set 5; gx_<stage>"
# over the shared body in g5_lib.sh (filled so far: unit, G.2).

. host/tools/kc_gate/g5_lib.sh

# g5_tab: the G5 column of contract 8.1 (scenario ids, --s-objects, unit groups, sanitizer runs, canary) and the G5 values of 8.4 and 5.6
g5_tab() {
	GX_IDS="m01 m02 m03 m04 m05 m06 m07 m08 m09 m10 m11 m12 m13 m14 m15 m16 m17 m18 m19 m20 m21 m22 m23 m24 m25 m26 m27 m28 m29 m30 m31 m32 m33 m34 m35 m36 m37 m38 m39 m40"
	GX_SOBJ=toolhead,gcode_move,extruder
	GX_OVR=""
	GX_GROUPS="p4t0 p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta"
	GX_CANARY=m01:gcode_move:idle_timeout
	GX_SAN_IDS="m01 m17 m33"
	GX_FUZZ=moves
	GX_NEED=HO-B
	GX_TCLASS=0
	GX_HOMES=1   # the private home "fuzz" of the moves family (8.2 row 4)
}

stage_G5_inputs() { [ "${DRY:-0}" = 1 ] && return 0; echo "g5 inputs partial (needs the gate track) [ok]"; kc_partial "inputs"; }
stage_G5_build() { [ "${DRY:-0}" = 1 ] && return 0; echo "g5 build partial (needs the gate track) [ok]"; kc_partial "build"; }
stage_G5_unit() { gx_set 5; gx_unit; }
stage_G5_pi() { [ "${DRY:-0}" = 1 ] && return 0; echo "g5 pi partial (needs the gate track) [ok]"; kc_partial "pi"; }
stage_G5_ckpt() { [ "${DRY:-0}" = 1 ] && return 0; echo "g5 ckpt partial (needs the gate track) [ok]"; kc_partial "ckpt"; }
stage_G5_run() { [ "${DRY:-0}" = 1 ] && return 0; echo "g5 run partial (needs the gate track) [ok]"; kc_partial "run"; }
stage_G5_compare() { [ "${DRY:-0}" = 1 ] && return 0; echo "g5 compare partial (needs the gate track) [ok]"; kc_partial "compare"; }
stage_G5_fuzz() { [ "${DRY:-0}" = 1 ] && return 0; echo "g5 fuzz partial (needs the gate track) [ok]"; kc_partial "fuzz"; }
stage_G5_sanitizers() { [ "${DRY:-0}" = 1 ] && return 0; echo "g5 sanitizers partial (needs the gate track) [ok]"; kc_partial "sanitizers"; }
