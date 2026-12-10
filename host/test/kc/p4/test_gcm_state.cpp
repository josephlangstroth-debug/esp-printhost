// SPDX-License-Identifier: GPL-3.0-only
// gcm GM.8 (K/extras/gcode_move.py:209-242): SAVE_GCODE_STATE and RESTORE_GCODE_STATE. Unit prefix p4gcm_state_.
#include "../kctest.h"
#include "gcm_testenv.h"
#include "../../../src/kc/motion/gcode_move_impl.h"
#include <cstddef>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4gcm_state_restore_keeps_last_position_and_rebases_e) {   // :222-237; F2 3.2 (REF/m17 S#9: last_position is NOT restored without MOVE)
  GmRig r(true, {1., 2., 3., 4.}); gm_run(r, "SAVE_GCODE_STATE NAME=s1"); gm_run(r, "G91"); gm_run(r, "M83"); gm_run(r, "M220 S50"); gm_run(r, "G1 X10 E1");   // last {11, 2, 3, 5}
  gm_run(r, "RESTORE_GCODE_STATE NAME=s1"); CHECK(gm_flag(r, "absolute_coordinates") && gm_flag(r, "absolute_extrude")); KC_CHECK_BITS_EQ(gm_real(r, "speed_factor"), 1.0); KC_CHECK_BITS_EQ(gm_real(r, "speed"), 1500.0);
  CHECK(gm_coord(r, "position") == (std::vector<double>{11., 2., 3., 5.})); CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{11., 2., 3., 4.}));   // e_diff 1 moved base[3]
  KC_CHECK_EQ(r.tr.moves.size(), (size_t)1);                                                              // only the G1 moved
}
KC_TEST(p4gcm_state_restore_move) {   // :239-242 (contract 6.2 m31)
  GmRig r(true, {1., 2., 3., 4.}); gm_run(r, "SAVE_GCODE_STATE NAME=s1"); gm_run(r, "G91"); gm_run(r, "M83"); gm_run(r, "G1 X10 E1");
  gm_run(r, "RESTORE_GCODE_STATE NAME=s1 MOVE=1 MOVE_SPEED=30"); KC_CHECK_EQ(r.tr.moves.size(), (size_t)2); if (r.tr.moves.size() != 2) return;
  CHECK(r.tr.moves[1].first == (std::vector<double>{1., 2., 3., 5.})); KC_CHECK_BITS_EQ(r.tr.moves[1].second, 30.0);   // XYZ restored, E kept
  gm_run(r, "RESTORE_GCODE_STATE NAME=s1 MOVE=1"); KC_CHECK_BITS_EQ(r.tr.moves.back().second, 25.0);               // no MOVE_SPEED: the restored speed
}
KC_TEST(p4gcm_state_names_default_case_and_unknown) {   // :211, :223-226 (contract 6.2 m27: "Unknown g-code state: nosuch")
  GmRig r; gm_run(r, "SAVE_GCODE_STATE"); gm_run(r, "G91"); gm_run(r, "RESTORE_GCODE_STATE"); CHECK(gm_flag(r, "absolute_coordinates"));      // both use the name default
  gm_run(r, "SAVE_GCODE_STATE NAME=Foo"); KC_CHECK_EQ(gm_err(r, "RESTORE_GCODE_STATE NAME=foo"), std::string("Unknown g-code state: foo"));
  KC_CHECK_EQ(gm_err(r, "RESTORE_GCODE_STATE NAME=nosuch"), std::string("Unknown g-code state: nosuch")); gm_run(r, "RESTORE_GCODE_STATE NAME=Foo");
  gm_run(r, "G91"); gm_run(r, "SAVE_GCODE_STATE NAME=Foo"); gm_run(r, "G90"); gm_run(r, "RESTORE_GCODE_STATE NAME=Foo"); CHECK(!gm_flag(r, "absolute_coordinates"));   // a second save replaces the first
}
