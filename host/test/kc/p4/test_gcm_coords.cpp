// SPDX-License-Identifier: GPL-3.0-only
// gcm GM.5, GM.6 (K/extras/gcode_move.py:163-188): G92, M114, M220 and M221. Unit prefixes p4gcm_g92_, p4gcm_m114_, p4gcm_m220_ and p4gcm_m221_.
#include "../kctest.h"
#include "gcm_testenv.h"
#include "../../../src/kc/motion/gcode_move_impl.h"
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4gcm_g92_axes_set_base_position) {   // :163-170; F2 3.2, REF/m16 S#3: G1 X20, then G92 X0 Y0: position [20,0,0,0], gcode_position [0,0,0,0]
  GmRig r; gm_run(r, "G1 X20 F3000"); gm_run(r, "G92 X0 Y0"); CHECK(gm_coord(r, "position") == (std::vector<double>{20., 0., 0., 0.})); CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{0., 0., 0., 0.}));
  gm_run(r, "G1 X10"); CHECK(r.tr.moves.back().first == (std::vector<double>{30., 0., 0., 0.}));        // v + base_position
  gm_run(r, "G1 Z8"); gm_run(r, "G92 Z5"); CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{10., 0., 5., 0.}));   // only the listed axis moves its base
}
KC_TEST(p4gcm_g92_bare_takes_last_position_as_base) {   // :171-172 (contract 6.2 m29)
  GmRig r; gm_run(r, "G1 X5 Y6"); gm_run(r, "G92"); CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{0., 0., 0., 0.})); gm_run(r, "G1 X1"); KC_CHECK_BITS_EQ(r.tr.moves.back().first[0], 6.0);
}
KC_TEST(p4gcm_g92_parse_error_text) {   // K/gcode.py:62-66 through the library getter (the text pinned by p4run_args_float_opt_library_texts)
  GmRig r; KC_CHECK_EQ(gm_err(r, "G92 X1.2.3"), std::string("Error on 'G92 X1.2.3': unable to parse 1.2.3"));
}
KC_TEST(p4gcm_m114_text_format) {   // :173-176: "%.3f", a negative zero keeps its sign, respond_raw has no "// " prefix
  GmRig r(true, {-0.0, 0.0, 12.3456, -7.0}); std::vector<std::string> out = gm_run(r, "M114"); KC_CHECK_EQ(out, (std::vector<std::string>{"X:-0.000 Y:0.000 Z:12.346 E:-7.000"}));
}
KC_TEST(p4gcm_m220_rescales_speed_and_sets_factor) {   // REF/m15 S#2, S#4, S#6 (F2 3.2, 16): the reported speed is the F value, the factor is the percentage / 100
  GmRig r; gm_run(r, "M220 S50"); KC_CHECK_BITS_EQ(gm_real(r, "speed_factor"), 0.5); CHECK(gm_near(gm_real(r, "speed"), 1500.0));
  gm_run(r, "G1 X30 F6000"); CHECK(gm_near(gm_real(r, "speed"), 6000.0)); gm_run(r, "M220 S150"); KC_CHECK_BITS_EQ(gm_real(r, "speed_factor"), 1.5); CHECK(gm_near(gm_real(r, "speed"), 6000.0));
  gm_run(r, "M220 S100"); KC_CHECK_BITS_EQ(gm_real(r, "speed_factor"), 1.0);
}
KC_TEST(p4gcm_m220_m221_above_zero_errors) {   // :179, :184; F2 3.2 (contract 6.2 m27)
  GmRig r; KC_CHECK_EQ(gm_err(r, "M220 S0"), std::string("Error on 'M220 S0': S must be above 0.0")); KC_CHECK_EQ(gm_err(r, "M221 S-1"), std::string("Error on 'M221 S-1': S must be above 0.0"));
  KC_CHECK_BITS_EQ(gm_real(r, "speed_factor"), 1.0); KC_CHECK_BITS_EQ(gm_real(r, "extrude_factor"), 1.0);
}
KC_TEST(p4gcm_m221_rebases_e_and_scales_extrusion) {   // REF/m15 S#7, S#9, S#10: extrude_factor 0.5, then position E 0.5 with gcode_position E 1.0, then 2.0
  GmRig r; gm_run(r, "M221 S50"); KC_CHECK_BITS_EQ(gm_real(r, "extrude_factor"), 0.5); gm_run(r, "M83"); gm_run(r, "G1 X80 Y10 E1 F6000");
  CHECK(gm_coord(r, "position") == (std::vector<double>{80., 10., 0., 0.5})); CHECK(gm_coord(r, "gcode_position") == (std::vector<double>{80., 10., 0., 1.0}));
  gm_run(r, "M221 S200"); KC_CHECK_BITS_EQ(gm_real(r, "extrude_factor"), 2.0); CHECK(gm_coord(r, "gcode_position")[3] == 1.0);        // the base moved: base[3] = 0.5 - 1.0 * 2.0
  gm_run(r, "G1 X100 Y20 E1"); CHECK(gm_coord(r, "position")[3] == 2.5); CHECK(gm_coord(r, "gcode_position")[3] == 2.0);
}
KC_TEST(p4gcm_g92_e_is_scaled_by_extrude_factor) {   // :168-169 (contract 6.2 m40)
  GmRig r; gm_run(r, "M221 S50"); gm_run(r, "G92 E5"); CHECK(gm_coord(r, "position")[3] == 0.0); CHECK(gm_coord(r, "gcode_position")[3] == 5.0);   // base[3] = 0 - 5 * 0.5
  gm_run(r, "G1 E7"); CHECK(gm_coord(r, "position")[3] == 1.0); CHECK(gm_coord(r, "gcode_position")[3] == 7.0);                                   // 7 * 0.5 + base
}
