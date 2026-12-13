// SPDX-License-Identifier: GPL-3.0-only
// Mod MD.6 and MD.11 (contract 4.11, 4.17, Changes 41; K/extras/force_move.py:9-29, 58-135; F2 0.10, 7; REF/m01): the free function calc_move_time (values
// hand-computed from :16-29, exact in binary), the body of SET_KINEMATIC_POSITION against MdToolHead, and (MD.11) FORCE_MOVE and STEPPER_BUZZ: the toolhead
// calls in order, the dwells, the enable line and the stepper put back. The trace of the steps and the trapq_append tape rows are compared by G5 on m33,
// not here. Unit prefix p4mod_force_.
#include "../kctest.h"
#include "mod_testenv.h"
#include "../../../src/kc/motion/force_move_impl.h"
#include "../../../src/kc/motion/stepper_enable_impl.h"
#include "../../../src/kc/motion/stepper_impl.h"
#include <ph/kc/config.h>
#include <ph/kc/pynum.h>
#include <cstddef>
#include <memory>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

// The MD.11 setup of every FORCE_MOVE and STEPPER_BUZZ test: the fixture of a pin-less stepper_x (a dummy enable line) and [force_move] with FORCE_MOVE
// enabled, an MdToolHead whose last move time is 2.0, the loaded stepper_enable and force_move objects, and stepper_x on its own cartesian kinematics,
// registered with both through one named Config (register_stepper takes Config&). The tests bind the members with `auto& [f, th, en, fm, x] = rig;`.
struct MdForceRig {
  MdFixture f;
  std::shared_ptr<MdToolHead> th;
  std::shared_ptr<StepperEnableImpl> en;
  std::shared_ptr<ForceMoveImpl> fm;
  std::unique_ptr<McuStepperImpl> x;

  MdForceRig() : f(kMdMcu + md_pinless(kMdStepperX) + "[force_move]\nenable_force_move: True\n") {
    th = md_toolhead(f);
    th->last_move_time = 2.0;
    en = md_load<StepperEnableImpl>(f, "stepper_enable");
    fm = md_load<ForceMoveImpl>(f, "force_move");
    x = md_stepper(f, "stepper_x", "PE2", "!PE3", 40.0);
    x->setup_itersolve_cartesian('x');
    Config xc = f.root.getsection("stepper_x");
    en->register_stepper(xc, *x);
    fm->register_stepper(xc, *x);
  }
};

}  // namespace

KC_TEST(p4mod_force_calc_move_time_cruise) {   // :21-22 (accel 0): dist 10, speed 50 -> (1, 0, 10/50, 50)
  MoveTime m = calc_move_time(10., 50., 0.); KC_CHECK_BITS_EQ(m.axis_r, 1.0); KC_CHECK_BITS_EQ(m.accel_t, 0.0); KC_CHECK_BITS_EQ(m.cruise_t, 0.2); KC_CHECK_BITS_EQ(m.cruise_v, 50.0);
}

KC_TEST(p4mod_force_calc_move_time_accel) {   // :23-29: 10 * 500 is not below 50**2: accel_t 0.1, accel_decel_d 5.0, cruise_t 0.1; and 1 * 100 < 2500 limits the speed to sqrt(100) = 10
  MoveTime a = calc_move_time(10., 50., 500.); KC_CHECK_BITS_EQ(a.accel_t, 0.1); KC_CHECK_BITS_EQ(a.cruise_t, 0.1); KC_CHECK_BITS_EQ(a.cruise_v, 50.0);
  MoveTime b = calc_move_time(1., 50., 100.); KC_CHECK_BITS_EQ(b.cruise_v, 10.0); KC_CHECK_BITS_EQ(b.accel_t, 0.1); KC_CHECK_BITS_EQ(b.cruise_t, 0.0);
}

