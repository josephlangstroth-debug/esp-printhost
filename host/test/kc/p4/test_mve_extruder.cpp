// SPDX-License-Identifier: GPL-3.0-only
// mve ME.4 (contract 6.2 row m23, 10.2 and Changes 36; itersolve.c:146-212, kin_extruder.c:100-107): the zero guard of the first extruder flush. The first flush of
// m23 holds an extrude-only move with no SET_KINEMATIC_POSITION before it, so the extruder's last_flush_time is 0 when the move is generated and the pressure-advance
// walk of pa_range_integrate steps back past the trapq head sentinel; plan 1's kTrapqPad puts zeros there. The test drives that call sequence on the facade Trapq
// without a Move, asserts the preconditions of the walk and the zeroed pad, then checks that the generated steps are finite and end at the commanded 5 mm.
// ME.7 (K/kinematics/extruder.py:204-230): PrinterExtruder.check_move on real Moves (the minimum-temp error, the extrude-only limits and the two
// extrusion errors of m26), and the construction's ZeroDivisionError of :150 when filament_area underflows to 0.0 (final review residual). ME.8 (:231-235, 287-303): PrinterExtruder.calc_junction and the four overrides of DummyExtruder.
// ME.9 (:236-250): PrinterExtruder.move queues the trapq_append of TAPE/m05 row 115 and TAPE/m04 row 114 on the extruder trapq.
#include "../kctest.h"
#include "mve_testenv.h"
#include "../../../src/kc/motion/extruder_impl.h"
#include "../../../src/kc/motion/move.h"
#include <ph/kc/chelper.h>
#include <ph/kc/pynum.h>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <string>
#include <vector>

extern "C" {
#include "list.h"
#include "trapq.h"
#include "itersolve.h"
}

using namespace ph::kc;

namespace {

// the zeroed bytes in front of every facade Trapq (chelper.cpp kTrapqPad: sizeof(struct move) rounded up to 16)
constexpr size_t kMeTrapqPad = (sizeof(::move) + 15) & ~static_cast<size_t>(15);

// the struct move that holds the list node n (list_entry of list.h)
::move* me_move_of(::list_node* n) { return reinterpret_cast<::move*>(reinterpret_cast<char*>(n) - offsetof(::move, node)); }

// the what() of what ex.check_move(m) throws, "" when none
std::string me_chk(PrinterExtruder& ex, Move& m) { return me_what_of([&] { ex.check_move(m); }); }

// finalize every move of tq into history, then the pieces extract_old returns for [0, 10] (trapq.c:231-256: the window covers every piece)
std::vector<chelper::PullMove> me_pulls(chelper::Trapq& tq) {
    tq.finalize_moves(10.0, 0.0);
    chelper::PullMove p[8];
    const int n = tq.extract_old(p, 8, 0.0, 10.0);
    return std::vector<chelper::PullMove>(p, p + (n > 0 ? n : 0));
}

}  // namespace

KC_TEST(p4mve_extruder_zero_guard_first_flush) {   // m23; itersolve.c:146-176: the null move [0, 0.27] is generated up to force_steps_time = 0 + post_active, so move_time < hst and pa_range_integrate walks back past the head sentinel
  MeFixture f(kMeBody + kMeExt, true); f.identify(); f.connect(); auto ex = f.ex(); CHECK(ex && ex->extruder_stepper()); if (!ex || !ex->extruder_stepper()) return;
  chelper::StepperKinematics* sk = ex->extruder_stepper()->stepper().get_stepper_kinematics(); const double hst = 0.02 * .5;   // kMeExt: smooth time 0.02
  CHECK(sk->raw()->last_flush_time < hst); CHECK(sk->raw()->gen_steps_post_active > 0.);   // the connect-time call was itersolve_generate_steps(sk, 0.0) (TAPE/m05 row 83)
  ex->get_trapq()->append(0x1.147ae147ae148p-2, 0x1.9a805e60598b0p-8, 0x1.fccaff433f4d0p-1, 0x1.9a805e60598b0p-8, 0., 0., 0., 1., 0., 0., 0., 0x1.4p+2, 0x1.8f1f22864cbbdp+9);   // TAPE/m04 row 114: G1 E5 F300
  ::trapq* tq = ex->get_trapq()->raw(); ::move* head = me_move_of(tq->moves.root.next); ::move* nul = me_move_of(head->node.next);
  KC_CHECK_BITS_EQ(head->move_t, 0.0); KC_CHECK_BITS_EQ(nul->print_time, 0.0); KC_CHECK_BITS_EQ(nul->move_t, 0x1.147ae147ae148p-2); KC_CHECK_BITS_EQ(nul->axes_r.y, 0.0);   // the null move that the walk starts from
  const unsigned char* pad = reinterpret_cast<const unsigned char*>(tq) - kMeTrapqPad; for (size_t i = 0; i < kMeTrapqPad; i++) CHECK(pad[i] == 0);   // kin_extruder.c is built without ASan (p1.cmake:33-41): this read is where a missing pad fails the sanitizer run
  KC_CHECK_EQ(sk->generate_steps(1.3), 0); CHECK(std::fabs(sk->commanded_pos() - 5.0) < 0.001); }   // finite steps ending at 5 mm (a NaN half_accel gave garbage on the ESP heap)

