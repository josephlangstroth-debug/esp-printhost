// SPDX-License-Identifier: GPL-3.0-only
// P2.6: file descriptors, async callbacks, exception escape (unit prefix reactor_) and finalize against a kill that is swallowed (prefix fiber_, with the P2.6 fix of fiber_thread.cpp).
#include "p2util.h"
#include <ph/kc/feed.h>
#include <atomic>
#include <chrono>
#include <thread>
using namespace ph::kc;

KC_TEST(reactor_exception_escapes_run_and_a_second_run_recovers) { Rig g;                                        // T13
  g.r.register_timer([&](double) -> double { throw std::runtime_error("boom"); }, 0.25); g.r.register_timer([&](double) { g.log.push_back("B"); return kNever; }, 0.25);
  try { g.r.run(); CHECK(false); } catch (const std::runtime_error& e) { KC_CHECK_EQ(std::string(e.what()), std::string("boom")); }
  KC_CHECK_BITS_EQ(g.r.next_timer(), kNever);                                                                       // stale-high, deliberately not repaired
  g.r.register_callback([&](double) { g.log.push_back("RECOVERY"); return Value{}; }, kNow); g.stop_at(1.0); g.r.run(); KC_CHECK_EQ(g.log, (V{"B", "RECOVERY"})); }   // B was not reached in the failed pass; the recovery callback sits after it in the vector
KC_TEST(reactor_end_from_a_resumed_fiber_still_returns_and_finalize_unwinds_the_rest) { Rig g; bool unwound = false; struct U { bool& f; ~U() { f = true; } };   // T12
  g.r.register_timer([&](double) { g.r.pause(0.5); g.r.end(); return kNever; }, 0.25);
  g.r.register_timer([&](double) { U u{unwound}; g.r.pause(kNever); return kNever; }, 0.25); g.r.run(); CHECK(!unwound); g.r.finalize(); CHECK(unwound); KC_CHECK_EQ(g.r.fiber_count(), (size_t)0); }
KC_TEST(reactor_fd_read_callback_runs_at_the_arrival_instant_until_unregistered) { VirtualClock c; Feed f(0.0, {{0.25, "hi"}, {0.5, "yo"}}, kNever); VirtualPoller p(c, &f, 9); Reactor r(c, p); std::vector<std::string> log; Reactor::FdHandlePtr h;
  h = r.register_fd(9, [&](double ev) { uint8_t b[8]; size_t n = f.read(c.monotonic(), b, 8); log.push_back(hex(ev) + ":" + std::string((char*)b, n)); if (log.size() == 1) r.unregister_fd(h); });
  r.register_timer([&](double) { r.end(); return kNever; }, 1.0); r.run(); KC_CHECK_EQ(log, (V{"3fd0000000000000:hi"})); }
KC_TEST(reactor_async_entries_from_another_thread_wake_the_sleeping_loop) { RealClock c; RealPoller p; Reactor r(c, p); std::vector<std::string> log; auto done = r.completion(); std::atomic<bool> cb_ran{false}; std::atomic<bool> running{false}; r.register_timer([&](double) { running = true; return kNever; }, kNow);
  r.register_timer([&](double) { log.push_back("W=" + std::to_string(std::get<int64_t>(done->wait(c.monotonic() + 5.0, int64_t(-1))))); r.end(); return kNever; }, kNow);
  std::thread t([&] { for (int i = 0; i < 3000 && !running; i++) std::this_thread::sleep_for(std::chrono::milliseconds(1)); r.register_async_callback([&](double) { log.push_back("CB"); cb_ran = true; return Value{}; });
    for (int i = 0; i < 3000 && !cb_ran; i++) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    r.async_complete(done, int64_t(42)); });
  double t0 = c.monotonic(); r.run(); t.join(); KC_CHECK_EQ(log, (V{"CB", "W=42"})); CHECK(c.monotonic() - t0 < 3.0); }
KC_TEST(reactor_async_before_run_throws_logic_error) { Rig g; bool ran = false; auto c = g.r.completion();
  try { g.r.register_async_callback([&](double) { ran = true; return Value{}; }); CHECK(false); } catch (const std::logic_error&) {}
  try { g.r.async_complete(c, int64_t(1)); CHECK(false); } catch (const std::logic_error&) {}
  g.stop_at(0.25); g.r.run(); CHECK(!ran && !c->test()); }   // both throw and queue nothing: the first run() drains an empty queue (the helper thread of the test above waits for the reactor to be running, so it never hits this path)
KC_TEST(fiber_finalize_returns_when_a_paused_callback_swallows_the_kill_and_returns) { Rig g; bool swallowed = false;   // the kill is not the end of the callback: it returns into a dispatch loop whose reactor is finalized
  g.r.register_timer([&](double) { try { g.r.pause(kNever); } catch (...) { swallowed = true; } return kNever; }, 0.25); g.stop_at(0.5); g.r.run();
  g.r.finalize(); CHECK(swallowed); KC_CHECK_EQ(g.r.fiber_count(), (size_t)0); KC_CHECK_EQ(g.r.free_fiber_count(), (size_t)0); }
KC_TEST(fiber_finalize_returns_when_a_paused_callback_throws_while_unwinding) { Rig g; bool thrown = false;
  g.r.register_timer([&](double) { try { g.r.pause(kNever); } catch (const FiberKilled&) { thrown = true; throw std::runtime_error("while unwinding"); } return kNever; }, 0.25); g.stop_at(0.5); g.r.run();
  g.r.finalize(); CHECK(thrown); KC_CHECK_EQ(g.r.fiber_count(), (size_t)0); }
KC_TEST(reactor_finalize_drops_the_pause_timers_of_killed_fibers) { Rig g; g.stop_at(0.28); bool fired = false;
  g.r.register_timer([&](double) { g.r.pause(0.3); return kNever; }, 0.25); g.r.run();                                 // the pause timer (wake 0.3) is still registered when end() stops the run
  KC_CHECK_EQ(g.r.timer_count(), (size_t)3); g.r.finalize(); KC_CHECK_EQ(g.r.timer_count(), (size_t)2);                  // the stop timer and the 0.25 timer remain; the killed fiber's pause timer does not
  g.clock.advance_to(1.0); g.r.register_timer([&](double) { fired = true; g.r.end(); return kNever; }, kNow);          // the stale pause timer (0.3) is due now: it must not be there to fire
  g.r.run(); CHECK(fired); KC_CHECK_EQ(g.r.fiber_count(), (size_t)1); g.r.finalize(); KC_CHECK_EQ(g.r.fiber_count(), (size_t)0); }
KC_TEST(reactor_unregister_fd_with_a_stale_handle_keeps_the_new_registration) { VirtualClock c; Feed f(0.0, {{0.25, "hi"}}, kNever); VirtualPoller p(c, &f, 9); Reactor r(c, p); std::vector<std::string> log;
  auto h1 = r.register_fd(9, [&](double) { log.push_back("old"); }); r.unregister_fd(h1);
  auto h2 = r.register_fd(9, [&](double) { uint8_t b[8]; size_t n = f.read(c.monotonic(), b, 8); log.push_back("new:" + std::string((char*)b, n)); });
  try { r.unregister_fd(h1); CHECK(false); } catch (const std::logic_error&) {}                                          // h1 is not the registration of fd 9 any more
  r.register_timer([&](double) { r.end(); return kNever; }, 1.0); r.run(); KC_CHECK_EQ(log, (V{"new:hi"}));
  r.unregister_fd(h2); try { r.unregister_fd(h2); CHECK(false); } catch (const std::logic_error&) {} }
