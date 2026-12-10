// SPDX-License-Identifier: GPL-3.0-only
// The CartKinematics runtime of the mvk track (contract 4.17, 3.5): K/kinematics/cartesian.py on the MkFixture.
#include "../kctest.h"
#include "mvk_testenv.h"
#include "../../../src/kc/motion/kinematics_impl.h"
#include "../../../src/kc/motion/toolhead_impl.h"
#include <ph/kc/events.h>
#include <string>
#include <vector>

using namespace ph::kc;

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
