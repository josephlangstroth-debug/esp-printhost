# SPDX-License-Identifier: GPL-3.0-only
# Gate G6 (homing and probing: h01-h10) of the kc gate dispatcher (host/tools/kc_gate.sh). Sourced by the dispatcher, never run.
# Plan 3 contract (docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md) sections 8.1-8.4, 6.3 and D31; the stage table is KC_STAGES_G6 of
# lib.sh: inputs, build, unit, pi, run, compare and sanitizers, plus the shared paths and old, which run_stage of kc_gate.sh routes to
# kc_stage_paths and kc_stage_old of lib.sh.
# The job helpers, the judges, the branch table, the hand-off rule and the KC_IDS knob are the shared library g5_lib.sh (gx_*, the bodies of G5's
# stages, parametrised through gx_set 6); this file holds the table of the gate (g6_tab) and its stage functions, each a one-line wrapper
# "gx_set 6; gx_<stage>" (sanitizers: gx_san). What differs from G5 is the table: no fuzz family (inputs has no fuzz line, pi builds the ten homes
# alone), the unit group p4hom, the projection with query_endstops (and probe for h07-h10, D31), and GX_TCLASS 1: the compare also wants a line
# "kc_cmp m T<n> <c>/<c> [ok]" for every T<n> class of the reference (contract 8.3; gx_judge_cmp_id). The DRY rule of g5_lib.sh holds.

. host/tools/kc_gate/g5_lib.sh

# g6_tab: the G6 column of contract 8.1 (scenario ids, --s-objects with the four probe overrides of 8.3, unit groups, sanitizer runs, canary) and
# the G6 values of 8.4
g6_tab() {
	GX_IDS="h01 h02 h03 h04 h05 h06 h07 h08 h09 h10"
	GX_SOBJ=toolhead,gcode_move,extruder,query_endstops
	GX_OVR="h07:probe h08:probe h09:probe h10:probe"
	GX_GROUPS="p4t0 p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom"
	GX_CANARY=h01:query_endstops:idle_timeout
	GX_SAN_IDS="h01 h07"
	GX_FUZZ=-
	GX_NEED=HO-B
	GX_TCLASS=1
	GX_HOMES=0
}

stage_G6_inputs() { gx_set 6; gx_inputs; }
stage_G6_build() { gx_set 6; gx_build; }
stage_G6_unit() { gx_set 6; gx_unit; }
stage_G6_pi() { gx_set 6; gx_pi; }
stage_G6_run() { gx_set 6; gx_run; }
stage_G6_compare() { gx_set 6; gx_compare; }
stage_G6_sanitizers() { gx_set 6; gx_san; }
