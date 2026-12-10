// SPDX-License-Identifier: GPL-3.0-only
// gcm GM.4 (K/extras/gcode_move.py:126-139): the E and F branches of G1. Unit prefix p4gcm_g1_.
#include "../kctest.h"
#include "gcm_testenv.h"
#include "../../../src/kc/motion/gcode_move_impl.h"
#include <cstddef>
#include <string>

using namespace ph::kc;

KC_TEST(p4gcm_g1_f_sets_speed_times_factor) {   // :134-139; F2 3.2: F becomes F * speed_factor, reported as speed / speed_factor
  GmRig r; gm_run(r, "G1 X30 F6000"); KC_CHECK_EQ(r.tr.moves.size(), (size_t)1); if (r.tr.moves.empty()) return;
  KC_CHECK_BITS_EQ(r.tr.moves[0].second, 6000. * (1. / 60.)); CHECK(gm_near(gm_real(r, "speed"), 6000.0));
  gm_run(r, "G1 X40"); KC_CHECK_BITS_EQ(r.tr.moves.back().second, 6000. * (1. / 60.));   // no F: the stored speed stays
}
KC_TEST(p4gcm_g1_e_absolute_and_relative_rules) {   // :126-133
  GmRig r; gm_run(r, "G1 E5"); KC_CHECK_BITS_EQ(r.gm->last_position()[3], 5.0);                         // G90 and M82: absolute
  gm_run(r, "M83"); gm_run(r, "G1 E1"); KC_CHECK_BITS_EQ(r.gm->last_position()[3], 6.0);               // relative extrusion
  gm_run(r, "M82"); gm_run(r, "G1 E2"); KC_CHECK_BITS_EQ(r.gm->last_position()[3], 2.0);               // absolute again: v + base
  gm_run(r, "G91"); gm_run(r, "G1 E1"); KC_CHECK_BITS_EQ(r.gm->last_position()[3], 3.0);               // relative coordinates make E relative too
  gm_run(r, "G90"); gm_run(r, "G1 E4"); KC_CHECK_BITS_EQ(r.gm->last_position()[3], 4.0);
}
KC_TEST(p4gcm_g1_invalid_speed_keeps_partial_update) {   // :136-138; contract 6.2 m25
  GmRig r; KC_CHECK_EQ(gm_err(r, "G1 X10 F-5"), std::string("Invalid speed in 'G1 X10 F-5'")); KC_CHECK_BITS_EQ(r.gm->last_position()[0], 10.0); CHECK(r.tr.moves.empty());
  KC_CHECK_EQ(gm_err(r, "G1 F0"), std::string("Invalid speed in 'G1 F0'")); KC_CHECK_BITS_EQ(gm_real(r, "speed"), 1500.0);   // the stored speed did not change
}
