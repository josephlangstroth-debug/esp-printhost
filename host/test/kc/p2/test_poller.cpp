// SPDX-License-Identifier: GPL-3.0-only
// P2.4: VirtualPoller and RealPoller (unit prefix poller_).
#include "../kctest.h"
#include <ph/kc/clock.h>
#include <ph/kc/feed.h>
#include <ph/kc/poller.h>
#include <chrono>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
using namespace ph::kc;

KC_TEST(poller_virtual_idle_advances_by_ms_division) { VirtualClock c(0.1); VirtualPoller p(c, nullptr, -1); std::vector<PollEvent> o;   // 9, 13 and 18 ms are values where ms/1000.0 and ms*0.001 differ (10, 3, 250 are not)
  p.wait(9, o); KC_CHECK_BITS_EQ(c.monotonic(), 0.1 + 9 / 1000.0); p.wait(13, o); KC_CHECK_BITS_EQ(c.monotonic(), (0.1 + 9 / 1000.0) + 13 / 1000.0); CHECK(o.empty()); }
KC_TEST(poller_virtual_zero_timeout_never_advances) { VirtualClock c(2.0); VirtualPoller p(c, nullptr, -1); std::vector<PollEvent> o; p.wait(0, o); p.wait(-5, o); KC_CHECK_BITS_EQ(c.monotonic(), 2.0); CHECK(o.empty()); }
KC_TEST(poller_virtual_wake_reports_async_with_no_time) { VirtualClock c(0.0); VirtualPoller p(c, nullptr, -1); std::vector<PollEvent> o;
  p.wake(); p.wait(1000, o); KC_CHECK_EQ(o.size(), (size_t)1); KC_CHECK_EQ(o[0].fd, kAsyncFd); CHECK(o[0].in); KC_CHECK_BITS_EQ(c.monotonic(), 0.0); o.clear(); p.wait(10, o); CHECK(o.empty()); }
KC_TEST(poller_virtual_feed_arrival_is_exact_and_stays_readable) { VirtualClock c(0.1); Feed f(0.0, {{0.3, "x"}}, kNever); VirtualPoller p(c, &f, 7); p.add(7, true, false); std::vector<PollEvent> o;
  p.wait(1000, o); KC_CHECK_BITS_EQ(c.monotonic(), 0.3); KC_CHECK_EQ(o.size(), (size_t)1); KC_CHECK_EQ(o[0].fd, 7); CHECK(o[0].in && !o[0].hup);   // not 0.1 + k/1000.0
  o.clear(); p.wait(1000, o); KC_CHECK_EQ(o.size(), (size_t)1); KC_CHECK_BITS_EQ(c.monotonic(), 0.3);   // unread data: level-triggered, no time passes (rule 1)
  uint8_t b[4]; f.read(0.3, b, 4); o.clear(); p.wait(10, o); CHECK(o.empty()); KC_CHECK_BITS_EQ(c.monotonic(), 0.3 + 10 / 1000.0); }
KC_TEST(poller_virtual_arrival_boundary_and_beyond) { VirtualClock c(0.0); Feed f(0.0, {{0.25, "x"}, {5.0, "y"}}, kNever); VirtualPoller p(c, &f, 7); p.add(7, true, false); std::vector<PollEvent> o;
  p.wait(250, o); KC_CHECK_BITS_EQ(c.monotonic(), 0.25); KC_CHECK_EQ(o.size(), (size_t)1);   // arrival == end is inclusive
  uint8_t b[4]; f.read(0.25, b, 4); o.clear(); p.wait(100, o); CHECK(o.empty()); KC_CHECK_BITS_EQ(c.monotonic(), 0.25 + 100 / 1000.0); }   // arrival 5.0 > end
KC_TEST(poller_virtual_unregistered_feed_not_reported_but_time_advances) { VirtualClock c(0.0); Feed f(0.0, {{0.5, "x"}}, kNever); VirtualPoller p(c, &f, 7); std::vector<PollEvent> o;
  p.wait(1000, o); CHECK(o.empty()); KC_CHECK_BITS_EQ(c.monotonic(), 0.5); }
KC_TEST(poller_virtual_ms_rounding_switch) { VirtualClock c(0.1); Feed f(0.0, {{0.3004, "x"}}, kNever); VirtualPoller p(c, &f, 7); p.set_feed_rounding_ms(true); p.add(7, true, false); std::vector<PollEvent> o;
  p.wait(1000, o); KC_CHECK_BITS_EQ(c.monotonic(), 0.1 + 201 / 1000.0); }
