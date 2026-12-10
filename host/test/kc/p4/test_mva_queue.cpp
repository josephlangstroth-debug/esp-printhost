// SPDX-License-Identifier: GPL-3.0-only
// mva MA.8, MA.9 (contract 4.17, Changes 27): the look-ahead queue (K/toolhead.py:117-191): add_move (:183-191), reset (:122-124) and the planning pass plan(lazy)
// (:131-173, F1 5.3: the backward pass, the set_junction calls, the flush count). Every move is mv_add_x on MvRig (kMvCfg: max_accel 3000, max_accel_to_decel
// 1500; MvExtruder answers calc_junction with move.max_cruise_v2). Unit prefix p4mva_queue_ (MA.9: p4mva_proc_, noted below).
#include "../kctest.h"
#include "mva_testenv.h"
#include <cmath>
#include <cstddef>
#include <string>

using namespace ph::kc;

KC_TEST(p4mva_queue_add_move_counts_junction_flush) {   // :183-191; F1 5.3: the first move's min_move_t is not subtracted; the constructor set 2.0
  MvRig r; auto& th = r.th; auto& q = th->lookahead();
  Move* p1 = mv_add_x(*th, 0, 50, 50.); KC_CHECK_BITS_EQ(q.junction_flush(), 2.0); CHECK(q.get_last() == p1);
  Move* p2 = mv_add_x(*th, 50, 100, 50.); KC_CHECK_BITS_EQ(q.junction_flush(), 1.0); CHECK(q.get_last() == p2); CHECK(!q.empty()); KC_CHECK_BITS_EQ(p2->max_start_v2, 2500.0); }   // calc_junction ran on the second
KC_TEST(p4mva_queue_reset) {   // :122-124
  MvRig r; auto& th = r.th; auto& q = th->lookahead();
  mv_add_x(*th, 0, 50, 50.); mv_add_x(*th, 50, 100, 50.); q.reset(); CHECK(q.empty()); CHECK(q.get_last() == nullptr); KC_CHECK_BITS_EQ(q.junction_flush(), 0.25); }
KC_TEST(p4mva_queue_plan_single_move) {   // F1 5.3 worked check: start_v2 0, peak 2500, set_junction(0, 2500, 0); plan resets junction_flush first (:132)
  MvRig r; auto& th = r.th; auto& q = th->lookahead();
  Move* p1 = mv_add_x(*th, 0, 50, 50.); KC_CHECK_EQ(q.plan(false), (size_t)1); KC_CHECK_BITS_EQ(q.junction_flush(), 0.25); KC_CHECK_BITS_EQ(p1->start_v, 0.0); KC_CHECK_BITS_EQ(p1->cruise_v, 50.0); KC_CHECK_BITS_EQ(p1->end_v, 0.0); KC_CHECK_BITS_EQ(p1->accel_t, 0x1.1111111111111p-6); }
KC_TEST(p4mva_queue_plan_two_collinear_moves) {   // hand-derived from :131-182, every value exact: m1 0 -> 50 -> 50, m2 50 -> 50 -> 0
  MvRig r; auto& th = r.th; auto& q = th->lookahead();
  Move* p1 = mv_add_x(*th, 0, 50, 50.); Move* p2 = mv_add_x(*th, 50, 100, 50.); KC_CHECK_EQ(q.plan(false), (size_t)2);
  KC_CHECK_BITS_EQ(p1->start_v, 0.0); KC_CHECK_BITS_EQ(p1->cruise_v, 50.0); KC_CHECK_BITS_EQ(p1->end_v, 50.0); KC_CHECK_BITS_EQ(p1->decel_t, 0.0); KC_CHECK_BITS_EQ(p2->start_v, 50.0); KC_CHECK_BITS_EQ(p2->cruise_v, 50.0); KC_CHECK_BITS_EQ(p2->end_v, 0.0); KC_CHECK_BITS_EQ(p2->accel_t, 0.0); }
