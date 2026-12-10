// SPDX-License-Identifier: GPL-3.0-only
// The McuStepperImpl position arithmetic, axis queries, rotation distance and direction, borrowed kinematics and active callbacks of the mvk track (contract 4.17, 4.11): K/stepper.py on the MkFixture.
#include "../kctest.h"
#include "mvk_testenv.h"
#include "../../../src/kc/motion/stepper_impl.h"
#include <ph/kc/chelper.h>
#include <ph/kc/chips.h>
#include <ph/kc/events.h>
#include <ph/kc/units/stepper.h>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

using namespace ph::kc;

KC_TEST(p4mvk_stepper_set_position_keeps_mcu_position) {   // K/stepper.py:132-137: get_mcu_position, itersolve_set_position, _set_mcu_position
  MkFixture f(kMkMcu); auto s = mk_stepper(f);
  s->set_position({1.5, 7.0, 9.0}); KC_CHECK_BITS_EQ(s->get_commanded_position(), 1.5); KC_CHECK_EQ(s->get_mcu_position(), 0);
  KC_CHECK_BITS_EQ(s->mcu_to_commanded_position(0), 1.5);
  s->set_mcu_position(100); s->set_position({-2.0, 0., 0.});   // offset 0.78125 - 1.5 = -0.71875, then 2.78125
  KC_CHECK_BITS_EQ(s->get_commanded_position(), -2.0); KC_CHECK_EQ(s->get_mcu_position(), 100); KC_CHECK_BITS_EQ(s->mcu_to_commanded_position(100), -2.0);
}

KC_TEST(p4mvk_stepper_mcu_to_commanded_position_formula) {   // K/stepper.py:157-158: mcu_pos * step_dist - offset
  MkFixture f(kMkMcu); auto s = mk_stepper(f); s->set_mcu_position(-64);   // offset = -64 * 2^-7 - 0 = -0.5
  KC_CHECK_BITS_EQ(s->mcu_to_commanded_position(-64), 0.0); KC_CHECK_BITS_EQ(s->mcu_to_commanded_position(0), 0.5); KC_CHECK_BITS_EQ(s->mcu_to_commanded_position(192), 2.0);
}

KC_TEST(p4mvk_stepper_calc_position_from_coord_per_axis) {   // K/stepper.py:128-131 over the cartesian kinematics of each axis
  MkFixture f(kMkMcu); auto x = mk_stepper(f, "PE2", "!PE3", 'x'); auto y = mk_stepper(f, "PE5", "!PE6", 'y'); auto z = mk_stepper(f, "PD4", "!PD5", 'z');
  const std::vector<double> c{1.5, 7.0, 9.0};
  KC_CHECK_BITS_EQ(x->calc_position_from_coord(c), 1.5); KC_CHECK_BITS_EQ(y->calc_position_from_coord(c), 7.0); KC_CHECK_BITS_EQ(z->calc_position_from_coord(c), 9.0);
}

KC_TEST(p4mvk_stepper_axis_flags_oid_and_radians) {   // K/stepper.py:231-234 (itersolve.c:235-240: a char outside x..z is 0), :61-63, :106-107
  MkFixture f(kMkMcu); auto x = mk_stepper(f, "PE2", "!PE3", 'x'); auto z = mk_stepper(f, "PD4", "!PD5", 'z');
  CHECK(x->is_active_axis('x')); CHECK(!x->is_active_axis('y')); CHECK(!x->is_active_axis('z')); CHECK(z->is_active_axis('z')); CHECK(!z->is_active_axis('e'));
  McuStepper& base = *x; KC_CHECK_EQ(base.get_oid(), 0); KC_CHECK_EQ(z->get_oid(), 1);
  KcPinParams& sp = f.printer->pins().lookup_pin("PD7", true); KcPinParams& dp = f.printer->pins().lookup_pin("!PD8", true);
  McuStepperImpl r(*f.printer, "stepper_r", sp, dp, 6.283185307179586, 4096.0, std::nullopt, true);
  CHECK(r.units_in_radians()); CHECK(!x->units_in_radians());
}

KC_TEST(p4mvk_stepper_past_position_before_during_after) {   // K/stepper.py:152-156 over stepcompress.c:586-612
  MkFixture f(kMkMcu); chelper::Trapq tq; auto s = mk_stepper(f); s->set_trapq(&tq); f.identify(); f.connect();
  tq.append(0.0, 0.0, 1.0, 0.0, 0., 0., 0., 1., 0., 0., 1.0, 1.0, 0.0);   // print_time, accel_t, cruise_t, decel_t, start xyz, axes_r xyz, start_v, cruise_v, accel
  KC_CHECK_EQ(mk_what_of([&] { s->generate_steps(2.0); f.mcu().flush_moves(2.0, 0.0); }), std::string());
  KC_CHECK_EQ(s->get_past_mcu_position(0.0), 0); KC_CHECK_EQ(s->get_past_mcu_position(0.5), 64);
  KC_CHECK_EQ(s->get_past_mcu_position(1.5), 128); KC_CHECK_EQ(s->get_past_mcu_position(2.0), 128);
}

