// SPDX-License-Identifier: GPL-3.0-only
// mva MA.12 (contract 4.4, 4.7, 7.1; F1 5.8, F2 18): the four ToolHead commands G4, M400, SET_VELOCITY_LIMIT and M204 (K/toolhead.py:619-675) on MvRig,
// each line run through its registered handler by mv_cmd (scenarios m13, m14, m27, m39 exercise them end to end). Unit prefix p4mva_cmd_.
#include "../kctest.h"
#include "mva_testenv.h"
#include <cmath>
#include <string>

using namespace ph::kc;

KC_TEST(p4mva_cmd_g4_dwells_in_seconds) {   // :619-622: P in milliseconds; F2 18 (m13)
  MvRig r; auto& f = r.f; auto& th = r.th;
  std::string out; mv_cmd(f, "G4 P500", out); CHECK(std::fabs(th->print_time() - 0.75) < 1e-9); mv_cmd(f, "G4", out); CHECK(std::fabs(th->print_time() - 0.75) < 1e-9); }
KC_TEST(p4mva_cmd_g4_negative_p_error) {   // m27
  MvRig r; auto& f = r.f;
  std::string out; KC_CHECK_EQ(mv_cmd(f, "G4 P-1", out), std::string("Error on 'G4 P-1': P must have minimum of 0.0")); }
KC_TEST(p4mva_cmd_m400_flushes_to_need_prime) {
  MvRig r; auto& f = r.f; auto& th = r.th;
  std::string out; th->dwell(0.); mv_cmd(f, "M400", out); KC_CHECK_EQ(th->special_queuing_state(), std::string("NeedPrime")); }
KC_TEST(p4mva_cmd_set_velocity_limit_report) {   // :657-660: no argument given: respond_info of the four lines
  MvRig r; auto& f = r.f;
  std::string out; mv_cmd(f, "SET_VELOCITY_LIMIT", out); for (const char* l : {"// max_velocity: 200.000000", "// max_accel: 3000.000000", "// minimum_cruise_ratio: 0.500000", "// square_corner_velocity: 5.000000"}) CHECK(out.find(l) != std::string::npos); }
KC_TEST(p4mva_cmd_set_velocity_limit_applies_and_recomputes) {   // :627-656
  MvRig r; auto& f = r.f; auto& th = r.th;
  std::string out; mv_cmd(f, "SET_VELOCITY_LIMIT VELOCITY=120 ACCEL=1000 SQUARE_CORNER_VELOCITY=3", out); CHECK(out.empty()); KC_CHECK_BITS_EQ(th->max_velocity(), 120.0); KC_CHECK_BITS_EQ(th->max_accel(), 1000.0); KC_CHECK_BITS_EQ(th->square_corner_velocity(), 3.0);
  CHECK(std::fabs(th->junction_deviation() - 9.0 * (std::sqrt(2.) - 1.) / 1000.) < 1e-15); KC_CHECK_BITS_EQ(th->max_accel_to_decel(), 500.0);
  mv_cmd(f, "SET_VELOCITY_LIMIT MINIMUM_CRUISE_RATIO=0.25", out); KC_CHECK_BITS_EQ(th->max_accel_to_decel(), 750.0);
  mv_cmd(f, "SET_VELOCITY_LIMIT ACCEL_TO_DECEL=500", out); KC_CHECK_BITS_EQ(th->min_cruise_ratio(), 0.5);   // 1 - min(1, 500 / the current max_accel 1000)
  mv_cmd(f, "SET_VELOCITY_LIMIT ACCEL=2000 ACCEL_TO_DECEL=500", out); KC_CHECK_BITS_EQ(th->min_cruise_ratio(), 0.75); }   // 1 - 500 / the new ACCEL
KC_TEST(p4mva_cmd_set_velocity_limit_error_texts) {   // m27, m39
  MvRig r; auto& f = r.f;
  std::string out; KC_CHECK_EQ(mv_cmd(f, "SET_VELOCITY_LIMIT VELOCITY=0", out), std::string("Error on 'SET_VELOCITY_LIMIT VELOCITY=0': VELOCITY must be above 0.0")); KC_CHECK_EQ(mv_cmd(f, "SET_VELOCITY_LIMIT MINIMUM_CRUISE_RATIO=1", out), std::string("Error on 'SET_VELOCITY_LIMIT MINIMUM_CRUISE_RATIO=1': MINIMUM_CRUISE_RATIO must be below 1.0")); }
KC_TEST(p4mva_cmd_set_velocity_limit_nan_report_prints_nan) {   // :627-660: '-nan' passes every bound (each comparison is false); the report's '%.6f' prints 'nan' (fmt_6f), never glibc's '-nan'
  MvRig r; auto& f = r.f;
  std::string out; KC_CHECK_EQ(mv_cmd(f, "SET_VELOCITY_LIMIT VELOCITY=-nan ACCEL=-nan SQUARE_CORNER_VELOCITY=-nan MINIMUM_CRUISE_RATIO=-nan", out), std::string()); CHECK(out.empty());
  mv_cmd(f, "SET_VELOCITY_LIMIT", out); for (const char* l : {"// max_velocity: nan", "// max_accel: nan", "// minimum_cruise_ratio: nan", "// square_corner_velocity: nan"}) CHECK(out.find(l) != std::string::npos); CHECK(out.find("-nan") == std::string::npos); }
KC_TEST(p4mva_cmd_m204_forms) {   // :661-675; m14, m27
  MvRig r; auto& f = r.f; auto& th = r.th;
  std::string out; mv_cmd(f, "M204 S1500", out); KC_CHECK_BITS_EQ(th->max_accel(), 1500.0); mv_cmd(f, "M204 P2000 T1000", out); KC_CHECK_BITS_EQ(th->max_accel(), 1000.0);
  out.clear(); mv_cmd(f, "M204 P100", out); CHECK(out.find("// Invalid M204 command \"M204 P100\"") != std::string::npos); KC_CHECK_BITS_EQ(th->max_accel(), 1000.0); KC_CHECK_EQ(mv_cmd(f, "M204 S0", out), std::string("Error on 'M204 S0': S must be above 0.0")); }