KC_TEST(p4mod_force_calc_move_time_negative_and_zero) {   // :18-21: a negative distance flips axis_r; a zero distance takes the cruise branch (0 / speed) even with accel
  MoveTime n = calc_move_time(-10., 50., 0.); KC_CHECK_BITS_EQ(n.axis_r, -1.0); KC_CHECK_BITS_EQ(n.cruise_t, 0.2);
  MoveTime z = calc_move_time(0., 50., 500.); KC_CHECK_BITS_EQ(z.axis_r, 1.0); KC_CHECK_BITS_EQ(z.accel_t, 0.0); KC_CHECK_BITS_EQ(z.cruise_t, 0.0); KC_CHECK_BITS_EQ(z.cruise_v, 50.0);
}

KC_TEST(p4mod_force_calc_move_time_underflow_zero_division) {   // :23-28 (final review): 1e-170 * 1e-170 underflows to 0.0 < 5**2, so speed = sqrt(0.0) = 0.0, accel_t = 0.0, and (1e-170 - 0.0) / 0.0 is Python's ZeroDivisionError, never an infinite cruise time; a negative distance is flipped first and raises the same
  KC_CHECK_EQ(md_what_of([] { calc_move_time(1e-170, 5., 1e-170); }), std::string("float division by zero"));
  KC_CHECK_EQ(md_what_of([] { calc_move_time(-1e-170, 5., 1e-170); }), std::string("float division by zero"));
  bool zero_division = false;
  try { calc_move_time(1e-170, 5., 1e-170); } catch (const pynum::PyError& e) { zero_division = e.kind() == pynum::PyError::Kind::ZeroDivision; }
  CHECK(zero_division);
}

KC_TEST(p4mod_force_force_move_underflow_zero_division) {   // :77-85 (final review): FORCE_MOVE raises inside manual_move after _force_enable, the flush and the stepper switch-over, before its toolhead calls (no last move time, no note, no move dwell); Klipper has no finally, so the stepper keeps force_move's kinematics and trapq; the dispatch loop turns the exception into the internal error (gcode.py:218-222)
  bool raises = false;   // the bound: without the ZeroDivisionError the command would hand generate_steps and dwell an infinite time, so it runs only after this
  try { calc_move_time(1e-170, 5., 1e-170); } catch (const pynum::PyError& e) { raises = e.kind() == pynum::PyError::Kind::ZeroDivision; }
  CHECK(raises);
  if (!raises) return;
  MdForceRig rig; [[maybe_unused]] auto& [f, th, en, fm, x] = rig;
  auto* sk = x->get_stepper_kinematics(); auto* tq = x->get_trapq();
  MdFixture& mf = rig.f;   // a lambda cannot capture a structured binding in C++17
  KC_CHECK_EQ(md_what_of([&] { md_run(mf, "FORCE_MOVE STEPPER=stepper_x DISTANCE=1e-170 VELOCITY=5 ACCEL=1e-170"); }), std::string("float division by zero"));
  KC_CHECK_EQ(th->log, (std::vector<std::string>{"get_last_move_time", "dwell 0.1", "flush_step_generation"})); KC_CHECK_EQ(th->dwells.size(), (size_t)1);
  CHECK(en->lookup_enable("stepper_x").is_motor_enabled()); CHECK(x->get_stepper_kinematics() != sk); CHECK(x->get_trapq() != tq);
}

KC_TEST(p4mod_force_set_kinematic_position) {   // :127-135: missing axes keep the current value, the extruder coordinate is kept (get_position writes no log row)
  MdFixture f(kMdMcu + "[force_move]\nenable_force_move: True\n"); auto th = md_toolhead(f); th->pos = {1., 2., 3., 4.5}; md_load<ForceMoveImpl>(f, "force_move");
  KC_CHECK_EQ(md_run(f, "SET_KINEMATIC_POSITION X=10 Z=0").error, std::string());
  KC_CHECK_EQ(th->log, (std::vector<std::string>{"get_last_move_time", "set_position 10,2,0,4.5 0,1,2"}));
}