KC_TEST(p4mve_extruder_check_move_e_only_m04_limits) {   // G1 E5 F300: TAPE/m04 row 114 has accel 0x1.8f1f22864cbbdp+9 and cruise_v 5 for this move
  MeFixture f(kMeBody + kMeExtDefaults, true); auto ex = f.ex(); CHECK(ex != nullptr); if (!ex) return;
  Move m(*f.th(), {0, 0, 0, 0}, {0, 0, 0, 5}, 5.0); KC_CHECK_EQ(me_chk(*ex, m), std::string()); KC_CHECK_BITS_EQ(m.accel, 0x1.8f1f22864cbbdp+9); KC_CHECK_BITS_EQ(m.max_cruise_v2, 25.0);
  Move r(*f.th(), {0, 0, 0, 5}, {0, 0, 0, 3}, 5.0); KC_CHECK_EQ(me_chk(*ex, r), std::string()); KC_CHECK_BITS_EQ(r.accel, 0x1.8f1f22864cbbdp+9); }   // a retraction takes the same branch (axis_r -1)

KC_TEST(p4mve_extruder_check_move_unlimited_and_tiny) {   // :219-223: m05's XY+E move is not limited; m26's tiny extrusion returns before the error
  MeFixture f(kMeBody + kMeExtDefaults, true); auto ex = f.ex(); CHECK(ex != nullptr); if (!ex) return;
  Move a(*f.th(), {0, 0, 0, 0}, {20, 10, 0, 1}, 50.0); KC_CHECK_EQ(me_chk(*ex, a), std::string()); KC_CHECK_BITS_EQ(a.accel, 3000.0); KC_CHECK_BITS_EQ(a.max_cruise_v2, 2500.0);
  Move t(*f.th(), {0, 0, 0, 0}, {0.2, 0, 0, 0.1}, 50.0); KC_CHECK_EQ(me_chk(*ex, t), std::string()); KC_CHECK_BITS_EQ(t.accel, 3000.0); }   // axis_r 0.5 > 0.2661 and E 0.1 <= 0.4 * 0.2661

KC_TEST(p4mve_extruder_check_move_error_texts_m26) {   // F2 5.1: the two-line texts of m26 (K/gcode.py:244-249 splits them into two rows)
  MeFixture f(kMeBody + kMeExtDefaults, true); auto ex = f.ex(); CHECK(ex != nullptr); if (!ex) return;
  Move l(*f.th(), {0, 0, 0, 0}, {0, 0, 0, 100}, 5.0); KC_CHECK_EQ(me_chk(*ex, l), std::string("Extrude only move too long (100.000mm vs 50.000mm)\nSee the 'max_extrude_only_distance' config option for details"));
  Move c(*f.th(), {0, 0, 0, 0}, {100, 0, 0, 30}, 50.0); KC_CHECK_EQ(me_chk(*ex, c), std::string("Move exceeds maximum extrusion (0.722mm^2 vs 0.640mm^2)\nSee the 'max_extrude_cross_section' config option for details")); }

KC_TEST(p4mve_extruder_check_move_nan_prints_unsigned) {   // :219-230: filament_diameter inf passes minval and makes filament_area inf (math.pi * inf ** 2) and max_extrude_ratio 0.0, so the
  // text's max_extrude_ratio * filament_area is 0.0 * inf, a NaN (x86's default NaN has its sign bit set); Python's "%.3f" prints every NaN as 'nan'
  const std::string ext = "[extruder]\nsensor_type: EPCOS 100K B57560G104F\nstep_pin: PD7\ndir_pin: !PD8\nenable_pin: !PD9\nrotation_distance: 5.57\nmicrosteps: 64\nnozzle_diameter: 0.4\n"
                          "filament_diameter: inf\nmax_extrude_only_velocity: 120\nmax_extrude_only_accel: 800\n";
  MeFixture f(kMeBody + ext, true); auto ex = f.ex(); CHECK(ex != nullptr); if (!ex) return;
  Move c(*f.th(), {0, 0, 0, 0}, {100, 0, 0, 30}, 50.0); KC_CHECK_EQ(me_chk(*ex, c), std::string("Move exceeds maximum extrusion (infmm^2 vs nanmm^2)\nSee the 'max_extrude_cross_section' config option for details")); }

