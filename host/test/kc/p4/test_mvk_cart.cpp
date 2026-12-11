// SPDX-License-Identifier: GPL-3.0-only
// The CartKinematics runtime of the mvk track (contract 4.17, 3.5): K/kinematics/cartesian.py on the MkFixture.
#include "../kctest.h"
#include "mvk_testenv.h"
#include "../../../src/kc/motion/kinematics_impl.h"
#include "../../../src/kc/motion/move.h"
#include "../../../src/kc/motion/toolhead_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/status.h>
#include <stdexcept>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {
std::string mk_homed(CartKinematics& k) { return k.get_status(0.).find("homed_axes")->as_str(); }
// check_move of a Move(start a, end b, speed 100): the what() of the CommandError it throws, "" when none (toolhead.py:61-64 texts)
std::string mk_cm(MkFixture& f, CartKinematics& k, std::vector<double> a, std::vector<double> b) {
  Move m(*f.toolhead(), a, b, 100.);
  try { k.check_move(m); } catch (const CommandError& e) { return e.what(); }
  return std::string();
}
void mk_home(CartKinematics& k) { k.set_position({0., 0., 0., 0.}, {0, 1, 2}); }
}  // namespace

KC_TEST(p4mvk_env_kinematics_of_the_fixture) {   // K/kinematics/cartesian.py:12-50 through the plan 2 constructor
  MkFixture f(kMkMcu + kMkSections, true); auto th = f.toolhead(); CHECK(th != nullptr); if (!th) return;
  CartKinematics& kin = th->get_kinematics(); KC_CHECK_EQ(kin.rails().size(), (size_t)3);
  CHECK(kin.axes_min() == (std::vector<double>{0., 0., 0., 0.})); CHECK(kin.axes_max() == (std::vector<double>{180., 180., 180., 0.}));
}

KC_TEST(p4mvk_cart_motor_off_event_row_and_no_throw) {   // F2 14: the tail's row names the handler; the handler is no longer a shell (cartesian.py:99-100)
  MkFixture f(kMkMcu + kMkSections, true); const size_t n0 = f.rows().size();
  KC_CHECK_EQ(mk_what_of([&] { f.printer->send_event("stepper_enable:motor_off", EventArgs{}); }), std::string());
  const std::vector<std::string> d = mk_delta(f, n0); KC_CHECK_EQ(d.size(), (size_t)1);
  CHECK(d[0].find("\"ev\":\"send_event\",\"event\":\"stepper_enable:motor_off\",\"handlers\":[\"CartKinematics._motor_off\"]") != std::string::npos);
}

KC_TEST(p4mvk_cart_calc_position_by_rail_name) {   // cartesian.py:54-60
  MkFixture f(kMkMcu + kMkSections, true); CartKinematics& kin = f.toolhead()->get_kinematics();
  CHECK(kin.calc_position({{"stepper_x", 1.5}, {"stepper_y", 2.5}, {"stepper_z", 3.5}}) == (std::vector<double>{1.5, 2.5, 3.5}));
  bool out_of_range_seen = false; try { kin.calc_position({{"stepper_x", 1.0}}); } catch (const std::out_of_range&) { out_of_range_seen = true; }   // a missing name is the Python KeyError: the `map::at` of the body, not a stub's NotPortedError or another error (those fail the test as uncaught)
  CHECK(out_of_range_seen);
}

KC_TEST(p4mvk_cart_set_position_sets_rails_and_limits) {   // cartesian.py:67-75; every rail range is (0, 180)
  MkFixture f(kMkMcu + kMkSections, true); CartKinematics& kin = f.toolhead()->get_kinematics();
  kin.set_position({10., 20., 30., 0.}, {}); KC_CHECK_EQ(mk_homed(kin), std::string());
  const double want[3] = {10., 20., 30.}; for (int i = 0; i < 3; i++) KC_CHECK_BITS_EQ(kin.rails()[i]->get_commanded_position(), want[i]);
  kin.set_position({10., 20., 30., 0.}, {2, 0}); KC_CHECK_EQ(mk_homed(kin), std::string("xz"));   // axis order, not argument order
  kin.set_position({1., 2., 3., 0.}, {1}); KC_CHECK_EQ(mk_homed(kin), std::string("xyz"));
}

KC_TEST(p4mvk_cart_note_z_not_homed_and_motor_off) {   // cartesian.py:76-78, 99-100
  MkFixture f(kMkMcu + kMkSections, true); CartKinematics& kin = f.toolhead()->get_kinematics();
  kin.set_position({0., 0., 0., 0.}, {0, 1, 2}); KC_CHECK_EQ(mk_homed(kin), std::string("xyz"));
  kin.note_z_not_homed(); KC_CHECK_EQ(mk_homed(kin), std::string("xy"));
  f.printer->send_event("stepper_enable:motor_off", EventArgs{}); KC_CHECK_EQ(mk_homed(kin), std::string());
}

