// SPDX-License-Identifier: GPL-3.0-only
// hom H.14 (contract 4.11, 4.17, 6.3 h10; D31; F3 0.4, 0.5, 0.11, 5.1, 5.2, 10): PrinterHoming.probing_move (K/extras/homing.py:255-268) and the probe programs
// (G28 Z through the probe, PROBE, QUERY_PROBE, PROBE_ACCURACY and their error chain) as whole programs through P4Run; the two texts no program reaches are
// scripted on HmHomeRig (the real toolhead with a scripted endstop). Unit prefixes p4hom_probe_, p4hom_probing_move_.
#include "../kctest.h"
#include "hom_testenv.h"
#include "../../../src/kc/motion/homing_impl.h"
#include "ph/gcode_rt/command.h"
#include <ph/kc/errors.h>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

using namespace ph::kc;

KC_TEST(p4hom_probe_z_homing_counted_lines) {   // F3 0.5, 10 (PR/f3p5): G28 Z through the probe = 2 moves x 2 empty template lines; the EOF line is the fifth blank
  P4Run r(hm_probe_cfg(), "G90\nG28 Z\n"); hm_ok(r); KC_CHECK_EQ(hm_count(r.s_lines(), "\"cmd\":\"\",\"status\""), 5); KC_CHECK_EQ(hm_count(r.tape_lines(), "\"ev\":\"GLINE\""), 7); KC_CHECK_EQ(hm_count(r.tape_lines(), "\"fn\":\"trdispatch_start\""), 2);   // G90, G28, 4 blanks, EOF
}
KC_TEST(p4hom_probe_result_bits_status_and_k_rows) {   // F3 5.1, 5.2 (PR/f3p1): the first probe lands on z = position_min = -5.0 exactly
  P4Run r(hm_probe_cfg(), "G90\nG28\nG1 X100 Y100 F6000\nPROBE\n"); hm_ok(r); CHECK(hm_k_has(r.k_rows(), "// probe at 100.000,100.000 is z=-5.000000")); CHECK(hm_k_has(r.k_rows(), "// Result is z=-5.000000"));
  CHECK(hm_s_for_cmd(r, "PROBE").find("\"probe\":{\"name\":\"probe\",\"last_query\":false,\"last_z_result\":{\"f\":\"-0x1.4000000000000p+2\"}}") != std::string::npos);
}
KC_TEST(p4hom_probe_accuracy_and_query_probe_rows) {   // F3 5.1, 10: 3 samples after G28 and PROBE = 10 homing moves in all; QUERY_PROBE makes last_query the Int 0
  P4Run r(hm_probe_cfg(), "G90\nG28\nG1 X100 Y100 F6000\nPROBE\nQUERY_PROBE\nPROBE_ACCURACY SAMPLES=3\n"); hm_ok(r); KC_CHECK_EQ(hm_count(r.tape_lines(), "\"fn\":\"trdispatch_start\""), 10);
  CHECK(hm_k_has(r.k_rows(), "// probe: open")); CHECK(hm_k_has(r.k_rows(), "// PROBE_ACCURACY at X:100.000 Y:100.000 Z:-5.000 (samples=3 retract=2.000 speed=5.0 lift_speed=20.0)"));
  CHECK(hm_k_has(r.k_rows(), "// probe accuracy results: maximum -5.000000, minimum -5.000000, range 0.000000, average -5.000000, median -5.000000, standard deviation 0.000000")); CHECK(hm_s_for_cmd(r, "QUERY_PROBE").find("\"last_query\":0") != std::string::npos);
}
KC_TEST(p4hom_probe_error_chain_continues_to_the_end) {   // contract 6.3 h10; F3 0.11 (f3e1, f3e2, f3e7): each error answers "!! <text>", the batch goes on, the run ends error_exit
  P4Run r(hm_probe_cfg(), "G90\nPROBE\nPROBE_ACCURACY SAMPLES=0\nPROBE PROBE_SPEED=0\nG28 X Y\nPROBE\n"); r.run(); KC_CHECK_EQ(r.end(), std::string("error_exit")); std::vector<std::string> k = r.k_rows(); size_t at = 0;
  for (const char* t : {"!! Must home before probe", "!! Error on 'PROBE_ACCURACY SAMPLES=0': SAMPLES must have minimum of 1", "!! Error on 'PROBE PROBE_SPEED=0': PROBE_SPEED must be above 0.0", "!! Must home before probe"}) { bool f = false; for (; at < k.size() && !f; at++) f = k[at].find(t) != std::string::npos; CHECK(f); }   // in this order
}
KC_TEST(p4hom_probing_move_prior_to_movement) {   // homing.py:255-268 with check_no_movement (:153-159); F3 0.1: unreachable in a program, so the trigger time is scripted to the start of the move; the check runs its body only without debuginput
  auto run = [](bool debuginput, bool early) { HmHomeRig h(debuginput); h.use_z_rail(); if (early) h.ex.on_home_wait = [&h](double) { return h.ex.last_start_time; };
    auto hg = h.r.f.printer->lookup_as<PrinterHoming>("homing"); std::vector<double> epos; std::string err = hm_err_of([&] { epos = hg->probing_move(h.ex, {100., 100., 5., 0.}, 5.); }); return std::make_pair(err, epos.size()); };
  KC_CHECK_EQ(run(false, true).first, std::string("Probe triggered prior to movement")); auto full = run(false, false); KC_CHECK_EQ(full.first, std::string("")); KC_CHECK_EQ(full.second, (size_t)4);   // a full move: the end position has four elements
  KC_CHECK_EQ(run(true, true).first, std::string(""));   // debuginput: check_no_movement is None and the same early trigger passes
}
KC_TEST(p4hom_probing_move_shutdown_text) {   // :255-262 over :100-152: a command error during shutdown is replaced; outside shutdown it propagates with the homing_move text (either command-error type)
  HmHomeRig h; h.use_z_rail(); h.ex.on_home_wait = [&h](double) -> double { h.r.f.printer->invoke_shutdown("m"); throw ph::kc::CommandError("Communication timeout during homing"); }; auto hg = h.r.f.printer->lookup_as<PrinterHoming>("homing");
  KC_CHECK_EQ(hm_err_of([&] { hg->probing_move(h.ex, {100., 100., 5., 0.}, 5.); }), std::string("Probing failed due to printer shutdown"));
  HmHomeRig q; q.use_z_rail(); q.ex.on_home_wait = [](double) -> double { throw ph::gc::CommandError("Communication timeout during homing"); }; auto qg = q.r.f.printer->lookup_as<PrinterHoming>("homing");
  KC_CHECK_EQ(hm_err_of([&] { qg->probing_move(q.ex, {100., 100., 5., 0.}, 5.); }), std::string("Error during homing probe: Communication timeout during homing"));
}
