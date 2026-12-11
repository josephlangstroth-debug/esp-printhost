// SPDX-License-Identifier: GPL-3.0-only
// gcm GM.9 (K/extras/gcode_move.py:243-274): GET_POSITION. Unit prefix p4gcm_position_. The path with a toolhead (the two passes over the steppers and
// calc_position) is observed after HO-M by the G5 tape compare of m32; no test here depends on calc_position.
#include "../kctest.h"
#include "gcm_testenv.h"
#include "../../../src/kc/motion/gcode_move_impl.h"
#include <string>

using namespace ph::kc;

KC_TEST(p4gcm_position_text_format) {   // gcode_move.py:251-273; exact binary values, so the digits are those of Python's "%.6f" and "%d"
  PositionReport p; p.names = {"stepper_x", "stepper_y", "stepper_z"}; p.mcu_pos = {100, -200, 3}; p.commanded = {1.5, -2.25, 0.0}; p.kin_xyz = {1.5, -2.25, 0.0};
  p.toolhead_pos = {1.5, -2.25, 0.0, 0.125}; p.gcode_pos = {1.5, -2.25, 0.0, 0.125}; p.base_pos = {0., 0., 0., 0.}; p.homing_pos = {0., 0., 0.5, 0.};
  KC_CHECK_EQ(format_get_position(p), std::string("mcu: stepper_x:100 stepper_y:-200 stepper_z:3\nstepper: stepper_x:1.500000 stepper_y:-2.250000 stepper_z:0.000000\nkinematic: X:1.500000 Y:-2.250000 Z:0.000000\n"
      "toolhead: X:1.500000 Y:-2.250000 Z:0.000000 E:0.125000\ngcode: X:1.500000 Y:-2.250000 Z:0.000000 E:0.125000\ngcode base: X:0.000000 Y:0.000000 Z:0.000000 E:0.000000\ngcode homing: X:0.000000 Y:0.000000 Z:0.500000"));
}
KC_TEST(p4gcm_position_without_toolhead_is_not_ready) {   // :246-248; the command is registered when_not_ready, the rig has no toolhead object
  GmRig r; KC_CHECK_EQ(gm_err(r, "GET_POSITION"), std::string("Printer not ready"));
}
