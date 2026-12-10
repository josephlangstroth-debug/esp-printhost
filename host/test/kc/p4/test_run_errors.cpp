// SPDX-License-Identifier: GPL-3.0-only
// The error routing of the kc-owned dispatch loop (contract 4.4, D9, D10, D21; gcode.py:211-225, 244-251): the three catch clauses, handle_command_error
// (S record, echo, event, rethrow in a nested frame), respond_error (the echo, then error_exit), the internal error that shuts down, the NotPortedError and
// Step::push shells that fail loudly with no row and no ack, and FiberKilled, which passes every clause.
#include "../kctest.h"
#include "run_testenv.h"
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/step.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/fiber.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using ph::kc::EventArgs;
using ph::kc::FiberKilled;
using ph::kc::McuError;
using ph::kc::NotPortedError;

// fx.k() without its first element (the Ready row of fx.ready())
std::vector<std::string> ek(const RuFixture& fx) {
    std::vector<std::string> v = fx.k();
    if (!v.empty()) v.erase(v.begin());
    return v;
}
int count_of(const std::vector<std::string>& v, const std::string& s) { return static_cast<int>(std::count(v.begin(), v.end(), s)); }
bool contains(const std::vector<std::string>& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); }
}  // namespace

KC_TEST(p4run_err_command_error_echo_ack_event) { RuFixture fx(false); size_t k_at_event = 0;
  fx.cmd("T_BAD", [&](ph::gc::GCodeCommand&) -> ph::gc::Step { throw ph::gc::CommandError("boom"); });
  fx.printer->register_event_handler("gcode:command_error", "Ru.ev", [&](const EventArgs&) { k_at_event = fx.rec.k.size(); }); fx.ready(); fx.g().process_commands({"T_BAD"});
  KC_CHECK_EQ(ek(fx), (std::vector<std::string>{"0|!! boom", "0|ok"})); KC_CHECK_EQ(fx.printer->run_result(), std::string("error_exit")); KC_CHECK_EQ(k_at_event, (size_t)2);   // the echo is written before the event, the ok after (gcode.py:211-225)
  auto rows = fx.rec.events.lines(); KC_CHECK_EQ(count_of(ru_evs(rows), "send_event|gcode:command_error|"), 1); }
KC_TEST(p4run_err_kc_command_error_same_path) { RuFixture fx(false);   // D9
  fx.cmd("T_BAD", [&](ph::gc::GCodeCommand&) -> ph::gc::Step { throw ph::kc::CommandError("boom2"); }); fx.ready(); fx.g().process_commands({"T_BAD"});
  KC_CHECK_EQ(ek(fx), (std::vector<std::string>{"0|!! boom2", "0|ok"})); KC_CHECK_EQ(fx.printer->run_result(), std::string("error_exit"));
  auto rows = fx.rec.events.lines(); KC_CHECK_EQ(count_of(ru_evs(rows), "send_event|gcode:command_error|"), 1); }
KC_TEST(p4run_err_event_handler_error_routes) { RuFixture fx(false);   // D9: errors raised inside event handlers
  fx.cmd("T_EVT", [&](ph::gc::GCodeCommand&) { fx.printer->send_event("t:evt"); return ph::gc::Step::done(); });
  fx.printer->register_event_handler("t:evt", "Ru.ev", [](const EventArgs&) { throw ph::kc::CommandError("deep"); }); fx.ready(); fx.g().process_commands({"T_EVT"});
  KC_CHECK_EQ(ek(fx), (std::vector<std::string>{"0|!! deep", "0|ok"})); KC_CHECK_EQ(fx.printer->run_result(), std::string("error_exit"));
  auto rows = fx.rec.events.lines(); KC_CHECK_EQ(count_of(ru_evs(rows), "send_event|gcode:command_error|"), 1); }
KC_TEST(p4run_err_two_line_text_info_block_first) { RuFixture fx(false);   // gcode.py:244-251
  fx.cmd("T_BAD", [&](ph::gc::GCodeCommand&) -> ph::gc::Step { throw ph::gc::CommandError("a\nb"); }); fx.ready(); fx.g().process_commands({"T_BAD"});
  KC_CHECK_EQ(ek(fx), (std::vector<std::string>{"0|// a\\n// b", "0|!! a", "0|ok"})); }   // ru_k keeps the JSON escape: the newline of the info block is \n there