KC_TEST(p4mod_force_set_kinematic_position_defaults) {   // m01-m20 pass X=0 Y=0 Z=0; no parameter keeps all three
  MdFixture f(kMdMcu + "[force_move]\nenable_force_move: True\n"); auto th = md_toolhead(f); th->pos = {1., 2., 3., 4.5}; md_load<ForceMoveImpl>(f, "force_move");
  md_run(f, "SET_KINEMATIC_POSITION"); KC_CHECK_EQ(th->log.back(), std::string("set_position 1,2,3,4.5 0,1,2"));
  md_run(f, "SET_KINEMATIC_POSITION X=0 Y=0 Z=0"); KC_CHECK_EQ(th->log.back(), std::string("set_position 0,0,0,4.5 0,1,2"));
}

KC_TEST(p4mod_force_force_move_log_no_accel) {   // F2 7: _force_enable (last move time, motor_enable, dwell .1), then manual_move: flush, last move time, note (2.0 + 0 + 0.2 + 0), dwell 0.2, flush
  MdForceRig rig; [[maybe_unused]] auto& [f, th, en, fm, x] = rig;
  KC_CHECK_EQ(md_run(f, "FORCE_MOVE STEPPER=stepper_x DISTANCE=10 VELOCITY=50").error, std::string());
  KC_CHECK_EQ(th->log, (std::vector<std::string>{"get_last_move_time", "dwell 0.1", "flush_step_generation", "get_last_move_time", "note_mcu_movequeue_activity 2.2", "dwell 0.2", "flush_step_generation"})); CHECK(en->lookup_enable("stepper_x").is_motor_enabled());
}

KC_TEST(p4mod_force_force_move_log_accel) {   // ACCEL=500: accel_t 0.1, cruise_t 0.1; Python's left-to-right sum
  MdForceRig rig; [[maybe_unused]] auto& [f, th, en, fm, x] = rig;
  md_run(f, "FORCE_MOVE STEPPER=stepper_x DISTANCE=10 VELOCITY=50 ACCEL=500"); KC_CHECK_EQ(th->dwells.size(), (size_t)2); KC_CHECK_BITS_EQ(th->dwells[1], 0.1 + 0.1 + 0.1);
}

KC_TEST(p4mod_force_force_move_restores_stepper) {   // :80-92: kinematics and trapq are put back
  MdForceRig rig; [[maybe_unused]] auto& [f, th, en, fm, x] = rig;
  auto* sk = x->get_stepper_kinematics(); auto* tq = x->get_trapq(); md_run(f, "FORCE_MOVE STEPPER=stepper_x DISTANCE=10 VELOCITY=50"); CHECK(x->get_stepper_kinematics() == sk); CHECK(x->get_trapq() == tq);
}

KC_TEST(p4mod_force_force_move_errors) {   // :96-100 and gcode.py:67-78; no toolhead call happens before the reads succeed
  MdForceRig rig; [[maybe_unused]] auto& [f, th, en, fm, x] = rig;
  KC_CHECK_EQ(md_run(f, "FORCE_MOVE STEPPER=nosuch DISTANCE=1 VELOCITY=5").error, std::string("Unknown stepper nosuch"));
  KC_CHECK_EQ(md_run(f, "FORCE_MOVE STEPPER=stepper_x DISTANCE=1 VELOCITY=0").error, std::string("Error on 'FORCE_MOVE STEPPER=stepper_x DISTANCE=1 VELOCITY=0': VELOCITY must be above 0.0"));
  KC_CHECK_EQ(md_run(f, "FORCE_MOVE STEPPER=stepper_x VELOCITY=5").error, std::string("Error on 'FORCE_MOVE STEPPER=stepper_x VELOCITY=5': missing DISTANCE"));
  KC_CHECK_EQ(md_run(f, "FORCE_MOVE STEPPER=stepper_x DISTANCE=1 VELOCITY=5 ACCEL=-1").error, std::string("Error on 'FORCE_MOVE STEPPER=stepper_x DISTANCE=1 VELOCITY=5 ACCEL=-1': ACCEL must have minimum of 0.0"));
  KC_CHECK_EQ(th->log.size(), (size_t)0);
}