KC_TEST(p4mva_queue_plan_lazy_single_flushes_nothing) {   // :170-172: update_flush_count is never cleared (peak_cruise_v2 is 0 at the only move): nothing to process, nothing planned
  MvRig r; auto& th = r.th; auto& q = th->lookahead();
  Move* p1 = mv_add_x(*th, 0, 50, 50.); KC_CHECK_EQ(q.plan(true), (size_t)0); KC_CHECK_BITS_EQ(p1->cruise_v, 0.0); KC_CHECK_BITS_EQ(p1->end_v, 0.0); }
KC_TEST(p4mva_queue_plan_lazy_three_moves_flushes_first) {   // three 1 mm moves at 1 mm/s (max_cruise_v2 1, delta_v2 6000, smooth_delta_v2 3000): flush_count becomes 1 at the middle move, only A is planned: 0 -> 1 -> 1
  MvRig r; auto& th = r.th; auto& q = th->lookahead();
  q.set_flush_time(100.); Move* pa = mv_add_x(*th, 0, 1, 1.); Move* pb = mv_add_x(*th, 1, 2, 1.); Move* pc = mv_add_x(*th, 2, 3, 1.); KC_CHECK_EQ(q.plan(true), (size_t)1);
  KC_CHECK_BITS_EQ(pa->start_v, 0.0); KC_CHECK_BITS_EQ(pa->cruise_v, 1.0); KC_CHECK_BITS_EQ(pa->end_v, 1.0); KC_CHECK_BITS_EQ(pb->cruise_v, 0.0); KC_CHECK_BITS_EQ(pc->cruise_v, 0.0); }

// mva MA.9 (contract 4.17, 7.1; F1 5.4, 5.6, 7.2): _process_moves (:337-366), the queue's flush (:131-182: plan, then _process_moves of the prefix), the toolhead's
// limit_next_junction_speed (:468-471), register_lookahead_callback with a queue (:600-605) and the main-state branch of _flush_handler (:428-444). Every move is
// extrude-only (mv_add_e: no kinematic part, so no trapq entry, no stepper and no motor_enable); no scan time is noted, so the first print_time is 0.25 and
// kin_flush_delay stays 0.001. Unit prefix p4mva_proc_.
KC_TEST(p4mva_proc_extrude_only_single_move) {   // F1 5.4: NeedPrime -> main -> NeedPrime; extruder.move(print_time 0.25, move); the end of the move is ((0.25 + accel_t) + cruise_t) + decel_t
  MvRig rig; auto& th = rig.th; auto& ex = rig.ex;
  mv_add_e(*th, 5., 50.); th->get_last_move_time(); KC_CHECK_EQ(ex.moves.size(), (size_t)1); const auto r = ex.moves[0]; KC_CHECK_BITS_EQ(r.print_time, 0.25); KC_CHECK_BITS_EQ(r.cruise_v, 50.0); KC_CHECK_BITS_EQ(r.start_v, 0.0);
  CHECK(std::fabs(th->print_time() - (((0.25 + r.accel_t) + r.cruise_t) + r.decel_t)) < 1e-9); KC_CHECK_EQ(th->special_queuing_state(), std::string("NeedPrime")); CHECK(th->lookahead().empty()); }
KC_TEST(p4mva_proc_kicks_flush_timer_after_flush) {   // :362-363 note_mcu_movequeue_activity(next_move_time + kin_flush_delay, True); one `timer update` row (F1 8.2)
  MvRig r; auto& f = r.f; auto& th = r.th;
  const size_t n0 = f.rows().size(); mv_add_e(*th, 5., 50.); th->get_last_move_time(); CHECK(std::fabs(th->need_flush_time() - (th->print_time() + 0.001)) < 1e-9); CHECK(std::fabs(th->step_gen_time() - th->need_flush_time()) < 1e-12);
  KC_CHECK_EQ(mv_count(mv_evs(f, n0), "timer|update|ToolHead._flush_handler"), (size_t)1); }
