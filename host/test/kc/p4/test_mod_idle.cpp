// SPDX-License-Identifier: GPL-3.0-only
// Mod MD.4, MD.5 and MD.9 (contract 4.2, 4.10, 4.11, Changes 41; K/extras/idle_timeout.py:15-16, 34-38, 73-105; F2 0.5, 0.13, 9; F1 5.5): MD.4 tests
// IdleTimeout::handle_sync_print_time with the swapped parameter names (the event sends (curtime, est_print_time, print_time), toolhead.py:335) and
// get_status, each with the event of REF/m05: the batch's ready time 5.0 s, the estimate 0.0 and the first move's start 0.27. MD.5 tests the timer body
// timeout_handler up to the mutex test; MD.9 the mutex tests, the Ready state, transition_idle_state and SET_IDLE_TIMEOUT. Unit prefix p4mod_idle_.
#include "../kctest.h"
#include "mod_testenv.h"
#include "../../../src/kc/motion/idle_timeout_impl.h"
#include <ph/kc/events.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/reactor.h>
#include <ph/kc/status.h>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <variant>
#include <vector>

using namespace ph::kc;

KC_TEST(p4mod_idle_printing_event_value) {   // contract 4.10, F1 5.5: the value is the THIRD argument (the toolhead's print_time) plus PIN_MIN_TIME, not the estimate
  MdFixture f(kMdMcu + "[idle_timeout]\n"); md_toolhead(f); auto idle = md_load<IdleTimeout>(f, "idle_timeout"); idle->handle_ready();
  EventArgs a; a.values = {Value(5.0), Value(0.0), Value(0.27)};
  double seen = -1.; f.printer->register_event_handler("idle_timeout:printing", "test", [&](const EventArgs& e) { seen = std::get<double>(e.values.at(0)); });
  f.printer->send_event("toolhead:sync_print_time", a); KC_CHECK_BITS_EQ(seen, 0.27 + 0.100);
}

KC_TEST(p4mod_idle_sync_timer_wake) {   // F2 0.5: wake = curtime + (0.5 + print_time - est_print_time) with the swapped names = 5.0 + (0.5 + 0.0 - 0.27)
  MdFixture f(kMdMcu + "[idle_timeout]\n"); md_toolhead(f); auto idle = md_load<IdleTimeout>(f, "idle_timeout"); idle->handle_ready();
  EventArgs a; a.values = {Value(5.0), Value(0.0), Value(0.27)};
  size_t n0 = f.rows().size(); f.printer->send_event("toolhead:sync_print_time", a);
  KC_CHECK_EQ(md_evs(f, n0), (std::vector<std::string>{"send_event|toolhead:sync_print_time|", "timer|update|IdleTimeout.timeout_handler", "send_event|idle_timeout:printing|"}));   // F2 9: REF/m05 E#205-E#207
  const double w = idle->timeout_timer()->waketime; KC_CHECK_BITS_EQ(w, 5.0 + (0.5 + 0.0 - 0.27)); CHECK(std::fabs(w - 5.23) < 1e-12);   // the tape value 0x1.4eb851eb851ecp+2 (REF/m05 E#206) is compared bit for bit by G5
  KC_CHECK_EQ(idle->state(), std::string("Printing")); KC_CHECK_BITS_EQ(idle->last_print_start_systime(), 5.0);
}

KC_TEST(p4mod_idle_sync_ignored_while_printing) {   // :97-98
  MdFixture f(kMdMcu + "[idle_timeout]\n"); md_toolhead(f); auto idle = md_load<IdleTimeout>(f, "idle_timeout"); idle->handle_ready();
  EventArgs a; a.values = {Value(5.0), Value(0.0), Value(0.27)};
  f.printer->send_event("toolhead:sync_print_time", a); size_t n0 = f.rows().size(); EventArgs b; b.values = {Value(9.0), Value(0.0), Value(1.0)};
  f.printer->send_event("toolhead:sync_print_time", b); KC_CHECK_EQ(md_evs(f, n0), (std::vector<std::string>{"send_event|toolhead:sync_print_time|"})); KC_CHECK_BITS_EQ(idle->last_print_start_systime(), 5.0);
}

KC_TEST(p4mod_idle_get_status) {   // :34-38: Str state, Float printing_time (0.0 unless Printing), keys in that order
  MdFixture f(kMdMcu + "[idle_timeout]\n"); md_toolhead(f); auto idle = md_load<IdleTimeout>(f, "idle_timeout"); idle->handle_ready();
  EventArgs a; a.values = {Value(5.0), Value(0.0), Value(0.27)};
  StatusVal s0 = idle->get_status(7.5); KC_CHECK_EQ(s0.entries().size(), (size_t)2); KC_CHECK_EQ(s0.entries()[0].first, std::string("state")); KC_CHECK_EQ(s0.entries()[1].first, std::string("printing_time"));
  KC_CHECK_EQ(s0.find("state")->as_str(), std::string("Idle")); CHECK(s0.find("printing_time")->kind() == StatusVal::Kind::Float); KC_CHECK_BITS_EQ(s0.find("printing_time")->as_real(), 0.0);
  f.printer->send_event("toolhead:sync_print_time", a); StatusVal s1 = idle->get_status(7.5); KC_CHECK_EQ(s1.find("state")->as_str(), std::string("Printing")); KC_CHECK_BITS_EQ(s1.find("printing_time")->as_real(), 2.5);
}

