// SPDX-License-Identifier: GPL-3.0-only
// mva MA.11 (contract 4.4, 4.11; F1 5.7): ToolHead.drip_move (K/toolhead.py:525-551) and _update_drip_move_time (:509-523) on MvRig. The move is extrude-only
// (E 5 mm at 50: accel_t = decel_t = 5e-7, so it lasts 0.1000005 s); the drip cadence is DRIP_SEGMENT_TIME 0.05 s, one flush group per segment, counted by the
// step-generator spy. Unit prefix p4mva_drip_.
#include "../kctest.h"
#include "mva_testenv.h"
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>

using namespace ph::kc;

KC_TEST(p4mva_drip_runs_segments_and_leaves_need_prime) {   // :525-551, never-completed completion: the move lasts 0.1000005 s (E 5 mm at 50: accel_t = decel_t = 5e-7), so the groups are dwell(0.001) 1, segments 0.05 / 0.05 / 5e-7 one each, the move's own _advance_move_time 1, the final flush_step_generation 1: six
  MvRig r; auto& f = r.f; auto& th = r.th; auto& ex = r.ex; auto done = std::make_shared<ph::kc::Completion>(f.reactor);
  auto spy = mv_spy(*th); th->drip_move({0, 0, 0, 5}, 50., done); KC_CHECK_EQ(spy->size(), (size_t)6); CHECK(th->lookahead().empty()); KC_CHECK_EQ(th->special_queuing_state(), std::string("NeedPrime")); KC_CHECK_BITS_EQ(th->flush_timer()->waketime, kNow); CHECK(!th->do_kick_flush_timer()); KC_CHECK_EQ(ex.moves.size(), (size_t)1); }
KC_TEST(p4mva_drip_completed_ends_before_first_segment) {   // :515-516 and 541-546: test() true raises DripModeEndSignal before print_time moves (0.25 + 0.001 from the first dwell); drip_move catches it and resets the queue
  MvRig r; auto& f = r.f; auto& th = r.th; auto& ex = r.ex; auto done = std::make_shared<ph::kc::Completion>(f.reactor);
  done->complete(Value()); th->drip_move({0, 0, 0, 5}, 50., done); CHECK(th->lookahead().empty()); CHECK(std::fabs(th->print_time() - 0.251) < 1e-9); KC_CHECK_EQ(ex.moves.size(), (size_t)1); KC_CHECK_EQ(th->special_queuing_state(), std::string("NeedPrime")); }
KC_TEST(p4mva_drip_command_error_restores_flush_timer) {   // :536-540
  MvRig r; auto& f = r.f; auto& th = r.th; auto& ex = r.ex; auto done = std::make_shared<ph::kc::Completion>(f.reactor);
  ex.throw_text = "Extrude only move too long"; KC_CHECK_EQ(mv_what_of([&] { th->drip_move({0, 0, 0, 5}, 50., done); }), ex.throw_text); KC_CHECK_BITS_EQ(th->flush_timer()->waketime, kNow); KC_CHECK_EQ(th->special_queuing_state(), std::string("NeedPrime")); CHECK(th->lookahead().empty()); }
