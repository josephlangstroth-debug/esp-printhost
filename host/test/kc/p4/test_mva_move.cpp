// SPDX-License-Identifier: GPL-3.0-only
// mva MA.6, MA.7 (contract 4.4 D9, 4.17): Move (K/toolhead.py:15-111): the constructor with its extrude-only branch, limit_speed, limit_next_junction_speed,
// the move_error text, MoveDelete (the release of a queued move: delete), calc_junction and set_junction. The fixture kMvCfg has max_velocity 200, max_accel
// 3000, minimum_cruise_ratio 0.5 and square_corner_velocity 5, so max_accel_to_decel is 1500. Unit prefix p4mva_mv_.
#include "../kctest.h"
#include "mva_testenv.h"
#include <cmath>
#include <limits>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4mva_mv_ctor_m01_50mm) {   // F1 5.2 worked check; the move of m01 (TAPE/m01 row 113): 50 mm at F3000 = 50 mm/s
  MvFixture f(kMvCfg, true); auto th = f.th(); Move m(*th, {0, 0, 0, 0}, {50, 0, 0, 0}, 50.0);
  KC_CHECK_BITS_EQ(m.move_d, 50.0); CHECK(m.is_kinematic_move); CHECK((m.axes_r == std::vector<double>{1, 0, 0, 0})); KC_CHECK_BITS_EQ(m.max_cruise_v2, 2500.0); KC_CHECK_BITS_EQ(m.delta_v2, 300000.0);
  KC_CHECK_BITS_EQ(m.smooth_delta_v2, 150000.0); KC_CHECK_BITS_EQ(m.min_move_t, 1.0); KC_CHECK_BITS_EQ(m.next_junction_v2, 999999999.9); KC_CHECK_BITS_EQ(m.accel, 3000.0); KC_CHECK_BITS_EQ(m.junction_deviation, th->junction_deviation()); KC_CHECK_BITS_EQ(m.max_start_v2, 0.0);
  Move c(*th, {0, 0, 0, 0}, {3, 4, 12, 0}, 500.0); KC_CHECK_BITS_EQ(c.move_d, 13.0); KC_CHECK_BITS_EQ(c.velocity, 200.0); }   // sqrt(sum(d*d)); velocity = min(speed, max_velocity)
KC_TEST(p4mva_mv_ctor_extrude_only_and_zero) {   // :27-37: move_d < 1e-9: end_pos keeps the start xyz, axes_d xyz zeroed, move_d = |dE|, accel 99999999.9, velocity = speed (no max_velocity cap), not kinematic
  MvFixture f(kMvCfg, true); auto th = f.th(); Move e(*th, {1, 2, 3, 4}, {1, 2, 3, 9}, 400.0);
  CHECK(!e.is_kinematic_move); KC_CHECK_BITS_EQ(e.move_d, 5.0); CHECK((e.end_pos == std::vector<double>{1, 2, 3, 9})); CHECK((e.axes_d == std::vector<double>{0, 0, 0, 5})); CHECK((e.axes_r == std::vector<double>{0, 0, 0, 1}));
  KC_CHECK_BITS_EQ(e.accel, 99999999.9); KC_CHECK_BITS_EQ(e.velocity, 400.0); KC_CHECK_BITS_EQ(e.max_cruise_v2, 160000.0); KC_CHECK_BITS_EQ(e.min_move_t, 5.0 / 400.0); KC_CHECK_BITS_EQ(e.delta_v2, 2.0 * 5.0 * 99999999.9); KC_CHECK_BITS_EQ(e.smooth_delta_v2, 2.0 * 5.0 * 1500.0);
  Move r(*th, {1, 2, 3, 4}, {1, 2, 3, 1.5}, 40.0); KC_CHECK_BITS_EQ(r.move_d, 2.5); KC_CHECK_BITS_EQ(r.axes_r[3], -1.0);
  Move z(*th, {1, 2, 3, 4}, {1, 2, 3, 4}, 40.0); KC_CHECK_BITS_EQ(z.move_d, 0.0); CHECK((z.axes_r == std::vector<double>{0, 0, 0, 0})); }   // inv_move_d = 0. when move_d is 0: no division
