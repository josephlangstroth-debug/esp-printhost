# SPDX-License-Identifier: GPL-3.0-only
# Gate G4 (the config phase of plan 2: the core's output against the 32 references, spec phase P3) of the kc gate dispatcher (host/tools/kc_gate.sh).
# Sourced, never run. Stage protocol in lib.sh; the stage table is KC_STAGES_G4 there (11 stages: inputs build unit pi run compare labels thermistor
# sanitizers paths old). Contract 3.1 and section 8.
#
# The base lands this header comment only. Stages 1 to 9 have no function yet, so the dispatcher prints [FAIL: stage not implemented] for each of
# them; the gate track fills them (milestone A first: stages 1 to 4 and the unit part of 9, HO-G; the rest after HO-3 and HO-4). Stages 10 (paths) and
# 11 (old) are the shared functions of lib.sh and already run.
