# SPDX-License-Identifier: GPL-3.0-only
# Gate G7 (mesh: p01-p12, the 1,000 surface fuzz programs) of the kc gate dispatcher (host/tools/kc_gate.sh). Sourced by the dispatcher, never run.
# Plan 3 contract (docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md) sections 8.1-8.4; the stage table is KC_STAGES_G7 of lib.sh
# (8 stages plus the shared paths and old, which run_stage of kc_gate.sh routes to kc_stage_paths and kc_stage_old of lib.sh).
#
# Stubs of T0.12: the gate track fills them. Each stub stage returns 0 under --dry-run (the DRY line: run_stage returns the function's rc
# under --dry-run too, and kc_partial off a branch returns 1); otherwise it prints a partial note, which a --branch run accepts and the merged
# tree rejects. The gate track's real stage functions keep the DRY line as their first line (Changes 80).

stage_G7_inputs() { [ "${DRY:-0}" = 1 ] && return 0; echo "g7 inputs partial (needs the gate track) [ok]"; kc_partial "inputs"; }
stage_G7_build() { [ "${DRY:-0}" = 1 ] && return 0; echo "g7 build partial (needs the gate track) [ok]"; kc_partial "build"; }
stage_G7_unit() { [ "${DRY:-0}" = 1 ] && return 0; echo "g7 unit partial (needs the gate track) [ok]"; kc_partial "unit"; }
stage_G7_pi() { [ "${DRY:-0}" = 1 ] && return 0; echo "g7 pi partial (needs the gate track) [ok]"; kc_partial "pi"; }
stage_G7_run() { [ "${DRY:-0}" = 1 ] && return 0; echo "g7 run partial (needs the gate track) [ok]"; kc_partial "run"; }
stage_G7_compare() { [ "${DRY:-0}" = 1 ] && return 0; echo "g7 compare partial (needs the gate track) [ok]"; kc_partial "compare"; }
stage_G7_fuzz() { [ "${DRY:-0}" = 1 ] && return 0; echo "g7 fuzz partial (needs the gate track) [ok]"; kc_partial "fuzz"; }
stage_G7_sanitizers() { [ "${DRY:-0}" = 1 ] && return 0; echo "g7 sanitizers partial (needs the gate track) [ok]"; kc_partial "sanitizers"; }
