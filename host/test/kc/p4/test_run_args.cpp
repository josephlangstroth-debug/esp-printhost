// SPDX-License-Identifier: GPL-3.0-only
// The two getters of gcode_args.h (contract 4.7, F2 0.9) on commands parsed as the dispatcher parses them: get_float_opt (gcmd.get_float(name, None, ...))
// and get_float_int_minval (an int minval prints as an int). The texts are the library's except the int bound.
#include "../kctest.h"
#include "run_testenv.h"
#include <ph/kc/gcode_args.h>
#include <string>

namespace {
using namespace ph::kc;
}  // namespace

KC_TEST(p4run_args_float_opt_absent_is_nullopt) { auto g = ru_cmd("G92 X1.5"); CHECK(!get_float_opt(g, "Y").has_value()); KC_CHECK_BITS_EQ(*get_float_opt(g, "X"), 1.5); }
KC_TEST(p4run_args_float_opt_library_texts) {   // F1 4.2 (probe s3f1g); the texts are the library's
  auto g = ru_cmd("G92 X1.2.3"); KC_CHECK_EQ(ru_what_of([&] { get_float_opt(g, "X"); }), std::string("Error on 'G92 X1.2.3': unable to parse 1.2.3"));
  auto p = ru_cmd("G4 P-1"); KC_CHECK_EQ(ru_what_of([&] { get_float_opt(p, "P", 0.0); }), std::string("Error on 'G4 P-1': P must have minimum of 0.0")); }
KC_TEST(p4run_args_float_int_minval_prints_int) {   // F2 0.9; K/gcode.py:67-69, K/extras/firmware_retraction.py:38, 42
  auto g = ru_cmd("SET_RETRACTION RETRACT_SPEED=0"); KC_CHECK_EQ(ru_what_of([&] { get_float_int_minval(g, "RETRACT_SPEED", 35.0, 1); }), std::string("Error on 'SET_RETRACTION RETRACT_SPEED=0': RETRACT_SPEED must have minimum of 1"));
  auto ok = ru_cmd("SET_RETRACTION RETRACT_SPEED=1"); KC_CHECK_BITS_EQ(get_float_int_minval(ok, "RETRACT_SPEED", 35.0, 1), 1.0); }
KC_TEST(p4run_args_float_int_minval_default_and_parse) {
  auto g = ru_cmd("SET_RETRACTION RETRACT_LENGTH=2"); KC_CHECK_BITS_EQ(get_float_int_minval(g, "RETRACT_SPEED", 0.5, 1), 0.5);   // absent: the default, unchecked
  auto b = ru_cmd("SET_RETRACTION RETRACT_SPEED=abc"); KC_CHECK_EQ(ru_what_of([&] { get_float_int_minval(b, "RETRACT_SPEED", 35.0, 1); }), std::string("Error on 'SET_RETRACTION RETRACT_SPEED=abc': unable to parse abc")); }