KC_TEST(p4mve_extruder_filament_area_underflow_zero_division) {   // :145-150: nozzle_diameter and filament_diameter 1e-163 pass above=0. and minval, but (1e-163 * .5)**2 and 1e-163**2 underflow
  // to 0.0, so def_max_cross_section / filament_area is 0.0 / 0.0: Python's ZeroDivisionError at the extruder's construction (before max_extrude_cross_section is read), never a NaN ratio.
  // max_extrude_cross_section 0 fails above=0. at :151-152 if :150 did not raise first, so the text pins the quotient of :150 (calc.cpp), not the one of :153 (extruder.cpp), which cannot be reached
  const std::string ext = "[extruder]\nsensor_type: EPCOS 100K B57560G104F\nstep_pin: PD7\ndir_pin: !PD8\nenable_pin: !PD9\nrotation_distance: 5.57\nmicrosteps: 64\n"
                          "nozzle_diameter: 1e-163\nfilament_diameter: 1e-163\nmax_extrude_cross_section: 0\n";
  KC_CHECK_EQ(me_what_of([&] { MeFixture z(kMeBody + ext, true); }), std::string("float division by zero"));
  MeFixture f(kMeBody + kMeExtDefaults, true); auto ex = f.ex(); CHECK(ex != nullptr); if (!ex) return;   // a normal config is unchanged: the recorded values of F2a 4.10
  KC_CHECK_BITS_EQ(ex->filament_area(), 2.405281875404685); KC_CHECK_BITS_EQ(ex->max_extrude_ratio(), 0.2660810803691443); KC_CHECK_BITS_EQ(ex->max_e_velocity(), 53.21621607382886);
  KC_CHECK_BITS_EQ(ex->max_e_accel(), 798.2432411074329); }

KC_TEST(p4mve_extruder_check_move_below_min_temp) {   // :206-209: tested before any geometry
  MeFixture f(kMeBody + kMeExtDefaults, true); auto ex = f.ex(); CHECK(ex != nullptr); if (!ex) return;
  me_heater(*ex).can_extrude_v = false; Move m(*f.th(), {0, 0, 0, 0}, {10, 0, 0, 1}, 50.0);
  KC_CHECK_EQ(me_chk(*ex, m), std::string("Extrude below minimum temp\nSee the 'min_extrude_temp' config option for details")); }

KC_TEST(p4mve_extruder_calc_junction_equal_ratio) {   // :232-235: diff_r 0 returns move.max_cruise_v2
  MeFixture f(kMeBody + kMeExtDefaults, true); auto ex = f.ex(); CHECK(ex != nullptr); if (!ex) return;
  Move a(*f.th(), {0, 0, 0, 0}, {20, 10, 0, 1}, 50.0), b(*f.th(), {20, 10, 0, 1}, {40, 20, 0, 2}, 50.0); KC_CHECK_BITS_EQ(ex->calc_junction(a, b), b.max_cruise_v2); }

KC_TEST(p4mve_extruder_calc_junction_ratio_change) {   // axis_r 1.0 then 0.1: diff_r = 0.1 - 1.0 = -0.9; (instant_corner_v 1.0 / 0.9) ** 2 through py_pow2
  MeFixture f(kMeBody + kMeExtDefaults, true); auto ex = f.ex(); CHECK(ex != nullptr); if (!ex) return;
  Move a(*f.th(), {0, 0, 0, 0}, {0, 0, 0, 5}, 5.0), b(*f.th(), {0, 0, 0, 5}, {10, 0, 0, 6}, 50.0); KC_CHECK_BITS_EQ(ex->calc_junction(a, b), pynum::py_pow2(1.0 / 0.9));
  KC_CHECK_BITS_EQ(ex->calc_junction(b, a), pynum::py_pow2(1.0 / 0.9)); }   // abs(diff_r): the sign does not matter

KC_TEST(p4mve_extruder_dummy_check_move_text) {   // :292-293 with toolhead.py:61-64
  MeFixture f(kMeBody, true); Move m(*f.th(), {0, 0, 0, 0}, {0, 0, 0, 5}, 5.0);
  KC_CHECK_EQ(me_what_of([&] { f.th()->get_extruder().check_move(m); }), std::string("Extrude when no extruder present: 0.000 0.000 0.000 [5.000]")); }