// MD.5 (contract 4.11; K/extras/idle_timeout.py:73-95; F2 9): IdleTimeout::timeout_handler from the initial state Idle, which takes the branch of
// Printing (:76). Sums in Python's order, eventtime + READY_TIMEOUT + x; no case reaches the mutex test (contract 4.4, a stub until HO-A).

KC_TEST(p4mod_idle_timeout_busy_lookahead) {   // :82-84: min(2., 10 - 4) = 2.0, lookahead not empty
  MdFixture f(kMdMcu + "[idle_timeout]\n"); auto th = md_toolhead(f); auto idle = md_load<IdleTimeout>(f, "idle_timeout"); idle->handle_ready();
  th->busy = {10.0, 4.0, false}; KC_CHECK_BITS_EQ(idle->timeout_handler(7.0), 7.0 + 0.5 + 2.0);
}

KC_TEST(p4mod_idle_timeout_busy_negative_buffer) {   // :84: max(0., -1.0) = 0.0
  MdFixture f(kMdMcu + "[idle_timeout]\n"); auto th = md_toolhead(f); auto idle = md_load<IdleTimeout>(f, "idle_timeout"); idle->handle_ready();
  th->busy = {3.0, 4.0, false}; KC_CHECK_BITS_EQ(idle->timeout_handler(7.0), 7.0 + 0.5 + 0.0);
}

KC_TEST(p4mod_idle_timeout_wait_ready) {   // :85-87: lookahead empty and buffer_time 0.25 > -READY_TIMEOUT
  MdFixture f(kMdMcu + "[idle_timeout]\n"); auto th = md_toolhead(f); auto idle = md_load<IdleTimeout>(f, "idle_timeout"); idle->handle_ready();
  th->busy = {4.25, 4.0, true}; KC_CHECK_BITS_EQ(idle->timeout_handler(7.0), 7.0 + 0.5 + 0.25);
}

KC_TEST(p4mod_idle_timeout_shutdown_never) {   // :74-75
  MdFixture f(kMdMcu + "[idle_timeout]\n"); md_toolhead(f); auto idle = md_load<IdleTimeout>(f, "idle_timeout"); idle->handle_ready();
  f.printer->invoke_shutdown("test"); KC_CHECK_BITS_EQ(idle->timeout_handler(7.0), kNever);
}

// MD.9 (contract 4.4, Changes 39; K/extras/idle_timeout.py:44-72, 88-95, 106-113; F2 9: no reference reaches these branches, 0.13; F6 10): the mutex tests
// of timeout_handler and check_idle_timeout, the Ready transition, transition_idle_state (a plan 4 shell after its state write) and SET_IDLE_TIMEOUT.
// The fixture of MD.4, initial state Idle.

KC_TEST(p4mod_idle_cmd_set_timeout_text) {   // :107-110: the %.2f text, the field, the current value when TIMEOUT is absent
  MdFixture f(kMdMcu + "[idle_timeout]\n"); md_toolhead(f); auto idle = md_load<IdleTimeout>(f, "idle_timeout"); idle->handle_ready();
  MdReply r = md_run(f, "SET_IDLE_TIMEOUT TIMEOUT=30"); KC_CHECK_EQ(r.out, (std::vector<std::string>{"// idle_timeout: Timeout set to 30.00 s"})); KC_CHECK_BITS_EQ(idle->idle_timeout(), 30.0);
  KC_CHECK_EQ(md_run(f, "SET_IDLE_TIMEOUT").out, (std::vector<std::string>{"// idle_timeout: Timeout set to 30.00 s"}));
  KC_CHECK_EQ(md_run(f, "SET_IDLE_TIMEOUT TIMEOUT=0.005").out, (std::vector<std::string>{"// idle_timeout: Timeout set to 0.01 s"}));   // %.2f of the exact binary value
}

