// SPDX-License-Identifier: GPL-3.0-only
// request_restart, the EOF tail (contract 4.4, 4.10, 4.11; K/gcode.py:331-340; F1 4.5): while the printer is ready, get_last_move_time, the
// gcode:request_restart event with {print_time}, dwell(0.5) and wait_moves in that order, then request_exit(result); when not ready (before klippy:ready or
// after klippy:shutdown) only request_exit. RuToolHead::log() records the toolhead calls and the test handler appends "event <print_time as %g>".
#include "../kctest.h"
#include "run_testenv.h"
#include <ph/kc/events.h>
#include <cstdio>
#include <string>
#include <variant>
#include <vector>

namespace {
using ph::kc::EventArgs;
}  // namespace

KC_TEST(p4run_restart_ready_order) { RuFixture fx(false);
  fx.printer->register_event_handler("gcode:request_restart", "Ru.ev", [](const EventArgs& a) { char b[32]; std::snprintf(b, sizeof b, "event %g", std::get<double>(a.values.at(0))); RuToolHead::log().push_back(b); }); fx.ready();
  fx.g().request_restart("exit"); KC_CHECK_EQ(RuToolHead::log(), (std::vector<std::string>{"get_last_move_time", "event 1.5", "dwell 0.5", "wait_moves"})); KC_CHECK_EQ(fx.printer->run_result(), std::string("exit")); }   // K/gcode.py:333-340
KC_TEST(p4run_restart_not_ready_only_exits) { RuFixture fx(false); fx.g().request_restart("restart"); CHECK(RuToolHead::log().empty()); KC_CHECK_EQ(fx.printer->run_result(), std::string("restart")); }   // gcode.py:332: the first statement is `if self.is_printer_ready`
KC_TEST(p4run_restart_after_shutdown_only_exits) { RuFixture fx(false); fx.ready(); fx.printer->send_event("klippy:shutdown"); fx.g().request_restart("exit"); CHECK(RuToolHead::log().empty()); KC_CHECK_EQ(fx.printer->run_result(), std::string("error_exit")); }   // GCodeIO._handle_shutdown (RU.7, gcode.py:402-408) requested error_exit first and run_result is set once (klippy.py request_exit)
