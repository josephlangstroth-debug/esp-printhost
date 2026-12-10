// SPDX-License-Identifier: GPL-3.0-only
// The CartKinematics runtime of the mvk track (contract 4.17, 3.5): K/kinematics/cartesian.py on the MkFixture.
#include "../kctest.h"
#include "mvk_testenv.h"
#include "../../../src/kc/motion/kinematics_impl.h"
#include "../../../src/kc/motion/toolhead_impl.h"
#include <ph/kc/events.h>
#include <ph/kc/status.h>
#include <stdexcept>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {
std::string mk_homed(CartKinematics& k) { return k.get_status(0.).find("homed_axes")->as_str(); }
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