KC_TEST(p4mva_proc_lookahead_callback_gets_move_end_time) {   // :600-605: with a queue the callback joins last_move.timing_callbacks and runs with the end time of _process_moves
  MvRig rig; auto& th = rig.th; auto& ex = rig.ex;
  mv_add_e(*th, 5., 50.); double seen = -1.; th->register_lookahead_callback([&](double t) { seen = t; }); KC_CHECK_BITS_EQ(seen, -1.0); th->get_last_move_time(); const auto r = ex.moves[0];
  KC_CHECK_BITS_EQ(seen, ((0.25 + r.accel_t) + r.cruise_t) + r.decel_t); }
KC_TEST(p4mva_proc_limit_next_junction_speed) {   // :468-471: applies to the last queued move; a no-op on an empty queue
  MvRig r; auto& th = r.th;
  th->limit_next_junction_speed(5.); Move* pm = mv_add_e(*th, 5., 50.); th->limit_next_junction_speed(7.); KC_CHECK_BITS_EQ(pm->next_junction_v2, 49.0); th->limit_next_junction_speed(100.); KC_CHECK_BITS_EQ(pm->next_junction_v2, 49.0); }
KC_TEST(p4mva_proc_threshold_triggers_lazy_flush) {   // three E 1 mm moves at speed 1 (min_move_t 1.0): 2.0 - 1.0 - 1.0 = 0 <= 0 at the third add: flush(lazy=True) processes only the first (hand-derived like MA.8); the state becomes main
  MvRig r; auto& th = r.th; auto& ex = r.ex;
  mv_add_e(*th, 1., 1.); mv_add_e(*th, 1., 1.); Move* pc = mv_add_e(*th, 1., 1.); KC_CHECK_EQ(ex.moves.size(), (size_t)1); KC_CHECK_EQ(th->special_queuing_state(), std::string());
  CHECK(!th->lookahead().empty()); CHECK(th->lookahead().get_last() == pc); KC_CHECK_BITS_EQ(th->lookahead().junction_flush(), 0.25); CHECK(!th->check_busy(0.).lookahead_empty); }
KC_TEST(p4mva_proc_main_state_defers_pause_checks) {   // :412-413: in the main state need_check_pause = est_print_time + 2.0 + 0.100; E 1 mm at speed 20 (min_move_t 0.05) with set_flush_time(0.1): the third add flushes A (0.1 - 0.05 - 0.05 = 0 exactly)
  MvRig r; auto& th = r.th; auto& ex = r.ex;
  th->lookahead().set_flush_time(0.1); mv_add_e(*th, 1., 20.); mv_add_e(*th, 1., 20.); mv_add_e(*th, 1., 20.); th->dwell(0.);   // get_last_move_time in the main state is lookahead.flush(): B and C
  KC_CHECK_EQ(th->special_queuing_state(), std::string()); CHECK(std::fabs(th->need_check_pause() - 2.1) < 1e-9); KC_CHECK_EQ(ex.moves.size(), (size_t)3); }
KC_TEST(p4mva_proc_flush_handler_main_state_branches) {   // :433-444: buffer 3.25 > 1.0 returns eventtime + 3.25 - 1.0 and flushes nothing; a low buffer flushes the queue and sets check_stall_time
  { MvRig a; mv_add_e(*a.th, 3., 1.); mv_add_e(*a.th, 1., 1.); mv_add_e(*a.th, 1., 1.);   // the third add flushes A, 3 s long: print_time ~ 3.25, main state
    CHECK(std::fabs(a.th->flush_timer()->callback(0.0) - 2.25) < 1e-6); CHECK(!a.th->lookahead().empty()); }
  { MvRig b; b.th->lookahead().set_flush_time(0.1); mv_add_e(*b.th, 1., 20.); mv_add_e(*b.th, 1., 20.); mv_add_e(*b.th, 1., 20.);   // print_time ~ 0.30
    b.th->flush_timer()->callback(0.0); CHECK(b.th->lookahead().empty()); KC_CHECK_EQ(b.th->special_queuing_state(), std::string("NeedPrime")); KC_CHECK_BITS_EQ(b.th->check_stall_time(), b.th->print_time()); } }
