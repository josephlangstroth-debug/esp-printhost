// SPDX-License-Identifier: GPL-3.0-only
// P2.6: Mutex (unit prefix mutex_).
#include "p2util.h"
using namespace ph::kc;

KC_TEST(mutex_fifo_handoff_keeps_the_lock_held) { Rig g; auto m = g.r.mutex();                                   // T08
  g.r.register_timer([&](double) { Mutex::Guard x(*m); g.r.pause(0.5); g.log.push_back("H done"); return kNever; }, 0.25);
  for (const char* n : {"W1", "W2", "W3"}) g.r.register_timer([&g, m, n](double) { m->lock(); g.log.push_back(std::string(n) + " locked=" + std::to_string(m->test())); m->unlock(); return kNever; }, 0.3);
  g.stop_at(1.0); g.r.run(); KC_CHECK_EQ(g.log, (V{"H done", "W1 locked=1", "W2 locked=1", "W3 locked=1"})); CHECK(!m->test()); }
KC_TEST(mutex_created_locked_is_unlocked_by_a_timer_that_is_not_the_owner) { Rig g; auto m = g.r.mutex(true); CHECK(m->test());   // T18
  g.r.register_timer([&](double) { m->lock(); g.log.push_back("F1"); m->unlock(); return kNever; }, 0.25);
  g.r.register_timer([&](double) { m->unlock(); g.log.push_back("U"); return kNever; }, 0.5); g.stop_at(1.0); g.r.run(); KC_CHECK_EQ(g.log, (V{"U", "F1"})); CHECK(!m->test()); }
KC_TEST(mutex_guard_runs_when_finalize_kills_a_paused_fiber) { Rig g; auto m = g.r.mutex();
  g.r.register_timer([&](double) { Mutex::Guard x(*m); g.r.pause(kNever); return kNever; }, 0.25); g.stop_at(0.5); g.r.run(); CHECK(m->test()); g.r.finalize(); CHECK(!m->test()); KC_CHECK_EQ(g.r.fiber_count(), (size_t)0); }
KC_TEST(mutex_waiter_killed_by_finalize_leaves_the_queue_clean) { Rig g; auto m = g.r.mutex();
  g.r.register_timer([&](double) { m->lock(); g.r.pause(kNever); return kNever; }, 0.25);                      // holder, never unlocks
  g.r.register_timer([&](double) { m->lock(); g.log.push_back("W locked"); return kNever; }, 0.3);              // waiter, queued behind the holder
  g.stop_at(0.5); g.r.run(); CHECK(m->test()); g.r.finalize(); KC_CHECK_EQ(g.r.fiber_count(), (size_t)0);
  m->unlock(); CHECK(!m->test() && g.log.empty()); }                                                              // a stale queue entry would wake a destroyed fiber here (use-after-free under the stage 5 ASan build)