KC_TEST(p4mve_extruder_dummy_calc_junction_and_name) {   // :296-299
  MeFixture f(kMeBody, true); Move a(*f.th(), {0, 0, 0, 0}, {10, 0, 0, 0}, 50.0), b(*f.th(), {10, 0, 0, 0}, {20, 0, 0, 0}, 50.0);
  MotionExtruder& d = f.th()->get_extruder(); KC_CHECK_BITS_EQ(d.calc_junction(a, b), b.max_cruise_v2);
  KC_CHECK_EQ(d.get_name(), std::string("")); CHECK(&d.get_name() == &f.th()->get_extruder().get_name()); }

KC_TEST(p4mve_extruder_dummy_move_unreachable) {   // the dummy's check_move raises first, so toolhead.py:355-356 never calls move; a KcError, not a command error
  MeFixture f(kMeBody, true); Move m(*f.th(), {0, 0, 0, 0}, {0, 0, 0, 5}, 5.0);
  KC_CHECK_EQ(me_what_of([&] { f.th()->get_extruder().move(0.27, m); }), std::string("DummyExtruder.move: unreachable, check_move raises first")); }

KC_TEST(p4mve_extruder_move_xy_with_e_m05_row) {   // TAPE/m05 row 115: pressure advance flag 1.0 because XY moves
  MeFixture f(kMeBody + kMeExtDefaults, true); auto ex = f.ex(); CHECK(ex != nullptr); if (!ex) return;
  Move m(*f.th(), {0, 0, 0, 0}, {20, 10, 0, 1}, 50.0); m.accel_t = 0x1.1111111111111p-6; m.cruise_t = 0x1.b8e14b4aedcc8p-2; m.decel_t = 0x1.1111111111111p-6; m.start_v = 0.0; m.cruise_v = 0x1.9p+5; m.accel = 0x1.77p+11;   // row 114's XY values
  ex->move(0x1.147ae147ae148p-2, m); chelper::Trapq want; want.append(0x1.147ae147ae148p-2, 0x1.1111111111111p-6, 0x1.b8e14b4aedcc8p-2, 0x1.1111111111111p-6, 0., 0., 0., 1., 1., 0., 0., 0x1.1e3779b97f4a8p+1, 0x1.0c54021de755dp+7);
  const auto a = me_pulls(*ex->get_trapq()), b = me_pulls(want); CHECK(!a.empty()); KC_CHECK_EQ(a.size(), b.size()); CHECK(a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(chelper::PullMove)) == 0); KC_CHECK_BITS_EQ(ex->last_position(), 1.0); }

KC_TEST(p4mve_extruder_move_e_only_m04_row) {   // TAPE/m04 row 114: y_r 0.0 (no XY), accel from check_move
  MeFixture f(kMeBody + kMeExtDefaults, true); auto ex = f.ex(); CHECK(ex != nullptr); if (!ex) return;
  Move m(*f.th(), {0, 0, 0, 0}, {0, 0, 0, 5}, 5.0); ex->check_move(m); m.accel_t = 0x1.9a805e60598b0p-8; m.cruise_t = 0x1.fccaff433f4d0p-1; m.decel_t = 0x1.9a805e60598b0p-8; m.start_v = 0.0; m.cruise_v = 0x1.4p+2;
  ex->move(0x1.147ae147ae148p-2, m); chelper::Trapq want; want.append(0x1.147ae147ae148p-2, 0x1.9a805e60598b0p-8, 0x1.fccaff433f4d0p-1, 0x1.9a805e60598b0p-8, 0., 0., 0., 1., 0., 0., 0., 0x1.4p+2, 0x1.8f1f22864cbbdp+9);
  const auto a = me_pulls(*ex->get_trapq()), b = me_pulls(want); CHECK(!a.empty() && a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(chelper::PullMove)) == 0); KC_CHECK_BITS_EQ(ex->last_position(), 5.0); }

KC_TEST(p4mve_extruder_move_retraction_has_no_pressure_advance) {   // :244-246: axis_r < 0 is never a pressure-advance move even with XY
  MeFixture f(kMeBody + kMeExtDefaults, true); auto ex = f.ex(); CHECK(ex != nullptr); if (!ex) return;
  Move m(*f.th(), {0, 0, 0, 5}, {10, 0, 0, 3}, 50.0); m.accel_t = 0.01; m.cruise_t = 0.1; m.decel_t = 0.01; m.start_v = 0.0; m.cruise_v = 20.0; m.accel = 2000.0; ex->move(0.27, m);
  const auto p = me_pulls(*ex->get_trapq()); CHECK(!p.empty()); for (const auto& pm : p) { KC_CHECK_BITS_EQ(pm.y_r, 0.0); KC_CHECK_BITS_EQ(pm.x_r, 1.0); CHECK(pm.start_x <= 5.0 && pm.start_x >= 3.0); } KC_CHECK_BITS_EQ(ex->last_position(), 3.0); }   // every piece lies between E 5 and E 3 (the order of extract_old is not asserted)
