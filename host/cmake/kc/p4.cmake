# SPDX-License-Identifier: GPL-3.0-only
# P4 (stage 2 plan 3): the one test executable of the run phase. Contract 3.6. Frozen at HO-0; ph_kc_replay added by contract entry 150 (W.8).
kc_test_exe(kc_p4_tests DIR test/kc/p4 LIBS ph_kc_p3 ph_kc_runpc ph_kc_replay)