KC_TEST(p4mvk_cart_get_status_shape) {   // cartesian.py:124-130; F2 16 (axis_minimum [0,0,0,0], axis_maximum [180,180,180,0] on this config)
  MkFixture f(kMkMcu + kMkSections, true); StatusVal st = f.toolhead()->get_kinematics().get_status(1.0);
  KC_CHECK_EQ(st.entries().size(), (size_t)3); KC_CHECK_EQ(st.entries()[0].first, std::string("homed_axes")); KC_CHECK_EQ(st.entries()[1].first, std::string("axis_minimum")); KC_CHECK_EQ(st.entries()[2].first, std::string("axis_maximum"));
  const StatusVal* mx = st.find("axis_maximum"); CHECK(mx->is_coord()); KC_CHECK_EQ(mx->items().size(), (size_t)4);
  const double want[4] = {180., 180., 180., 0.}; for (int i = 0; i < 4; i++) { KC_CHECK_EQ((int)mx->items()[i].kind(), (int)StatusVal::Kind::Float); KC_CHECK_BITS_EQ(mx->items()[i].as_real(), want[i]); }
  CHECK(st.find("axis_minimum")->is_coord());
}

KC_TEST(p4mvk_cart_check_move_unhomed_text) {   // limits (1.0, -1.0): cartesian.py:101-109
  MkFixture f(kMkMcu + kMkSections, true); CartKinematics& kin = f.toolhead()->get_kinematics();
  KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {10,0,0,0}), std::string("Must home axis first: 10.000 0.000 0.000 [0.000]"));
  KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {0,0,5,0}), std::string("Must home axis first: 0.000 0.000 5.000 [0.000]"));
  KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {0,0,0,5}), std::string());   // an extrude-only move moves no axis: the first flush of m23 passes
  kin.set_position({0., 0., 0., 0.}, {1}); KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {10,10,0,0}), std::string("Must home axis first: 10.000 10.000 0.000 [0.000]"));   // only y is homed
}

KC_TEST(p4mvk_cart_check_move_range_texts) {   // after homing, every rail is (0, 180); REF/m20 K#5 has the same text for X 500
  MkFixture f(kMkMcu + kMkSections, true); CartKinematics& kin = f.toolhead()->get_kinematics(); mk_home(kin);
  KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {500,0,0,0}), std::string("Move out of range: 500.000 0.000 0.000 [0.000]"));
  KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {10,200.5,0,0}), std::string("Move out of range: 10.000 200.500 0.000 [0.000]"));
  KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {0,0,500,0}), std::string("Move out of range: 0.000 0.000 500.000 [0.000]"));
  KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {180,180,0,0}), std::string());   // the limits are inclusive
}

KC_TEST(p4mvk_cart_check_move_xy_passes_unchanged) {   // cartesian.py:115-117: a move without Z keeps the toolhead limits (accel 3000, velocity 100 of the call)
  MkFixture f(kMkMcu + kMkSections, true); CartKinematics& kin = f.toolhead()->get_kinematics(); mk_home(kin);
  Move m(*f.toolhead(), {0,0,0,0}, {10,0,0,0}, 100.); kin.check_move(m);
  KC_CHECK_BITS_EQ(m.accel, 3000.0); KC_CHECK_BITS_EQ(m.max_cruise_v2, 10000.0);
}

KC_TEST(p4mvk_cart_check_move_z_limit_speed) {   // cartesian.py:118-123 with max_z_velocity 15 and max_z_accel 200 (kMkPrinter)
  MkFixture f(kMkMcu + kMkSections, true); CartKinematics& kin = f.toolhead()->get_kinematics(); mk_home(kin);
  Move z(*f.toolhead(), {0,0,0,0}, {0,0,10,0}, 100.); kin.check_move(z);
  KC_CHECK_BITS_EQ(z.accel, 200.0); KC_CHECK_BITS_EQ(z.max_cruise_v2, 225.0); KC_CHECK_BITS_EQ(z.min_move_t, 10.0 / 15.0);
  Move d(*f.toolhead(), {0,0,0,0}, {3,4,12,0}, 100.); kin.check_move(d);   // move_d = 13, z_ratio = 13 / 12
  KC_CHECK_BITS_EQ(d.accel, 200.0 * (13.0 / 12.0));
}

KC_TEST(p4mvk_cart_check_move_untouched_axes_are_not_checked) {   // Review Focus 4, cartesian.py:101-123: the end-position test calls _check_endstops, which tests only the axes that move (move.axes_d[i])
  MkFixture f(kMkMcu + kMkSections, true); CartKinematics& kin = f.toolhead()->get_kinematics();   // fresh: every limit is (1.0, -1.0)
  kin.set_position({0., 0., 0., 0.}, {1});                                                                // only Y homed
  KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {0,10,0,0}), std::string());                                     // x end position 0 is outside (1.0, -1.0) but x does not move
  KC_CHECK_EQ(mk_cm(f, kin, {0,0,0,0}, {5,10,0,0}), std::string("Must home axis first: 5.000 10.000 0.000 [0.000]"));
  kin.set_position({250., 0., 0., 0.}, {0, 1, 2});                                                      // SET_KINEMATIC_POSITION X=250: X outside its (0, 180), Y and Z inside
  KC_CHECK_EQ(mk_cm(f, kin, {250,0,0,0}, {250,10,0,0}), std::string());                                 // Y only: no error
  KC_CHECK_EQ(mk_cm(f, kin, {250,0,0,0}, {260,0,0,0}), std::string("Move out of range: 260.000 0.000 0.000 [0.000]"));   // X further out
  KC_CHECK_EQ(mk_cm(f, kin, {250,0,0,0}, {100,0,0,0}), std::string());                                  // X back inside
}
