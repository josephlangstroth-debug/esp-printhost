// SPDX-License-Identifier: GPL-3.0-only
// gcm GM.2 (K/extras/gcode_move.py:145-162): the unit and mode commands G20, G21, M82, M83, G90, G91. Unit prefix p4gcm_flags_.
#include "../kctest.h"
#include "gcm_testenv.h"
#include "../../../src/kc/motion/gcode_move_impl.h"
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4gcm_flags_g90_g91_m82_m83) {   // gcode_move.py:151-162
  GmRig r; gm_run(r, "G91"); CHECK(!gm_flag(r, "absolute_coordinates")); CHECK(gm_flag(r, "absolute_extrude")); gm_run(r, "G90"); CHECK(gm_flag(r, "absolute_coordinates"));
  gm_run(r, "M83"); CHECK(!gm_flag(r, "absolute_extrude")); CHECK(gm_flag(r, "absolute_coordinates")); gm_run(r, "M82"); CHECK(gm_flag(r, "absolute_extrude"));
}

KC_TEST(p4gcm_flags_g20_raises_inches_error) {   // :145-147; F2 3.2
  GmRig r; KC_CHECK_EQ(gm_err(r, "G20"), std::string("Machine does not support G20 (inches) command")); CHECK(r.tr.moves.empty());
}

KC_TEST(p4gcm_flags_g21_changes_nothing) {   // :148-150
  GmRig r(true, {1., 2., 3., 4.}); gm_run(r, "G21"); CHECK(r.tr.moves.empty()); CHECK(gm_coord(r, "position") == (std::vector<double>{1., 2., 3., 4.})); CHECK(gm_flag(r, "absolute_coordinates") && gm_flag(r, "absolute_extrude"));
}