KC_TEST(p4run_err_nested_frames_echo_three_times) { RuFixture fx(false);   // F6 fact 4: one echo and one event per frame, one ok for the top-level line
  fx.cmd("T_OUT", [&](ph::gc::GCodeCommand&) { fx.g().run_script_from_command("T_IN"); return ph::gc::Step::done(); });
  fx.cmd("T_IN", [&](ph::gc::GCodeCommand&) { fx.g().run_script_from_command("T_BAD"); return ph::gc::Step::done(); });
  fx.cmd("T_BAD", [&](ph::gc::GCodeCommand&) -> ph::gc::Step { throw ph::gc::CommandError("e"); }); fx.ready();
  fx.g().process_commands({"T_OUT"}); KC_CHECK_EQ(ek(fx), (std::vector<std::string>{"2|!! e", "2|!! e", "2|!! e", "2|ok"}));
  auto rows = fx.rec.events.lines(); KC_CHECK_EQ(count_of(ru_evs(rows), "send_event|gcode:command_error|"), 3); }
KC_TEST(p4run_err_internal_error_shuts_down) { RuFixture fx(false);   // gcode.py:218-224
  fx.cmd("T_BOOM", [&](ph::gc::GCodeCommand&) -> ph::gc::Step { throw std::runtime_error("r"); }); fx.ready(); fx.g().process_commands({"T_BOOM"});
  KC_CHECK_EQ(ek(fx), (std::vector<std::string>{"0|// Klipper state: Shutdown", "0|!! Internal error on command:\\\"T_BOOM\\\"", "0|ok"})); CHECK(fx.printer->is_shutdown()); KC_CHECK_EQ(fx.printer->run_result(), std::string("error_exit"));   // ru_k keeps the JSON escapes: the quotes are \" in the K row
  auto rows = fx.rec.events.lines(); CHECK(contains(ru_evs(rows), "shutdown|Internal error on command:\"T_BOOM\"|")); CHECK(!contains(ru_evs(rows), "send_event|gcode:command_error|")); }
KC_TEST(p4run_err_mcu_error_is_internal) { RuFixture fx(false);   // F6 3.3: McuError, StepperError and DripModeEndSignal are not command errors
  fx.cmd("T_BOOM", [&](ph::gc::GCodeCommand&) -> ph::gc::Step { throw McuError("m"); }); fx.ready(); fx.g().process_commands({"T_BOOM"});
  const std::vector<std::string> e = ek(fx); KC_CHECK_EQ(e.size(), (size_t)3); if (e.size() > 1) KC_CHECK_EQ(e[1], std::string("0|!! Internal error on command:\\\"T_BOOM\\\""));
  CHECK(fx.printer->is_shutdown()); }
KC_TEST(p4run_err_not_ported_fails_loudly) { RuFixture fx(false);   // D10: no row, no ack, no shutdown
  fx.cmd("T_NP", [&](ph::gc::GCodeCommand&) -> ph::gc::Step { throw NotPortedError("X.y", 4); }); fx.ready();
  KC_CHECK_EQ(ru_what_of([&] { fx.g().process_commands({"T_NP"}); }), std::string("X.y: plan 4")); KC_CHECK_EQ(fx.k().size(), (size_t)1); CHECK(!fx.printer->is_shutdown()); KC_CHECK_EQ(fx.rec.gline, (int64_t)1); }
KC_TEST(p4run_err_step_push_is_a_shell) { RuFixture fx(false);   // D21
  fx.cmd("T_PUSH", [&](ph::gc::GCodeCommand&) { return ph::gc::Step::push("T_NOP"); }); fx.ready();
  KC_CHECK_EQ(ru_what_of([&] { fx.g().process_commands({"T_PUSH"}); }), std::string("GCodeDispatch.process_commands: Step::push: plan 4")); KC_CHECK_EQ(fx.k().size(), (size_t)1); }
KC_TEST(p4run_err_fiber_killed_passes_silently) { RuFixture fx(false);   // F7 3.3
  fx.cmd("T_KILL", [&](ph::gc::GCodeCommand&) -> ph::gc::Step { throw FiberKilled{}; }); fx.ready();
  bool caught = false; try { fx.g().process_commands({"T_KILL"}); } catch (const FiberKilled&) { caught = true; } CHECK(caught); KC_CHECK_EQ(fx.k().size(), (size_t)1);
  auto rows = fx.rec.events.lines(); CHECK(!contains(ru_evs(rows), "send_event|gcode:command_error|")); CHECK(!fx.printer->is_shutdown()); }
KC_TEST(p4run_err_need_ack_false_rethrows_after_echo) { RuFixture fx(false);   // no ok: the frame is not need_ack
  fx.cmd("T_BAD", [&](ph::gc::GCodeCommand&) -> ph::gc::Step { throw ph::gc::CommandError("boom"); }); fx.ready();
  KC_CHECK_EQ(ru_what_of([&] { fx.g().run_script_from_command("T_BAD"); }), std::string("boom")); KC_CHECK_EQ(ek(fx), (std::vector<std::string>{"0|!! boom"})); }