KC_TEST(p4mod_force_enabled_stepper_keeps_enable) {   // :63-67: an enabled stepper gets no motor_enable and no 0.1 dwell
  MdForceRig rig; [[maybe_unused]] auto& [f, th, en, fm, x] = rig;
  en->lookup_enable("stepper_x").motor_enable(1.0); md_run(f, "FORCE_MOVE STEPPER=stepper_x DISTANCE=10 VELOCITY=50");
  KC_CHECK_EQ(th->log.front(), std::string("get_last_move_time")); KC_CHECK_EQ(th->log[1], std::string("flush_step_generation")); CHECK(en->lookup_enable("stepper_x").is_motor_enabled());
}

KC_TEST(p4mod_force_buzz_disabled_stepper) {   // F2 7, :58-76, 102-115: dwell 0.1 after the enable, ten (0.25, 0.05, 0.25, 0.45) groups (a buzz move is calc_move_time(1, 4, 0): cruise 0.25), then dwell 0.1, last move time, disable, dwell 0.1
  MdForceRig rig; [[maybe_unused]] auto& [f, th, en, fm, x] = rig;
  KC_CHECK_EQ(md_run(f, "STEPPER_BUZZ STEPPER=stepper_x").error, std::string()); const auto& d = th->dwells; KC_CHECK_EQ(d.size(), (size_t)43); KC_CHECK_BITS_EQ(d[0], 0.1);
  for (size_t i = 0; i < 10; i++) { KC_CHECK_BITS_EQ(d[1 + 4 * i], 0.25); KC_CHECK_BITS_EQ(d[2 + 4 * i], 0.05); KC_CHECK_BITS_EQ(d[3 + 4 * i], 0.25); KC_CHECK_BITS_EQ(d[4 + 4 * i], 0.45); }
  KC_CHECK_BITS_EQ(d[41], 0.1); KC_CHECK_BITS_EQ(d[42], 0.1); CHECK(!en->lookup_enable("stepper_x").is_motor_enabled());
}

KC_TEST(p4mod_force_buzz_enabled_stepper) {   // was_enable true: no extra dwells, the stepper stays enabled
  MdForceRig rig; [[maybe_unused]] auto& [f, th, en, fm, x] = rig;
  en->lookup_enable("stepper_x").motor_enable(1.0); md_run(f, "STEPPER_BUZZ STEPPER=stepper_x"); KC_CHECK_EQ(th->dwells.size(), (size_t)40); CHECK(en->lookup_enable("stepper_x").is_motor_enabled());
}

KC_TEST(p4mod_force_buzz_unknown_stepper) {
  MdForceRig rig; [[maybe_unused]] auto& [f, th, en, fm, x] = rig;
  KC_CHECK_EQ(md_run(f, "STEPPER_BUZZ STEPPER=nosuch").error, std::string("Unknown stepper nosuch")); KC_CHECK_EQ(th->log.size(), (size_t)0);
}

KC_TEST(p4mod_force_buzz_radians_pair) {   // :11-12, 108-109 (needs `py_radians`, exchange X5): a rotary stepper moves math.radians(1.) at that over .250
  MdForceRig rig; [[maybe_unused]] auto& [f, th, en, fm, x] = rig;
  KC_CHECK_BITS_EQ(pynum::py_radians(1.0), 0.017453292519943295);
  auto r = md_stepper_radians(f, "stepper_r", "PE5", "!PE6", 40.0); r->setup_itersolve_cartesian('x');   // no enable pin: registered with stepper_x's pin-less section
  Config sc = f.root.getsection("stepper_x"); en->register_stepper(sc, *r); fm->register_stepper(sc, *r);
  MoveTime m = calc_move_time(0.017453292519943295, 0.017453292519943295 / 0.25, 0.);
  md_run(f, "STEPPER_BUZZ STEPPER=stepper_r"); KC_CHECK_BITS_EQ(th->dwells[1], 0. + m.cruise_t + 0.);   // dwells[0] is the 0.1 of _force_enable
}
