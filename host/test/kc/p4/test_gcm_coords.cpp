// SPDX-License-Identifier: GPL-3.0-only
// gcm GM.5, GM.6 (K/extras/gcode_move.py:163-188): G92, M114, M220 and M221. Unit prefixes p4gcm_g92_, p4gcm_m114_, p4gcm_m220_ and p4gcm_m221_.
#include "../kctest.h"
#include "gcm_testenv.h"
#include "../../../src/kc/motion/gcode_move_impl.h"
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <ph/kc/pynum.h>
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

// Plan 3 final review (gcm): a tiny positive S passes above=0. but S / 100 (M221) or S / 6000 (M220) rounds to 0.0, and the next division by the stored factor is
// Python's ZeroDivisionError (gcode_move.py:91, :94, :186), never a NaN or inf. A classic word splits at its E, so the denormal S is written out in decimal.
namespace {

// the what() of the pynum ZeroDivision error that f throws; "" when none, "kind <n>: <what>" for another PyError kind; any other exception propagates
std::string gm_zero_div_of(const std::function<void()>& f) {
  try { f(); } catch (const pynum::PyError& e) {
    if (e.kind() != pynum::PyError::Kind::ZeroDivision) return "kind " + std::to_string(static_cast<int>(e.kind())) + ": " + e.what();
    return e.what();
  }
  return std::string();
}

const std::string kGmS2em322 = "0." + std::string(321, '0') + "2";   // 2e-322 (a denormal): / 100 rounds to 0.0
const std::string kGmS1em320 = "0." + std::string(319, '0') + "1";   // 1e-320 (a denormal): / 6000 rounds to 0.0

}  // namespace

KC_TEST(p4gcm_m114_after_underflowed_extrude_factor_zero_division) {   // :184-188 stores 0.0, then :173-176 -> :89-92 divides E by it
  GmRig r; gm_run(r, "M221 S" + kGmS2em322); gm_run(r, "G1 E5"); KC_CHECK_BITS_EQ(r.gm->last_position()[3], 0.0);   // the factor is 0.0: E 5 * 0.0
  KC_CHECK_EQ(gm_zero_div_of([&] { gm_run(r, "M114"); }), std::string("float division by zero"));
  KC_CHECK_EQ(gm_zero_div_of([&] { r.gm->get_status(0.); }), std::string("float division by zero"));      // get_status calls _get_gcode_position first
}
KC_TEST(p4gcm_m221_after_underflowed_extrude_factor_zero_division) {   // :186 divides by the stored 0.0 before anything is assigned
  GmRig r(true, {0., 0., 0., 3.}); gm_run(r, "M221 S" + kGmS2em322);
  KC_CHECK_EQ(gm_zero_div_of([&] { gm_run(r, "M221 S100"); }), std::string("float division by zero"));
  gm_run(r, "G1 E5"); KC_CHECK_BITS_EQ(r.gm->last_position()[3], 3.0);                                     // the factor is still 0.0 (base E 3 - 0 * 0)
}
KC_TEST(p4gcm_m220_after_underflowed_speed_factor_zero_division) {   // :177-181 stores 0.0, then :94 divides the speed by it
  GmRig r; gm_run(r, "M220 S" + kGmS1em320);
  KC_CHECK_EQ(gm_zero_div_of([&] { r.gm->get_status(0.); }), std::string("float division by zero"));      // 'speed': _get_gcode_speed()
  KC_CHECK_EQ(gm_zero_div_of([&] { gm_run(r, "M220"); }), std::string("float division by zero"));          // the query form: S 100 by default
  gm_run(r, "G1 X1 F6000"); KC_CHECK_EQ(r.tr.moves.size(), (size_t)1); if (r.tr.moves.empty()) return; KC_CHECK_BITS_EQ(r.tr.moves[0].second, 0.0);   // F * 0.0: nothing was assigned
}
KC_TEST(p4gcm_m114_sign_bit_nan_prints_nan) {   // :176 "%.3f" % nan is 'nan' whatever the sign bit; C prints '-nan' for a sign-bit NaN
  GmRig r; gm_run(r, "SET_GCODE_OFFSET X=-nan");                                                           // gcode X = 0 - (0 + (-nan - 0))
  std::vector<std::string> out = gm_run(r, "M114"); KC_CHECK_EQ(out, (std::vector<std::string>{"X:nan Y:0.000 Z:0.000 E:0.000"}));
  GmRig r2(true, {0., 0., 0., std::copysign(std::numeric_limits<double>::quiet_NaN(), -1.0)});
  std::vector<std::string> out2 = gm_run(r2, "M114"); KC_CHECK_EQ(out2, (std::vector<std::string>{"X:0.000 Y:0.000 Z:0.000 E:nan"}));
}