KC_TEST(p4mva_mv_limit_speed) {   // :51-60
  MvFixture f(kMvCfg, true); auto th = f.th(); Move m(*th, {0, 0, 0, 0}, {50, 0, 0, 0}, 50.0); m.limit_speed(30., 1000.);
  KC_CHECK_BITS_EQ(m.max_cruise_v2, 900.0); KC_CHECK_BITS_EQ(m.min_move_t, 50.0 / 30.0); KC_CHECK_BITS_EQ(m.accel, 1000.0); KC_CHECK_BITS_EQ(m.delta_v2, 2.0 * 50.0 * 1000.0); KC_CHECK_BITS_EQ(m.smooth_delta_v2, 100000.0);
  m.limit_speed(100., 5000.); KC_CHECK_BITS_EQ(m.max_cruise_v2, 900.0); KC_CHECK_BITS_EQ(m.accel, 1000.0);   // a faster limit changes nothing
  m.limit_next_junction_speed(10.); KC_CHECK_BITS_EQ(m.next_junction_v2, 100.0); }
KC_TEST(p4mva_mv_move_error_text) {   // :61-64 '%s: %.3f %.3f %.3f [%.3f]' of end_pos; the texts of m20 and m24 (F2 1: "Move out of range: 500.000 0.000 0.000 [0.000]")
  MvFixture f(kMvCfg, true); auto th = f.th(); Move m(*th, {0, 0, 0, 0}, {10, -20.25, 30.123456, 40}, 100.0);
  KC_CHECK_EQ(std::string(m.move_error().what()), std::string("Move out of range: 10.000 -20.250 30.123 [40.000]")); KC_CHECK_EQ(std::string(m.move_error("Must home axis first").what()), std::string("Must home axis first: 10.000 -20.250 30.123 [40.000]"));
  Move big(*th, {0, 0, 0, 0}, {1e9, 1e9, 1e9, 1e9}, 100.0); KC_CHECK_EQ(std::string(big.move_error().what()), std::string("Move out of range: 1000000000.000 1000000000.000 1000000000.000 [1000000000.000]")); }   // 80 characters: Python's text has no length limit, so no fixed buffer may cut it
KC_TEST(p4mva_mv_move_error_nan_prints_nan) {   // :61-64: Python's '%.3f' prints 'nan' for every NaN, glibc's prints a sign-bit NaN as '-nan' ('G1 X-nan' keeps py_float's sign); end_pos keeps its bits
  const double neg_nan = std::copysign(std::numeric_limits<double>::quiet_NaN(), -1.0); CHECK(std::isnan(neg_nan) && std::signbit(neg_nan));
  MvFixture f(kMvCfg, true); auto th = f.th(); Move m(*th, {0, 0, 0, 0}, {neg_nan, 5, std::numeric_limits<double>::quiet_NaN(), neg_nan}, 100.0);
  KC_CHECK_EQ(std::string(m.move_error().what()), std::string("Move out of range: nan 5.000 nan [nan]")); KC_CHECK_EQ(std::string(m.move_error("Must home axis first").what()), std::string("Must home axis first: nan 5.000 nan [nan]"));
  CHECK(std::signbit(m.end_pos[0]) && std::signbit(m.end_pos[3])); }
KC_TEST(p4mva_mv_release_deletes_without_error) {   // plan 2's MoveDelete threw NotPortedError("Move.release", 3)
  MvFixture f(kMvCfg, true); auto th = f.th(); KC_CHECK_EQ(mv_what_of([&] { auto p = mv_move(*th, {0, 0, 0, 0}, {1, 0, 0, 0}, 1.0); }), std::string()); }
