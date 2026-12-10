// SPDX-License-Identifier: GPL-3.0-only
// gcm GM.5 (K/extras/gcode_move.py:163-176): G92 and M114. Unit prefixes p4gcm_g92_ and p4gcm_m114_.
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
