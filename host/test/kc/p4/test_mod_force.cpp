// SPDX-License-Identifier: GPL-3.0-only
// Mod MD.6 (contract 4.11, 4.17, Changes 41; K/extras/force_move.py:16-29, 127-135; F2 7; REF/m01): the free function calc_move_time (values hand-computed
// from :16-29, exact in binary) and the body of SET_KINEMATIC_POSITION against MdToolHead. Unit prefix p4mod_force_.
#include "../kctest.h"
#include "mod_testenv.h"
#include "../../../src/kc/motion/force_move_impl.h"
#include <string>
#include <vector>

using namespace ph::kc;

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