// MA.7: calc_junction (:65-96) and set_junction (:97-111) on MvRig, whose MvExtruder answers calc_junction with move.max_cruise_v2 unless calc_value is set
KC_TEST(p4mva_mv_set_junction_m01_values) {   // the trapq_append row of m01, TAPE/m01 row 113: accel_t, cruise_t, decel_t, start_v, cruise_v, accel
  MvRig r; auto& th = r.th; Move m(*th, {0, 0, 0, 0}, {50, 0, 0, 0}, 50.0); m.set_junction(0., 2500., 0.);
  KC_CHECK_BITS_EQ(m.accel_t, 0x1.1111111111111p-6); KC_CHECK_BITS_EQ(m.cruise_t, 0x1.f777777777778p-1); KC_CHECK_BITS_EQ(m.decel_t, 0x1.1111111111111p-6); KC_CHECK_BITS_EQ(m.start_v, 0.0); KC_CHECK_BITS_EQ(m.cruise_v, 0x1.9000000000000p+5); KC_CHECK_BITS_EQ(m.end_v, 0.0); KC_CHECK_BITS_EQ(m.accel, 0x1.7700000000000p+11); }
KC_TEST(p4mva_mv_set_junction_full_speed_ends) {   // start = cruise = end: no accel or decel distance
  MvRig r; auto& th = r.th; Move m(*th, {0, 0, 0, 0}, {50, 0, 0, 0}, 50.0); m.set_junction(2500., 2500., 2500.); KC_CHECK_BITS_EQ(m.accel_t, 0.0); KC_CHECK_BITS_EQ(m.decel_t, 0.0); KC_CHECK_BITS_EQ(m.cruise_t, 1.0); KC_CHECK_BITS_EQ(m.start_v, 50.0); KC_CHECK_BITS_EQ(m.end_v, 50.0); }
KC_TEST(p4mva_mv_calc_junction_collinear) {   // cos = -1: cos_theta_d2 is 0, the corner formulas are skipped; max_start_v2 = min(2500, 2500, 2500, 999999999.9, 0 + 300000); max_smoothed_v2 = min(2500, 0 + 150000)
  MvRig r; auto& th = r.th; Move a(*th, {0, 0, 0, 0}, {50, 0, 0, 0}, 50.0), b(*th, {50, 0, 0, 0}, {100, 0, 0, 0}, 50.0); b.calc_junction(a); KC_CHECK_BITS_EQ(b.max_start_v2, 2500.0); KC_CHECK_BITS_EQ(b.max_smoothed_v2, 2500.0); KC_CHECK_BITS_EQ(a.max_start_v2, 0.0); }
KC_TEST(p4mva_mv_calc_junction_right_angle) {   // R_jd * junction_deviation * accel = scv^2 by construction of _calc_junction_deviation (:615-618): 25; the centripetal terms are 75000
  MvRig r; auto& th = r.th; Move a(*th, {0, 0, 0, 0}, {50, 0, 0, 0}, 50.0), b(*th, {50, 0, 0, 0}, {50, 50, 0, 0}, 50.0); b.calc_junction(a); CHECK(std::fabs(b.max_start_v2 - 25.0) < 1e-9); }
KC_TEST(p4mva_mv_calc_junction_reversal) {   // reversal: cos = +1, sin_theta_d2 = 0, R_jd = 0: every corner term is 0, max_start_v2 = 0 exactly
  MvRig r; auto& th = r.th; Move a(*th, {0, 0, 0, 0}, {50, 0, 0, 0}, 50.0), rv(*th, {50, 0, 0, 0}, {0, 0, 0, 0}, 50.0); rv.calc_junction(a); KC_CHECK_BITS_EQ(rv.max_start_v2, 0.0); }
KC_TEST(p4mva_mv_calc_junction_extruder_limit_and_non_kinematic) {   // the extruder's limit joins the min; a move that is not kinematic returns at once (:66-67)
  MvRig r; auto& th = r.th; auto& ex = r.ex;
  Move a(*th, {0, 0, 0, 0}, {50, 0, 0, 0}, 50.0); ex.calc_value = 100.0; Move b(*th, {50, 0, 0, 0}, {100, 0, 0, 0}, 50.0); b.calc_junction(a); KC_CHECK_BITS_EQ(b.max_start_v2, 100.0);
  Move e(*th, {50, 0, 0, 0}, {50, 0, 0, 5}, 50.0); e.calc_junction(a); KC_CHECK_BITS_EQ(e.max_start_v2, 0.0); KC_CHECK_BITS_EQ(e.max_smoothed_v2, 0.0); }
