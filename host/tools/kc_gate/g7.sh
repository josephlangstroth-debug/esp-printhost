# SPDX-License-Identifier: GPL-3.0-only
# Gate G7 (mesh: p01-p12, the 1,000 surface fuzz programs) of the kc gate dispatcher (host/tools/kc_gate.sh). Sourced by the dispatcher, never run.
# Plan 3 contract (docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md) sections 8.1-8.4, 6.4, 5.6, D28 and D31; the stage table is
# KC_STAGES_G7 of lib.sh: inputs, build, unit, pi, run, compare, fuzz and sanitizers, plus the shared paths and old, which run_stage of
# kc_gate.sh routes to kc_stage_paths and kc_stage_old of lib.sh.
# The job helpers, the judges, the branch table, the hand-off rule and the KC_IDS knob are the shared library g5_lib.sh (gx_*, the bodies of G5's
# stages, parametrised through gx_set 7); this file holds the table of the gate (g7_tab) and its stage functions, each a one-line wrapper
# "gx_set 7; gx_<stage>" (sanitizers: gx_san). What differs from G5 is the table: the fuzz family surf (inputs checks kc_fuzz_surf.py and the surf
# drop pin; the reference shards keep the home of every program as <shard>/pi/<id>, and the kc_run batch of the fuzz stage reads each program's
# home from its own shard, home mode "shard", 5.6), pi builds the twelve scenario homes alone (GX_HOMES 0), the unit groups are all twelve
# tokens, the projection adds bed_mesh (and probe for p01, cfg for p09, exclude_object for p12), and the run stages need HO-C on a branch (8.4).
# The DRY rule of g5_lib.sh holds.

. host/tools/kc_gate/g5_lib.sh

# g7_tab: the G7 column of contract 8.1 (scenario ids, --s-objects with the three overrides of 8.3, unit groups, sanitizer runs, canary) and the
# G7 values of 8.4 and 5.6
g7_tab() {
	GX_IDS="p01 p02 p03 p04 p05 p06 p07 p08 p09 p10 p11 p12"
	GX_SOBJ=toolhead,gcode_move,extruder,bed_mesh
	GX_OVR="p01:probe p09:cfg p12:exclude_object"
	GX_GROUPS="p4t0 p4run p4wrt p4mva p4mvk p4mve p4gcm p4mod p4mcu p4sta p4hom p4msh"
	GX_CANARY=p03:bed_mesh:idle_timeout
	GX_SAN_IDS="p03 p09"
	GX_FUZZ=surf
	GX_NEED=HO-C
	GX_TCLASS=0
	GX_HOMES=0   # the surf homes come from the reference shards of the fuzz stage (<shard>/pi/<id>), not from stage pi
}

stage_G7_inputs() { gx_set 7; gx_inputs; }
stage_G7_build() { gx_set 7; gx_build; }
stage_G7_unit() { gx_set 7; gx_unit; }
stage_G7_pi() { gx_set 7; gx_pi; }
stage_G7_run() { gx_set 7; gx_run; }
stage_G7_compare() { gx_set 7; gx_compare; }
stage_G7_fuzz() { gx_set 7; gx_fuzz; }
stage_G7_sanitizers() { gx_set 7; gx_san; }
