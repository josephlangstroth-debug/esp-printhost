// SPDX-License-Identifier: GPL-3.0-only
// mva MA.8 (contract 4.17, Changes 27): the look-ahead queue (K/toolhead.py:117-191): add_move (:183-191), reset (:122-124) and the planning pass plan(lazy)
// (:131-173, F1 5.3: the backward pass, the set_junction calls, the flush count). Every move is mv_add_x on MvRig (kMvCfg: max_accel 3000, max_accel_to_decel
// 1500; MvExtruder answers calc_junction with move.max_cruise_v2). Unit prefix p4mva_queue_.
#include "../kctest.h"
#include "mva_testenv.h"
#include <cstddef>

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
