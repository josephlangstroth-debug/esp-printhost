// SPDX-License-Identifier: GPL-3.0-only
// gcm GM.1 (contract 4.1, 4.2; K/extras/gcode_move.py:89-108): GCodeMove.get_status, its key order, kinds and values. Unit prefix p4gcm_status_.
#include "../kctest.h"
#include "gcm_testenv.h"
#include "../../../src/kc/motion/gcode_move_impl.h"
#include <cstddef>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4gcm_status_initial_values_and_key_order) {   // K/extras/gcode_move.py:97-108; F2 3.5; REF/m05 S#0
  GmRig r; StatusVal s = r.gm->get_status(0.0); std::vector<std::string> keys; for (const auto& e : s.entries()) keys.push_back(e.first);
  KC_CHECK_EQ(keys, (std::vector<std::string>{"speed_factor", "speed", "extrude_factor", "absolute_coordinates", "absolute_extrude", "homing_origin", "position", "gcode_position"}));
  KC_CHECK_BITS_EQ(gm_real(r, "speed_factor"), 1.0); KC_CHECK_BITS_EQ(gm_real(r, "speed"), 1500.0); KC_CHECK_BITS_EQ(gm_real(r, "extrude_factor"), 1.0);   // F2 3.5: 25 / (1 / 60) is exactly 1500.0
  CHECK(gm_flag(r, "absolute_coordinates")); CHECK(gm_flag(r, "absolute_extrude"));
  for (const char* k : {"speed_factor", "speed", "extrude_factor"}) CHECK(s.find(k)->kind() == StatusVal::Kind::Float);
}

KC_TEST(p4gcm_status_coords_are_flagged_lists_of_four_reals) {   // :105-107: Coord(*homing_position), Coord(*last_position), Coord(*_get_gcode_position())
  GmRig r(true, {1., 2., 3., 4.}); StatusVal s = r.gm->get_status(0.0);
  for (const char* k : {"homing_origin", "position", "gcode_position"}) { CHECK(s.find(k)->is_coord()); KC_CHECK_EQ(s.find(k)->items().size(), (size_t)4); }
  CHECK(gm_coord(r, "position") == (std::vector<double>{1., 2., 3., 4.})); CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{1., 2., 3., 4.})); CHECK(gm_coord(r, "homing_origin") == (std::vector<double>{0., 0., 0., 0.}));
}
