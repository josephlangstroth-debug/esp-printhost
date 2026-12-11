// SPDX-License-Identifier: GPL-3.0-only
// hom H.13 (contract 4.10, 4.11, 4.12, 4.17, 5.2; F3 0.1, 0.10, 0.11, 2.2-2.6, 10): HomingMove.homing_move (K/extras/homing.py:75-152), Homing.home_rails
// (:186-236), PrinterHoming.cmd_G28 (:269-287) and CartKinematics.home/_home_axis (K/kinematics/cartesian.py:79-98), as whole programs through P4Run and,
// for the branches no G-code program reaches in file mode, on HmHomeRig (the real toolhead with a scripted endstop). Unit prefixes p4hom_g28_,
// p4hom_query_endstops_and_m119_, p4hom_homing_move_, p4hom_home_rails_.
#include "../kctest.h"
#include "hom_testenv.h"
#include "../../../src/kc/motion/homing_impl.h"
#include "../../../src/kc/motion/rail_impl.h"
#include "ph/gcode_rt/command.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace ph::kc;

KC_TEST(p4hom_g28_all_axes_six_moves) {   // F3 10 (PR/f3h1): bare1 G28 is 6 homing moves (T lines 30 = 6 x 5): one trdispatch_mcu_setup, _start, _stop and find_past row per stepper-move; S homed_axes xyz after the line, "" before
  P4Run r(kHmBare, "G90\nG28\n"); hm_ok(r); for (const char* fn : {"trdispatch_mcu_setup", "trdispatch_start", "trdispatch_stop", "stepcompress_find_past_position"}) KC_CHECK_EQ(hm_count(r.tape_lines(), std::string("\"fn\":\"") + fn + "\""), 6);
  CHECK(hm_s_for_cmd(r, "G28").find("\"homed_axes\":\"xyz\"") != std::string::npos); CHECK(hm_s_for_cmd(r, "G90").find("\"homed_axes\":\"\"") != std::string::npos);
}
KC_TEST(p4hom_g28_axis_selection_and_homed_axes_progress) {   // F3 1 f3h2: G28 X, G28 X, G28 Y, G28 Z, G28 X Z = 12 moves (T2 30, T5 10, T8 20); F3 2.6: homed x, x, xy, xyz, xyz
  P4Run r(kHmBare, "G90\nG28 X\nG28 X\nG28 Y\nG28 Z\nG28 X Z\n"); hm_ok(r); KC_CHECK_EQ(hm_count(r.tape_lines(), "\"fn\":\"trdispatch_start\""), 12); std::vector<std::string> g = hm_s_for_all(r, "G28"); KC_CHECK_EQ(g.size(), (size_t)5);
  const char* want[5] = {"x", "x", "xy", "xyz", "xyz"}; for (int i = 0; i < 5 && i < static_cast<int>(g.size()); i++) CHECK(g[i].find(std::string("\"homed_axes\":\"") + want[i] + "\"") != std::string::npos);
}
KC_TEST(p4hom_g28_axis_order_is_always_xyz) {   // Review Focus 5, homing.py:269-287: the axes are collected by walking "XYZ" and testing presence, so neither the order nor a value ("X10", an empty "Z") changes the program
  P4Run a(kHmBare, "G90\nG28 X Y Z\n"); hm_ok(a); P4Run b(kHmBare, "G90\nG28 Z Y X\n"); hm_ok(b); P4Run c(kHmBare, "G90\nG28 Y0 Z X10\n"); hm_ok(c);
  CHECK(b.tape_lines() == a.tape_lines()); CHECK(c.tape_lines() == a.tape_lines());   // the same rows, the same virtual times (the three programs have the same three counted lines)
  CHECK(b.s_lines() == a.s_lines() && c.s_lines() == a.s_lines()); KC_CHECK_EQ(hm_count(a.tape_lines(), "\"fn\":\"trdispatch_start\""), 6);
}
KC_TEST(p4hom_g28_max_endstop_and_zero_retract) {   // F3 2.4 PR/f3h7 on bare_hmax: X forcepos -100 and homepos 200, Y retract 0 is one move: 2 + 1 + 2 = 5 moves
  P4Run r(hm_hmax_cfg(), "G90\nG28 X Y Z\n"); hm_ok(r); auto t = r.tape_lines(); KC_CHECK_EQ(hm_count(t, "\"fn\":\"trdispatch_start\""), 5);
  CHECK(hm_any_row(t, "trapq_set_position", "-0x1.9000000000000p+6")); CHECK(hm_any_row(t, "trapq_set_position", "0x1.9000000000000p+7")); CHECK(hm_any_row(t, "trapq_set_position", "0x1.2c00000000000p+8"));   // -100, 200, 300
}
KC_TEST(p4hom_g28_then_move_of_an_unhomed_axis) {   // F3 0.11 PR/f3h4 (h06): after G28 X only x is homed, the Y move fails, the run ends error_exit
  P4Run r(kHmBare, "G90\nG28 X\nG1 Y10 F6000\n"); r.run(); KC_CHECK_EQ(r.end(), std::string("error_exit")); CHECK(hm_k_has(r.k_rows(), "!! Must home axis first: 0.000 10.000 0.000 [0.000]"));
}
KC_TEST(p4hom_query_endstops_and_m119_after_homing) {   // F3 0.10 PR/f3h1: both commands print the raw row; S last_query holds Int zeros
  P4Run r(kHmBare, "G90\nG28\nQUERY_ENDSTOPS\nM119\n"); hm_ok(r); KC_CHECK_EQ(hm_count(r.k_rows(), "x:open y:open z:open"), 2);
  CHECK(hm_s_for_cmd(r, "M119").find("\"query_endstops\":{\"last_query\":{\"x\":0,\"y\":0,\"z\":0}}") != std::string::npos);
}
KC_TEST(p4hom_homing_move_error_texts_and_first_error_wins) {   // homing.py:100-152, 205-225 (F3 0.1, 0.11: unreachable in a G-code program, so scripted through HmEndstop::on_home_wait on the real toolhead): every text, the precedence, the final raise
  const std::vector<double> in = {110., 100., 10., 0.}, out = {500., 100., 10., 0.};   // inside the x range, beyond position_max
  { HmHomeRig h; h.ex.on_home_wait = [](double) { return 0.0; }; KC_CHECK_EQ(h.go(in), std::string("No trigger on x after full movement"));
    HmHomeRig q; q.ex.on_home_wait = [](double) { return 0.0; }; KC_CHECK_EQ(q.go(in, false), std::string("")); }   // check_triggered false: a zero trigger time is no error
  { HmHomeRig h; h.ex.on_home_wait = [](double) -> double { throw ph::kc::CommandError("boom"); }; KC_CHECK_EQ(h.go(in), std::string("Error during homing x: boom"));
    HmHomeRig g; g.ex.on_home_wait = [](double) -> double { throw ph::gc::CommandError("gboom"); }; KC_CHECK_EQ(g.go(in), std::string("Error during homing x: gboom")); }   // both command-error types, D9
  { HmHomeRig h; h.ex.on_home_wait = [](double) -> double { throw ph::kc::CommandError("boom"); }; CHECK(h.go(out).rfind("Error during homing move: Move out of range", 0) == 0);   // the drip_move error is first: the home_wait error and the zero trigger after it do not replace it
    HmHomeRig q; q.ex.on_home_wait = [](double) { return 0.0; }; CHECK(q.go(out).rfind("Error during homing move: Move out of range", 0) == 0); }
  { HmHomeRig h; h.r.f.printer->register_event_handler("homing:homing_move_end", "<anon>", [](const EventArgs&) { throw ph::kc::CommandError("end boom"); }); KC_CHECK_EQ(h.go(in), std::string("end boom"));   // :145-149 the end-event error is the error when there is none yet
    HmHomeRig q; q.r.f.printer->register_event_handler("homing:homing_move_end", "<anon>", [](const EventArgs&) { throw ph::kc::CommandError("end boom"); }); q.ex.on_home_wait = [](double) { return 0.0; }; KC_CHECK_EQ(q.go(in), std::string("No trigger on x after full movement")); }   // ...and loses against an earlier one
  { HmHomeRig h; h.ex.on_home_wait = [](double) { return 0.0; }; bool typed = false; try { HomingMove m(*h.r.f.printer, {{&h.ex, "x"}}); m.homing_move(in, 50.); } catch (const ph::kc::CommandError&) { typed = true; } CHECK(typed); }   // :150-151 the final raise is ph::kc::CommandError
}
KC_TEST(p4hom_home_rails_still_triggered_after_retract) {   // homing.py:205-217 with check_no_movement (:153-159): the second homing that never moved; the body runs only without debuginput
  auto run = [](bool debuginput) { HmHomeRig h(debuginput); h.ex.on_home_wait = [&h](double) { return h.ex.last_start_time; };   // the trigger time is the start of the move: positive (get_last_move_time adds the start buffer) and before the first step
    Homing hs(*h.r.f.printer); hs.set_axes({0}); hs.set_endstops_hook([&h] { return std::vector<std::pair<EndstopObject*, std::string>>{{&h.ex, "x"}}; });
    auto rg = h.rails[0]->get_range(); HomeAxisPositions hp = home_axis_positions(0, h.rails[0]->get_homing_info(), rg.first, rg.second);
    return hm_err_of([&] { hs.home_rails({h.rails[0]}, hp.forcepos, hp.homepos); }); };
  KC_CHECK_EQ(run(false), std::string("Endstop x still triggered after retract")); KC_CHECK_EQ(run(true), std::string(""));   // with debuginput check_no_movement is None: the same program completes (the over_steps branch of the first homing runs too)
}
KC_TEST(p4hom_home_rails_events_carry_homing_and_rails) {   // contract 4.10, homing.py:188, 225: both events send (homing_state, rails): object = the Homing*, object2 = the rails vector; gcm's _handle_home_rails_end reads get_axes() through object
  HmHomeRig h; h.ex.on_home_wait = [&h](double) { return h.ex.last_start_time; }; Homing hs(*h.r.f.printer); hs.set_axes({0}); hs.set_endstops_hook([&h] { return std::vector<std::pair<EndstopObject*, std::string>>{{&h.ex, "x"}}; });
  std::vector<std::string> seen; std::vector<const void*> objs; std::vector<int> axes; std::vector<size_t> nrails;
  for (const char* n : {"homing:home_rails_begin", "homing:home_rails_end"}) h.r.f.printer->register_event_handler(n, "<anon>", [&, n](const EventArgs& a) { seen.push_back(n); objs.push_back(a.object); axes = static_cast<Homing*>(a.object)->get_axes(); nrails.push_back(a.object2 ? static_cast<const std::vector<std::shared_ptr<PrinterRail>>*>(a.object2)->size() : 0); });
  auto rg = h.rails[0]->get_range(); HomeAxisPositions hp = home_axis_positions(0, h.rails[0]->get_homing_info(), rg.first, rg.second);
  KC_CHECK_EQ(hm_err_of([&] { hs.home_rails({h.rails[0]}, hp.forcepos, hp.homepos); }), std::string(""));   // debuginput: completes, as test 8's run(true)
  KC_CHECK_EQ(seen, (std::vector<std::string>{"homing:home_rails_begin", "homing:home_rails_end"})); CHECK(objs.size() == 2 && objs[0] == &hs && objs[1] == &hs);
  CHECK(axes == (std::vector<int>{0})); CHECK(nrails == (std::vector<size_t>{1, 1}));   // CHECK, not KC_CHECK_EQ: kctest.h has no show() for a vector of ints
}
