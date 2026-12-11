// SPDX-License-Identifier: GPL-3.0-only
// hom H.11 (contract 4.10, 4.11, 4.12, 4.17; F3 2.4, 2.6, 9): the homing arithmetic (K/kinematics/cartesian.py:81-90, K/extras/homing.py:55-66, 205-217),
// multi_complete (:13-23), the HomingMove frame (:46-54, 153-159) and the guard of G28 (:280-287), without a homing move. Unit prefixes p4hom_home_axis_,
// p4hom_plan_retract_, p4hom_calc_endstop_, p4hom_multi_complete, p4hom_homing_move_, p4hom_g28_guard_.
#include "../kctest.h"
#include "hom_testenv.h"
#include "../../../src/kc/motion/homing_impl.h"
#include "../../../src/kc/motion/rail_impl.h"
#include "ph/gcode_rt/command.h"
#include <ph/kc/endstop.h>
#include <ph/kc/errors.h>
#include <ph/kc/reactor.h>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4hom_home_axis_positions) {   // cartesian.py:81-90; F3 2.4 PR/f3h7: X endstop 200 positive dir: forcepos 200 - 1.5 * (200 - 0) = -100 (-0x1.9000000000000p+6); Y endstop 0: 0 + 1.5 * (200 - 0) = 300 (0x1.2c00000000000p+8)
  HomeAxisPositions x = home_axis_positions(0, HomingInfo{50., 200., 25., 8., true, 20.}, 0.0, 200.0); KC_CHECK_BITS_EQ(*x.forcepos[0], -100.0); KC_CHECK_BITS_EQ(*x.homepos[0], 200.0);
  for (int i = 1; i < 4; i++) CHECK(!x.forcepos[i].has_value() && !x.homepos[i].has_value());
  HomeAxisPositions y = home_axis_positions(1, HomingInfo{50., 0., 25., 0., false, 25.}, 0.0, 200.0); KC_CHECK_BITS_EQ(*y.forcepos[1], 300.0); KC_CHECK_BITS_EQ(*y.homepos[1], 0.0); CHECK(!y.forcepos[0].has_value());
}
KC_TEST(p4hom_plan_retract_values) {   // homing.py:205-217; F3 2.4: 8 mm back from 200 is 192, the new start 184; a distance longer than the move clamps retract_r to 1
  RetractPlan a = plan_retract({-100., 0., 0., 0.}, {200., 0., 0., 0.}, 8.0); CHECK(std::fabs(a.retractpos[0] - 192.0) < 1e-12 && std::fabs(a.startpos[0] - 184.0) < 1e-12); KC_CHECK_BITS_EQ(a.retractpos[1], 0.0);
  RetractPlan b = plan_retract({-100., 0., 0., 0.}, {200., 0., 0., 0.}, 500.0); KC_CHECK_BITS_EQ(b.retractpos[0], -100.0); KC_CHECK_BITS_EQ(b.startpos[0], -400.0);
}
KC_TEST(p4hom_calc_endstop_rate) {   // :55-66; F3 2.6: rest_ticks 42000 = 0.00025 s: move_t = 300 / 50 = 6, max_steps = 300 / 0.0125 = 24000
  KC_CHECK_BITS_EQ(calc_endstop_rate({-100., 0., 0., 0.}, {200., 0., 0., 0.}, 50.0, {24000.0}), 6.0 / 24000.0);
  KC_CHECK_BITS_EQ(calc_endstop_rate({-100., 0., 0., 0.}, {200., 0., 0., 0.}, 50.0, {10000.0, 24000.0}), 6.0 / 24000.0);   // the maximum over the endstop's steppers
  KC_CHECK_BITS_EQ(calc_endstop_rate({0., 0., 0., 0.}, {0., 0., 0., 0.}, 50.0, {0.0}), 0.001);   // max_steps <= 0.
}
KC_TEST(p4hom_multi_complete) {   // :13-23: one completion is returned as is; two give a new completion that is not complete yet
  HmRig r(kHmMcu); auto c1 = r.f.printer->reactor().completion(); auto c2 = r.f.printer->reactor().completion(); CHECK(multi_complete(*r.f.printer, {c1}) == c1);
  auto m = multi_complete(*r.f.printer, {c1, c2}); CHECK(m != c1 && m != c2 && !m->test());
}
KC_TEST(p4hom_homing_move_needs_a_toolhead) { HmRig r(kHmMcu); KC_CHECK_EQ(hm_err_of([&] { HomingMove m(*r.f.printer, {}); }), std::string("Unknown config object 'toolhead'")); }   // :46-52
KC_TEST(p4hom_homing_move_endstop_list_and_no_movement) {   // :53-54, 153-159: debuginput is set in kc, so check_no_movement is None
  HmRig r(hm_probe_cfg()); HmEndstop a(r.f.mcu()), b(r.f.mcu()); HomingMove m(*r.f.printer, {{&a, "x"}, {&b, "y"}}); std::vector<EndstopObject*> es = m.get_mcu_endstops();
  KC_CHECK_EQ(es.size(), (size_t)2); CHECK(es[0] == &a && es[1] == &b); CHECK(!m.check_no_movement().has_value());
}
KC_TEST(p4hom_g28_guard_motor_off_and_rethrow) {   // :282-287: a command error outside shutdown calls stepper_enable.motor_off() and rethrows the same text; success calls nothing
  HmRig r(kHmMcu); auto se = r.add_stepper_enable(); PrinterHoming hg(*r.f.printer);
  KC_CHECK_EQ(hm_err_of([&] { hg.run_guarded([] { throw ph::kc::CommandError("boom"); }); }), std::string("boom")); KC_CHECK_EQ(se->motor_offs, 1); hg.run_guarded([] {}); KC_CHECK_EQ(se->motor_offs, 1);
}
KC_TEST(p4hom_g28_guard_shutdown_text) {   // :283-285: during shutdown the text is replaced and motor_off is not called
  HmRig r(kHmMcu); auto se = r.add_stepper_enable(); PrinterHoming hg(*r.f.printer); r.f.printer->invoke_shutdown("m");
  KC_CHECK_EQ(hm_err_of([&] { hg.run_guarded([] { throw ph::gc::CommandError("boom"); }); }), std::string("Homing failed due to printer shutdown")); KC_CHECK_EQ(se->motor_offs, 0);
}
