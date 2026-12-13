// SPDX-License-Identifier: GPL-3.0-only
// The small GCodeDispatch members of contract 4.4 (gcode.py:165-172, 182-183, 231-234): the gcode status provider over the active command table, the
// ready flag, the dispatcher mutex, create_gcode_command (not a counted line), the K row of klippy:disconnect, the K field g = gline - 1 and the M115
// version text from StartArgs (D11), and the M112 builtin whose body is a plan 4 shell (gcode.py:320-322, D10).
#include "../kctest.h"
#include "run_testenv.h"
#include "ph/gcode_rt/command.h"
#include <ph/kc/reactor.h>
#include <ph/kc/status.h>
#include <cstdint>
#include <string>
#include <vector>

namespace {
using namespace ph::kc;
const ph::gc::Handler nop = ru_nop();
}  // namespace

KC_TEST(p4run_gcode_status_commands_dict) {   // gcode.py:165-172; F7 3.1.1
  RuFixture fx(false); auto s = fx.g().get_status(0.0); const StatusVal* c = s.find("commands"); CHECK(c && c->kind() == StatusVal::Kind::Dict);
  std::vector<std::string> keys; for (const auto& e : c->entries()) keys.push_back(e.first); KC_CHECK_EQ(keys, fx.g().registry().names_in_order());
  KC_CHECK_EQ(keys, (std::vector<std::string>{"M110", "M112", "M115", "RESTART", "FIRMWARE_RESTART", "ECHO", "STATUS", "HELP"}));   // the base table before ready, gcode.py:108-113
  CHECK(c->find("M110")->entries().empty()); KC_CHECK_EQ(c->find("RESTART")->find("help")->as_str(), std::string("Reload config file and restart host software")); }
KC_TEST(p4run_gcode_status_follows_active_table) { RuFixture fx(false); fx.cmd("T_NOP", nop);
  CHECK(!fx.g().get_status(0.0).find("commands")->find("T_NOP")); fx.ready(); auto s = fx.g().get_status(0.0); CHECK(s.find("commands")->find("T_NOP")); KC_CHECK_EQ(s.find("commands")->entries().back().first, std::string("T_NOP"));
  fx.printer->send_event("klippy:shutdown"); CHECK(!fx.g().get_status(0.0).find("commands")->find("T_NOP")); }
KC_TEST(p4run_gcode_ready_flag) { RuFixture fx(false); CHECK(!fx.g().is_printer_ready()); fx.ready(); CHECK(fx.g().is_printer_ready()); fx.printer->send_event("klippy:shutdown"); CHECK(!fx.g().is_printer_ready()); }
KC_TEST(p4run_gcode_disconnect_k_row) { RuFixture fx(false); fx.ready(); fx.printer->send_event("klippy:disconnect"); KC_CHECK_EQ(fx.k(), (std::vector<std::string>{"-1|// Klipper state: Ready", "-1|// Klipper state: Disconnect"})); }   // gcode.py:182-183
KC_TEST(p4run_gcode_k_g_follows_gline) { RuFixture fx(false); fx.g().respond_raw("a"); fx.rec.gline = 4; fx.g().respond_raw("b"); KC_CHECK_EQ(fx.k(), (std::vector<std::string>{"-1|a", "3|b"})); }   // hooks.py:347-349
KC_TEST(p4run_gcode_create_command_not_counted) { RuFixture fx(false); ph::gc::ParamMap p; p.set("A", "1"); auto c = fx.g().create_gcode_command("X", "X A=1", p);
  CHECK(!c.need_ack()); CHECK(!c.ack()); c.respond_info("hi"); KC_CHECK_EQ(fx.k(), (std::vector<std::string>{"-1|// hi"})); KC_CHECK_EQ(fx.rec.gline, (int64_t)0); }   // gcode.py:233-234; probe.py:128
KC_TEST(p4run_gcode_software_version_from_start_args) { RuFixture fx(false); KC_CHECK_EQ(fx.g().runtime().host().software_version(), std::string("?")); RuFixture f2(false, "", {}, 0.0, "v1"); KC_CHECK_EQ(f2.g().runtime().host().software_version(), std::string("v1")); }   // D11: the reference prints "?"
KC_TEST(p4run_gcode_mutex_is_the_reactor_mutex) { RuFixture fx(false); Mutex& m = fx.g().get_mutex(); CHECK(&m == &fx.g().get_mutex()); CHECK(!m.test()); { Mutex::Guard gd(m); CHECK(fx.g().get_mutex().test()); } CHECK(!m.test()); }
KC_TEST(p4run_gcode_m112_is_a_shell) {   // gcode.py:320-322: cmd_M112 calls printer.invoke_shutdown, a plan 4 path (D10); the builtin keeps its row, label and when_not_ready
  RuFixture a(false); KC_CHECK_EQ(ru_what_of([&] { a.g().process_commands({"M112"}); }), std::string("GCodeDispatch.cmd_M112: plan 4"));   // before ready (the base table)
  RuFixture b(true); b.ready(); b.queue("M112\n"); KC_CHECK_EQ(ru_what_of([&] { b.io().process_data(1.0); }), std::string("GCodeDispatch.cmd_M112: plan 4"));   // a lone line: no pre-check
  CHECK(b.g().is_printer_ready()); CHECK(!b.printer->is_shutdown()); }   // the library's handler (GCodeRuntime::shutdown only) never runs
