// SPDX-License-Identifier: GPL-3.0-only
// P2.5: Reactor timers, pause, fiber hand-off, fiber cap (unit prefix reactor_).
#include "p2util.h"
using namespace ph::kc;

KC_TEST(reactor_equal_wake_fires_in_registration_order_with_one_eventtime) { Rig g; for (const char* n : {"A", "B", "C"}) g.r.register_timer([&g, n](double ev) { g.log.push_back(std::string(n) + "@" + hex(ev)); return kNever; }, 0.25);
  g.stop_at(0.5); g.r.run(); KC_CHECK_EQ(g.log, (V{"A@3fd0000000000000", "B@3fd0000000000000", "C@3fd0000000000000"})); CHECK(g.poller.polls == (std::vector<int>{0, 250, 0, 250, 0})); }
KC_TEST(reactor_timer_registered_in_a_pass_waits_for_the_next_pass) { Rig g;   // T02
  g.r.register_timer([&](double) { g.r.register_timer([&](double) { g.log.push_back(g.ev("N")); return kNever; }, 0.0); g.log.push_back(g.ev("A") + " next=" + hex(g.r.next_timer())); return kNever; }, 0.25);
  g.r.register_timer([&](double) { g.log.push_back(g.ev("B")); return kNever; }, 0.25); g.stop_at(0.5); g.r.run();
  KC_CHECK_EQ(g.log, (V{"A p=2 next=0000000000000000", "B p=2", "N p=3"})); }
KC_TEST(reactor_update_timer_now_later_slot_same_pass_earlier_slot_next_pass) { Rig g; TimerPtr t1, t3;   // T03
  t1 = g.r.register_timer([&](double) { g.log.push_back(g.ev("T1")); return kNever; }, 0.25);
  g.r.register_timer([&](double) { g.log.push_back(g.ev("T2")); g.r.update_timer(t1, kNow); g.r.update_timer(t3, kNow); return kNever; }, 0.25);
  t3 = g.r.register_timer([&](double) { g.log.push_back(g.ev("T3")); return kNever; }, 0.5); g.stop_at(1.0); g.r.run();
  KC_CHECK_EQ(g.log, (V{"T1 p=2", "T2 p=2", "T3 p=2", "T1 p=3"})); }
KC_TEST(reactor_unregister_in_a_pass_skips_the_later_timer_and_double_unregister_throws) { Rig g; TimerPtr b;   // T04
  g.r.register_timer([&](double) { g.r.unregister_timer(b); g.log.push_back("A"); return kNever; }, 0.25);
  b = g.r.register_timer([&](double) { g.log.push_back("B"); return kNever; }, 0.25); g.stop_at(0.5); g.r.run(); KC_CHECK_EQ(g.log, (V{"A"}));
  try { g.r.unregister_timer(b); CHECK(false); } catch (const std::logic_error&) {}  g.r.update_timer(b, 0.0); }   // update on an unregistered timer is legal
KC_TEST(reactor_poll_timeout_is_ceil_of_the_float_gap_capped_at_one_second) {   // F4 2.1 and trace T10/T11
  { Rig g(0.014); double at = 0; g.r.register_timer([&](double ev) { at = ev; g.r.end(); return kNever; }, 0.018000000000000002); g.r.run();
    CHECK(g.poller.polls == (std::vector<int>{0, 5, 0})); KC_CHECK_BITS_EQ(at, 0.014 + 5 / 1000.0); }   // the gap times 1000 is 4.000000000000002
  { Rig g; g.r.register_timer([&](double) { g.r.end(); return kNever; }, 5.0); g.r.run(); KC_CHECK_EQ(g.poller.polls[1], 1000); }
  { Rig g; g.r.register_timer([&](double) { g.r.end(); return kNever; }, 0.0004); g.r.run(); KC_CHECK_EQ(g.poller.polls[1], 1); } }   // 1 ms floor
KC_TEST(reactor_pause_from_a_timer_returns_the_waking_passes_eventtime) { Rig g; double ret = 0;   // T05
  g.r.register_timer([&](double) { ret = g.r.pause(0.2501); g.r.end(); return kNever; }, 0.0);
  g.r.register_timer([&](double) { g.log.push_back("Q fibers=" + std::to_string(g.r.fiber_count()) + " free=" + std::to_string(g.r.free_fiber_count())); return kNever; }, 0.125);
  g.r.run(); KC_CHECK_BITS_EQ(ret, 0.125 + 126 / 1000.0); CHECK(ret != 0.2501); KC_CHECK_EQ(g.log, (V{"Q fibers=2 free=0"}));
  KC_CHECK_EQ(g.r.fiber_count(), (size_t)2); KC_CHECK_EQ(g.r.free_fiber_count(), (size_t)1); }   // the first dispatch fiber was parked when P's callback returned
KC_TEST(reactor_fiber_cap_refuses_the_next_fiber) { Rig g; g.r.set_fiber_cap(3);   // dispatch fiber + two pausing timers; the third pause needs a fourth fiber
  for (int i = 0; i < 3; i++) g.r.register_timer([&](double) { g.r.pause(kNever); return kNever; }, 0.25);
  try { g.r.run(); CHECK(false); } catch (const FiberCapExceeded&) {}  g.r.finalize(); }
