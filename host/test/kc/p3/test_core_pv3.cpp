// SPDX-License-Identifier: GPL-3.0-only
// PV3 (plan 1's final review): the three edges of the reactor that Printer::run meets: pause(NEVER) outside a loop, Mutex::lock outside a loop,
// and pause after an exception ended run().
#include "../kctest.h"
#include <ph/kc/clock.h>
#include <ph/kc/feed.h>
#include <ph/kc/poller.h>
#include <ph/kc/reactor.h>
#include <functional>
#include <stdexcept>
#include <string>

using namespace ph::kc;

namespace {

// the what() of the std::exception that f throws, "" when none
std::string what_of(const std::function<void()>& f) {
    try { f(); } catch (const std::exception& e) { return e.what(); }
    return std::string();
}

// the exception type of f is std::logic_error exactly when this is true
bool throws_logic_error(const std::function<void()>& f) {
    try { f(); } catch (const std::logic_error&) { return true; } catch (...) { return false; }
    return false;
}

}  // namespace

KC_TEST(core_pv3_sys_pause_never) {
    VirtualClock clock{0.0}; Feed feed{0.0, {}, kNever}; VirtualPoller poller{clock, &feed, -1}; Reactor reactor{clock, poller};
    KC_CHECK_EQ(what_of([&] { reactor.pause(kNever); }), std::string("pause(NEVER) outside a loop"));   // Python raises OverflowError here; the type is std::logic_error
    CHECK(throws_logic_error([&] { reactor.pause(kNever); }));
    KC_CHECK_BITS_EQ(clock.monotonic(), 0.0);
}
KC_TEST(core_pv3_mutex_lock_outside_loop) {
    VirtualClock clock{0.0}; Feed feed{0.0, {}, kNever}; VirtualPoller poller{clock, &feed, -1}; Reactor reactor{clock, poller};
    Mutex m(reactor, true);
    KC_CHECK_EQ(what_of([&] { m.lock(); }), std::string("Mutex::lock outside a loop"));
    CHECK(throws_logic_error([&] { m.lock(); }));
    KC_CHECK_BITS_EQ(clock.monotonic(), 0.0);
    CHECK(m.test());                      // the mutex is still held by its first owner
    Mutex free_m(reactor, false);         // an unlocked mutex is taken without a loop, as in Python
    free_m.lock();
    CHECK(free_m.test());
}
KC_TEST(core_pv3_pause_after_failed_run) {
    VirtualClock clock{0.0}; Feed feed{0.0, {}, kNever}; VirtualPoller poller{clock, &feed, -1}; Reactor reactor{clock, poller};
    reactor.register_callback([](double) -> Value { throw std::runtime_error("boom"); });
    KC_CHECK_EQ(what_of([&] { reactor.run(); }), std::string("boom"));
    double r = 0;
    CHECK(what_of([&] { r = reactor.pause(0.51); }).empty());   // Python's switch into a dead greenlet returns the waketime with the clock untouched
    KC_CHECK_BITS_EQ(r, 0.51);
    KC_CHECK_BITS_EQ(clock.monotonic(), 0.0);
}
