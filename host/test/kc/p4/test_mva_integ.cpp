// SPDX-License-Identifier: GPL-3.0-only
// mva MA.13 (contract 4.10, 4.11, 4.17; F1 5.6, 8.2): ToolHead.set_position (K/toolhead.py:460-467) and the toolhead integration tests on MvRig with the
// real kinematics (mvk), motor_enable (mod) and set_digital (mcu): the m01 flush sequence against the X itersolve_generate_steps times of TAPE/m01, the
// lazy flush of kinematic moves, the out-of-range refusal and the order of the two checks of ToolHead.move (:476-479).
// Unit prefix p4mva_integ_.
#include "../kctest.h"
#include "mva_testenv.h"
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4mva_integ_m01_flush_generator_times) {   // the whole m01 sequence; the expected times are the X generate_steps arguments of TAPE/m01 (hex)
  MvRig r; auto& f = r.f; auto& th = r.th; f.identify(); f.connect();
  auto spy = mv_spy(*th); th->note_step_generation_scan_time(0.02); th->register_lookahead_callback([](double) {}); th->get_last_move_time(); th->set_position({0, 0, 0, 0}, {0, 1, 2}); th->move({50, 0, 0, 0}, 50.);
  th->get_last_move_time(); th->dwell(0.1); th->get_last_move_time(); th->dwell(0.1); th->dwell(0.5); th->wait_moves();   // the EOF tail without the messages: request_restart, motor_off, dwell(0.5), wait_moves (F1 5.6)
  const std::vector<double> want = {0x0.0p+0, 0x1.999999999999ap-5, 0x1.8000000000000p-1, 0x1.4000000000000p+0, 0x1.4444444444444p+0, 0x1.5dddddddddddep+0, 0x1.7777777777778p+0, 0x1.f777777777778p+0};
  KC_CHECK_EQ(spy->size(), want.size()); for (size_t i = 0; i < want.size() && i < spy->size(); i++) KC_CHECK_BITS_EQ((*spy)[i], want[i]); CHECK(std::fabs(th->print_time() - 1.986667) < 1e-6); }
KC_TEST(p4mva_integ_set_position_flushes_and_reports) {   // :460-467: the event row, the homed axes of the kinematics, the 12-key status
  MvRig r; auto& f = r.f; auto& th = r.th; f.identify(); f.connect();
  const size_t n0 = f.rows().size(); th->set_position({1, 2, 3, 4}, {0, 1, 2}); CHECK((th->get_commanded_pos() == std::vector<double>{1, 2, 3, 4})); KC_CHECK_EQ(std::string(mv_evs(f, n0).back()), std::string("send_event|toolhead:set_position|"));
  StatusVal st = th->get_status(0.0); KC_CHECK_EQ(st.entries().size(), (size_t)12); KC_CHECK_EQ(st.find("homed_axes")->as_str(), std::string("xyz")); }
KC_TEST(p4mva_integ_lazy_flush_of_kinematic_moves) {   // three collinear 1 mm moves at 1 mm/s through ToolHead::move: the third add flushes the first (MA.8's hand derivation); main state; two stay queued
  MvRig r; auto& f = r.f; auto& th = r.th; f.identify(); f.connect();
  th->set_position({0, 0, 0, 0}, {0, 1, 2}); th->move({1, 0, 0, 0}, 1.); th->move({2, 0, 0, 0}, 1.); th->move({3, 0, 0, 0}, 1.); KC_CHECK_EQ(th->special_queuing_state(), std::string()); CHECK(!th->lookahead().empty()); CHECK(th->lookahead().get_last() != nullptr); }
KC_TEST(p4mva_integ_out_of_range_changes_nothing) {   // m20 (F2 1): "Move out of range: 500.000 0.000 0.000 [0.000]"; commanded position and queue unchanged
  MvRig r; auto& f = r.f; auto& th = r.th; f.identify(); f.connect();
  th->set_position({0, 0, 0, 0}, {0, 1, 2}); KC_CHECK_EQ(mv_what_of([&] { th->move({500, 0, 0, 0}, 50.); }), std::string("Move out of range: 500.000 0.000 0.000 [0.000]")); CHECK((th->get_commanded_pos() == std::vector<double>{0, 0, 0, 0})); CHECK(th->lookahead().empty()); }
KC_TEST(p4mva_integ_kinematic_check_runs_before_extruder_check) {   // :476-479: a move that both checks would refuse reports the kinematics' error, and the extruder is never asked
  MvRig r; auto& f = r.f; auto& th = r.th; auto& ex = r.ex; f.identify(); f.connect();
  ex.throw_text = "extruder error"; th->set_position({0, 0, 0, 0}, {0, 1, 2}); KC_CHECK_EQ(mv_what_of([&] { th->move({500, 0, 0, 5}, 50.); }), std::string("Move out of range: 500.000 0.000 0.000 [5.000]")); KC_CHECK_EQ(ex.check_calls, 0); }
KC_TEST(p4mva_integ_nan_position_error_prints_nan) {   // cartesian.py:101-115 through ToolHead.move: a NaN axis compares false, the other axis raises, and the text prints every NaN as 'nan' (never '-nan')
  MvRig r; auto& f = r.f; auto& th = r.th; f.identify(); f.connect();
  const double neg_nan = std::copysign(std::numeric_limits<double>::quiet_NaN(), -1.0);
  KC_CHECK_EQ(mv_what_of([&] { th->move({neg_nan, 5, 0, 0}, 50.); }), std::string("Must home axis first: nan 5.000 0.000 [0.000]"));
  th->set_position({0, 0, 0, 0}, {0, 1, 2}); KC_CHECK_EQ(mv_what_of([&] { th->move({neg_nan, 500, 0, neg_nan}, 50.); }), std::string("Move out of range: nan 500.000 0.000 [nan]"));
  CHECK((th->get_commanded_pos() == std::vector<double>{0, 0, 0, 0})); CHECK(th->lookahead().empty()); }