KC_TEST(p4mvk_stepper_rotation_distance_keeps_mcu_position) {   // K/stepper.py:110-117: the new step_dist is used by the inner get_mcu_position, then the outer _set_mcu_position restores
  MkFixture f(kMkMcu); auto s = mk_stepper(f); s->set_mcu_position(100); s->set_rotation_distance(16.0);
  KC_CHECK_BITS_EQ(s->step_dist(), 0.00390625); KC_CHECK_EQ(s->get_mcu_position(), 100); KC_CHECK_BITS_EQ(s->mcu_to_commanded_position(100), 0.0);
  auto rd = s->get_rotation_distance(); KC_CHECK_BITS_EQ(rd.first, 16.0); KC_CHECK_EQ(rd.second, (int64_t)4096);
}

KC_TEST(p4mvk_stepper_dir_inverted_event_and_state) {   // K/stepper.py:118-127; "!PE3" gives invert 1, so the pair starts as (true, true)
  MkFixture f(kMkMcu); auto s = mk_stepper(f); std::vector<void*> seen;
  f.printer->register_event_handler("stepper:set_dir_inverted", "MvkTest.dir", [&](const EventArgs& a) { seen.push_back(a.object); });
  CHECK(s->get_dir_inverted() == std::make_pair(true, true));
  s->set_dir_inverted(true); KC_CHECK_EQ(seen.size(), (size_t)0);   // unchanged: no event
  s->set_dir_inverted(false); CHECK(s->get_dir_inverted() == std::make_pair(false, true)); KC_CHECK_EQ(seen.size(), (size_t)1); CHECK(seen[0] == static_cast<McuStepper*>(s.get()));
  s->set_dir_inverted(false); KC_CHECK_EQ(seen.size(), (size_t)1);
  s->set_dir_inverted(true); CHECK(s->get_dir_inverted() == std::make_pair(true, true)); KC_CHECK_EQ(seen.size(), (size_t)2);
}

KC_TEST(p4mvk_stepper_borrowed_kinematics_swap_and_restore) {   // F2 0.10; K/extras/force_move.py:80-92, K/stepper.py:167-176
  MkFixture f(kMkMcu); auto s = mk_stepper(f); chelper::StepperKinematics shared = chelper::StepperKinematics::cartesian('x');
  chelper::StepperKinematics* own = s->get_stepper_kinematics(); s->set_mcu_position(100);
  CHECK(s->set_stepper_kinematics_borrowed(shared) == own); CHECK(s->get_stepper_kinematics() == &shared); KC_CHECK_EQ(s->get_mcu_position(), 100);
  CHECK(s->set_stepper_kinematics(own) == &shared); CHECK(s->get_stepper_kinematics() == own); KC_CHECK_EQ(s->get_mcu_position(), 100);
  KC_CHECK_EQ(mk_what_of([&] { s->set_stepper_kinematics(&shared); }), std::string("set_stepper_kinematics: the kinematics is not owned by this stepper"));   // a borrowed one is never adopted
}

KC_TEST(p4mvk_stepper_active_callbacks_run_once_with_first_active_time) {   // K/stepper.py:216-229; REF/m01 tape rows 114-115 (check_active returns the first move's print time)
  MkFixture f(kMkMcu); chelper::Trapq tq; auto s = mk_stepper(f); s->set_trapq(&tq); f.identify(); f.connect();
  tq.append(0.25, 0.0, 1.0, 0.0, 0., 0., 0., 1., 0., 0., 1.0, 1.0, 0.0);   // trapq.c:98-116 puts the inactive null move [0, 0.25] in front
  int calls = 0; double seen = -1.; s->add_active_callback([&](double t) { calls++; seen = t; });
  s->generate_steps(0.1); KC_CHECK_EQ(calls, 0); KC_CHECK_EQ(s->active_callback_count(), (size_t)1);   // the null move ends after the flush time
  s->generate_steps(0.5); KC_CHECK_EQ(calls, 1); KC_CHECK_BITS_EQ(seen, 0.25); KC_CHECK_EQ(s->active_callback_count(), (size_t)0);
  s->generate_steps(0.6); KC_CHECK_EQ(calls, 1);
}

KC_TEST(p4mvk_stepper_active_callback_added_during_run_is_kept) {   // K/stepper.py:222-226: the list is replaced before the callbacks run (motor_disable re-arms from outside, stepper_enable.py:67)
  MkFixture f(kMkMcu); chelper::Trapq tq; auto s = mk_stepper(f); s->set_trapq(&tq); f.identify(); f.connect();
  tq.append(0.25, 0.0, 1.0, 0.0, 0., 0., 0., 1., 0., 0., 1.0, 1.0, 0.0);
  int calls = 0; McuStepperImpl* sp = s.get();
  s->add_active_callback([&](double) { calls++; sp->add_active_callback([&](double) { calls += 10; }); });
  s->generate_steps(0.5); KC_CHECK_EQ(calls, 1); KC_CHECK_EQ(s->active_callback_count(), (size_t)1);
  s->generate_steps(0.6); KC_CHECK_EQ(calls, 11); KC_CHECK_EQ(s->active_callback_count(), (size_t)0);
}