KC_TEST(p4mod_idle_cmd_set_timeout_nan_prints_nan) {   // :107-110 (final review): a NaN passes above=0. (the comparison is false) and CPython's %.2f prints every NaN as "nan", the sign bit of "-nan" included; C prints "-nan"
  MdFixture f(kMdMcu + "[idle_timeout]\n"); md_toolhead(f); auto idle = md_load<IdleTimeout>(f, "idle_timeout"); idle->handle_ready();
  MdReply neg = md_run(f, "SET_IDLE_TIMEOUT TIMEOUT=-nan"); KC_CHECK_EQ(neg.error, std::string()); KC_CHECK_EQ(neg.out, (std::vector<std::string>{"// idle_timeout: Timeout set to nan s"}));
  CHECK(std::isnan(idle->idle_timeout())); CHECK(std::signbit(idle->idle_timeout()));   // the field keeps the value as read
  MdReply pos = md_run(f, "SET_IDLE_TIMEOUT TIMEOUT=nan"); KC_CHECK_EQ(pos.out, (std::vector<std::string>{"// idle_timeout: Timeout set to nan s"}));
}

KC_TEST(p4mod_idle_cmd_set_timeout_bound) {   // above=0.; the default 600 is the config default (:25)
  MdFixture f(kMdMcu + "[idle_timeout]\n"); md_toolhead(f); auto idle = md_load<IdleTimeout>(f, "idle_timeout"); idle->handle_ready();
  MdReply r = md_run(f, "SET_IDLE_TIMEOUT TIMEOUT=0"); KC_CHECK_EQ(r.error, std::string("Error on 'SET_IDLE_TIMEOUT TIMEOUT=0': TIMEOUT must be above 0.0")); KC_CHECK_BITS_EQ(idle->idle_timeout(), 600.0);
}

KC_TEST(p4mod_idle_ready_transition) {   // :88-95: buffer_time -1.0 <= -READY_TIMEOUT, mutex free: Ready, event value est_print_time + PIN_MIN_TIME, wake eventtime + idle_timeout
  MdFixture f(kMdMcu + "[idle_timeout]\n"); auto th = md_toolhead(f); auto idle = md_load<IdleTimeout>(f, "idle_timeout"); idle->handle_ready();
  th->busy = {3.0, 4.0, true}; double seen = -1.; f.printer->register_event_handler("idle_timeout:ready", "test", [&](const EventArgs& a) { seen = std::get<double>(a.values.at(0)); });
  KC_CHECK_BITS_EQ(idle->timeout_handler(7.0), 7.0 + 600.0); KC_CHECK_EQ(idle->state(), std::string("Ready")); KC_CHECK_BITS_EQ(seen, 4.0 + 0.100);
}

KC_TEST(p4mod_idle_timeout_mutex_busy) {   // :88-90
  MdFixture f(kMdMcu + "[idle_timeout]\n"); auto th = md_toolhead(f); auto idle = md_load<IdleTimeout>(f, "idle_timeout"); idle->handle_ready();
  th->busy = {3.0, 4.0, true}; ph::kc::Mutex::Guard g(f.printer->gcode().get_mutex()); KC_CHECK_BITS_EQ(idle->timeout_handler(7.0), 7.0 + 0.5); KC_CHECK_EQ(idle->state(), std::string("Idle"));
}

KC_TEST(p4mod_idle_check_idle_timeout_ladder) {   // :57-72 in the Ready state: idle_time = est_print_time - print_time
  MdFixture f(kMdMcu + "[idle_timeout]\n"); auto th = md_toolhead(f); auto idle = md_load<IdleTimeout>(f, "idle_timeout"); idle->handle_ready();
  th->busy = {3.0, 4.0, true}; idle->timeout_handler(7.0);   // Ready
  th->busy = {3.0, 3.5, true}; KC_CHECK_BITS_EQ(idle->timeout_handler(20.0), 20.0 + 600.0);           // idle_time 0.5 < 1: busy
  th->busy = {3.0, 100.0, false}; KC_CHECK_BITS_EQ(idle->timeout_handler(20.0), 20.0 + 600.0);        // lookahead not empty: busy
  th->busy = {3.0, 100.0, true}; KC_CHECK_BITS_EQ(idle->timeout_handler(20.0), 20.0 + 600.0 - 97.0);  // wait for the timeout
  th->busy = {3.0, 700.0, true}; { ph::kc::Mutex::Guard g(f.printer->gcode().get_mutex()); KC_CHECK_BITS_EQ(idle->timeout_handler(20.0), 20.0 + 1.); }
  KC_CHECK_EQ(md_what_of([&] { idle->timeout_handler(20.0); }), std::string("IdleTimeout.transition_idle_state: plan 4")); KC_CHECK_EQ(idle->state(), std::string("Printing"));
}

KC_TEST(p4mod_idle_cmd_set_timeout_ready_updates_timer) {   // :111-113: only in the Ready state, wake = monotonic + timeout
  MdFixture f(kMdMcu + "[idle_timeout]\n"); auto th = md_toolhead(f); auto idle = md_load<IdleTimeout>(f, "idle_timeout"); idle->handle_ready();
  th->busy = {3.0, 4.0, true}; idle->timeout_handler(7.0); md_run(f, "SET_IDLE_TIMEOUT TIMEOUT=30"); KC_CHECK_BITS_EQ(idle->timeout_timer()->waketime, f.reactor.monotonic() + 30.0);
}