KC_TEST(poller_virtual_eof_reports_hup) { VirtualClock c(0.0); Feed f(0.0, {}, 0.5); VirtualPoller p(c, &f, 7); p.add(7, true, false); std::vector<PollEvent> o;
  p.wait(1000, o); KC_CHECK_BITS_EQ(c.monotonic(), 0.5); KC_CHECK_EQ(o.size(), (size_t)1); CHECK(o[0].in && o[0].hup); }
KC_TEST(poller_virtual_hup_at_eof_without_in_flag) { VirtualClock c(0.0); Feed f(0.0, {}, 0.5); VirtualPoller p(c, &f, 7); p.add(7, false, false); std::vector<PollEvent> o;
  p.wait(1000, o); KC_CHECK_BITS_EQ(c.monotonic(), 0.5); KC_CHECK_EQ(o.size(), (size_t)1); CHECK(o[0].hup && !o[0].in);   // POLLHUP is reported whatever the registered flags
  VirtualClock c2(0.0); Feed g(0.0, {{0.2, "x"}}, 0.5); VirtualPoller q(c2, &g, 7); q.add(7, false, false); o.clear();   // and beside unread data: a closed pipe reports both
  q.wait(1000, o); KC_CHECK_BITS_EQ(c2.monotonic(), 0.2); CHECK(o.empty()); q.wait(1000, o); KC_CHECK_BITS_EQ(c2.monotonic(), 0.5); KC_CHECK_EQ(o.size(), (size_t)1); CHECK(o[0].hup && !o[0].in); }
KC_TEST(poller_virtual_modify_after_data_still_reports_eof_hup) { VirtualClock c(0.0); Feed f(0.0, {{0.2, "x"}}, 0.5); VirtualPoller p(c, &f, 7); p.add(7, true, false); std::vector<PollEvent> o;
  p.wait(1000, o); uint8_t b[4]; f.read(c.monotonic(), b, 4); p.modify(7, false, false); o.clear(); p.wait(1000, o); KC_CHECK_BITS_EQ(c.monotonic(), 0.5); KC_CHECK_EQ(o.size(), (size_t)1); CHECK(o[0].hup); }
KC_TEST(poller_virtual_limit_throws_and_keeps_the_clock) { VirtualClock c(9.5); VirtualPoller p(c, nullptr, -1); p.set_limit(10.0); std::vector<PollEvent> o;
  p.wait(400, o); KC_CHECK_BITS_EQ(c.monotonic(), 9.5 + 400 / 1000.0); bool t = false;
  try { p.wait(200, o); } catch (const std::runtime_error& e) { t = std::string(e.what()) == "virtual time limit"; } CHECK(t); KC_CHECK_BITS_EQ(c.monotonic(), 9.5 + 400 / 1000.0); }
KC_TEST(poller_virtual_limit_boundary_and_feed_arrival) { VirtualClock c(9.0); VirtualPoller p(c, nullptr, -1); p.set_limit(10.0); std::vector<PollEvent> o; p.wait(1000, o); KC_CHECK_BITS_EQ(c.monotonic(), 10.0);   // equal is allowed
  VirtualClock c2(0.0); Feed f(0.0, {{20.0, "x"}}, kNever); VirtualPoller q(c2, &f, 7); q.set_limit(10.0); q.add(7, true, false); bool t = false;
  try { q.wait(100000, o); } catch (const std::runtime_error&) { t = true; } CHECK(t); KC_CHECK_BITS_EQ(c2.monotonic(), 0.0); }
KC_TEST(poller_real_wake_from_another_thread_interrupts_the_wait) { RealPoller p; RealClock c; std::vector<PollEvent> o;
  std::thread t([&] { std::this_thread::sleep_for(std::chrono::milliseconds(20)); p.wake(); }); double t0 = c.monotonic(); p.wait(5000, o); double dt = c.monotonic() - t0; t.join();
  KC_CHECK_EQ(o.size(), (size_t)1); KC_CHECK_EQ(o[0].fd, kAsyncFd); CHECK(dt < 2.0); }
KC_TEST(poller_real_timeout_zero_timeout_and_remembered_wake) { RealPoller p; RealClock c; std::vector<PollEvent> o; p.wait(0, o); CHECK(o.empty());
  double t0 = c.monotonic(); p.wait(30, o); CHECK(c.monotonic() - t0 >= 0.025 && o.empty()); p.wake(); p.wait(5000, o); KC_CHECK_EQ(o.size(), (size_t)1); }   // a wake before wait is not lost
