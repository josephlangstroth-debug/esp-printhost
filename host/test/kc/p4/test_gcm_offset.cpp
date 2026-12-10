// SPDX-License-Identifier: GPL-3.0-only
// gcm GM.7 (K/extras/gcode_move.py:189-208): SET_GCODE_OFFSET. Unit prefix p4gcm_offset_.
#include "../kctest.h"
#include "gcm_testenv.h"
#include "../../../src/kc/motion/gcode_move_impl.h"
#include <cstddef>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4gcm_offset_absolute_and_adjust) {   // :192-202; F2 3.2 (contract 6.2 m30)
  GmRig r; gm_run(r, "SET_GCODE_OFFSET X=1.5 Y=-2"); CHECK(gm_coord(r, "homing_origin") == (std::vector<double>{1.5, -2., 0., 0.})); CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{-1.5, 2., 0., 0.})); CHECK(r.tr.moves.empty());
  gm_run(r, "SET_GCODE_OFFSET Z_ADJUST=0.25"); CHECK(gm_coord(r, "homing_origin")[2] == 0.25);
  gm_run(r, "SET_GCODE_OFFSET X_ADJUST=0.5"); CHECK(gm_coord(r, "homing_origin")[0] == 2.0);            // offset = 0.5 + homing_position[0] (1.5)
  gm_run(r, "G1 X10 Y10 Z10"); CHECK(r.tr.moves.back().first == (std::vector<double>{12., 8., 10.25, 0.}));   // v + base_position
}
KC_TEST(p4gcm_offset_move_forms) {   // :203-208
  GmRig r; gm_run(r, "SET_GCODE_OFFSET X=1.5 Y=-2 Z=0.25"); gm_run(r, "G1 X10 Y10 Z10 F3000");            // last {11.5, 8, 10.25, 0}
  gm_run(r, "SET_GCODE_OFFSET X=0 Y=0 MOVE=1 MOVE_SPEED=20"); KC_CHECK_EQ(r.tr.moves.size(), (size_t)2);
  CHECK(r.tr.moves.back().first == (std::vector<double>{10., 10., 10.25, 0.})); KC_CHECK_BITS_EQ(r.tr.moves.back().second, 20.0);   // deltas -1.5 and 2 are added to last_position
  CHECK(gm_coord(r, "homing_origin") == (std::vector<double>{0., 0., 0.25, 0.})); CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{10., 10., 10., 0.}));
  gm_run(r, "SET_GCODE_OFFSET Z=0.25 MOVE=1"); KC_CHECK_EQ(r.tr.moves.size(), (size_t)3); KC_CHECK_BITS_EQ(r.tr.moves.back().second, 3000. * (1. / 60.));   // no MOVE_SPEED: the current speed
  gm_run(r, "SET_GCODE_OFFSET Z=0.5 MOVE=0"); KC_CHECK_EQ(r.tr.moves.size(), (size_t)3);                  // MOVE=0 moves nothing
}
KC_TEST(p4gcm_offset_errors_keep_partial_update) {   // K/gcode.py:62-85 texts; the axes before the failure stay applied
  GmRig r; KC_CHECK_EQ(gm_err(r, "SET_GCODE_OFFSET X=abc"), std::string("Error on 'SET_GCODE_OFFSET X=abc': unable to parse abc"));
  KC_CHECK_EQ(gm_err(r, "SET_GCODE_OFFSET X=3 MOVE=1 MOVE_SPEED=0"), std::string("Error on 'SET_GCODE_OFFSET X=3 MOVE=1 MOVE_SPEED=0': MOVE_SPEED must be above 0.0"));
  CHECK(gm_coord(r, "homing_origin")[0] == 3.0); CHECK(r.tr.moves.empty());
}
