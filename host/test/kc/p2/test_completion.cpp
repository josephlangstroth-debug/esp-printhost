// SPDX-License-Identifier: GPL-3.0-only
// P2.5: Completion and register_callback (unit prefix completion_).
#include "p2util.h"
using namespace ph::kc;

KC_TEST(completion_timeout_returns_the_default_and_none_is_a_result) { Rig g; auto c = g.r.completion(); auto d = g.r.completion(); Value r1, r2;
  g.r.register_timer([&](double) { r1 = c->wait(0.5, std::string("late")); d->complete(Value{}); r2 = d->wait(kNever, std::string("x")); g.r.end(); return kNever; }, 0.0);
  g.r.run(); KC_CHECK_EQ(std::get<std::string>(r1), std::string("late")); CHECK(d->test() && !c->test()); CHECK(std::holds_alternative<std::monostate>(r2)); }   // complete(None) counts; no pause on a complete completion
KC_TEST(completion_two_waiters_wake_in_timer_slot_order_and_the_later_complete_wins) { Rig g; auto c = g.r.completion();
  for (const char* n : {"W1", "W2"}) g.r.register_timer([&g, c, n](double) { Value v = c->wait(); g.log.push_back(std::string(n) + "=" + std::to_string(std::get<int64_t>(v))); return kNever; }, 0.25);
  g.r.register_timer([&](double) { c->complete(int64_t(7)); c->complete(int64_t(8)); return kNever; }, 0.5); g.stop_at(1.0); g.r.run(); KC_CHECK_EQ(g.log, (V{"W1=8", "W2=8"})); }
KC_TEST(completion_register_callback_keeps_its_slot_and_completes_with_the_result) { Rig g;
  g.r.register_timer([&](double) { g.log.push_back("T1"); return kNever; }, 0.25); auto c = g.r.register_callback([&](double) { g.log.push_back("CB"); return Value{int64_t(5)}; }, 0.25);
  g.r.register_timer([&](double) { g.log.push_back("T2"); return kNever; }, 0.25); g.stop_at(0.5); g.r.run(); KC_CHECK_EQ(g.log, (V{"T1", "CB", "T2"})); CHECK(c->test()); Value w = c->wait(); KC_CHECK_EQ(std::get<int64_t>(w), (int64_t)5); }   // a named Value: auto&& in the macro would dangle on a temporary
KC_TEST(completion_waiter_killed_by_finalize_leaves_no_stale_waiter) { Rig g; auto c = g.r.completion(); bool woke = false;
  g.r.register_timer([&](double) { c->wait(); woke = true; return kNever; }, 0.25); g.stop_at(0.5); g.r.run(); CHECK(!c->test());
  g.r.finalize(); KC_CHECK_EQ(g.r.fiber_count(), (size_t)0); c->complete(int64_t(1)); CHECK(c->test() && !woke); }   // complete() after finalize must not touch the killed waiter
