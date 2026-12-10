// SPDX-License-Identifier: GPL-3.0-only
// Mod MD.4 (contract 4.2, 4.10, Changes 41; K/extras/idle_timeout.py:15-16, 34-38, 96-105; F2 0.5, 0.13, 9; F1 5.5): IdleTimeout::handle_sync_print_time with
// the swapped parameter names (the event sends (curtime, est_print_time, print_time), toolhead.py:335) and get_status. The event of every test is that of
// REF/m05: the batch's ready time 5.0 s, the estimate 0.0 and the first move's start 0.27. Unit prefix p4mod_idle_.
#include "../kctest.h"
#include "mod_testenv.h"
#include "../../../src/kc/motion/idle_timeout_impl.h"
#include <ph/kc/events.h>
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
