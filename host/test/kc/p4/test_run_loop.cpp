// SPDX-License-Identifier: GPL-3.0-only
// The kc-owned dispatch loop of contract 4.4 (D20, D21; gcode.py:191-234, 244-251, 272-305): one counted line per source line (cost, GLINE, S record),
// the ok after every top-level line, the error routing of handle_command_error and respond_error, the Malformed line that is not counted, nested scripts
// without acks, the copied Handler, the mutex of run_script and the unknown-command ladder of cmd_default with the M106 clause of file input.
#include "../kctest.h"
#include "run_testenv.h"
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/step.h"
#include <ph/kc/reactor.h>
#include <cstdint>
#include <string>
#include <vector>

KC_TEST(p4run_loop_counts_lines_and_acks) { RuFixture fx(false); int n = 0; fx.cmd("T_NOP", ru_nop(&n)); fx.ready();
  fx.g().process_commands({"T_NOP", "  t_nop ; c", "", "N5 T_NOP"}); KC_CHECK_EQ(n, 3); KC_CHECK_EQ(fx.rec.gline, (int64_t)4);
  KC_CHECK_EQ(fx.k(), (std::vector<std::string>{"-1|// Klipper state: Ready", "0|ok", "1|ok", "2|ok", "3|ok"})); }   // the empty line is a counted line with no handler (F6 3d)
KC_TEST(p4run_cmd_default_ladder) { RuFixture fx(false); fx.ready(); fx.g().process_commands({"M106", "M106 S255", "M107", "M104 S0", "FOO", "", "M106 S1.2.3"});   // contract 4.4 last paragraph; gcode.py:301-304 (M106 is silent in file input, but `get_float('S', 1.)` is evaluated first: a malformed S is an error)
  KC_CHECK_EQ(fx.k(), (std::vector<std::string>{"-1|// Klipper state: Ready", "0|ok", "1|ok", "2|ok", "3|ok", "4|// Unknown command:\\\"FOO\\\"", "4|ok", "5|ok", "6|!! Error on 'M106 S1.2.3': unable to parse 1.2.3", "6|ok"})); }   // ru_k keeps the JSON escapes of the K row: the quotes around FOO are \" there
KC_TEST(p4run_cmd_default_not_ready_state_text) { RuFixture fx(false); fx.g().process_commands({"FOO"});   // the startup state text is three lines: an info block, then the !! of the first line (gcode.py:244-251)
  KC_CHECK_EQ(fx.k(), (std::vector<std::string>{"0|// Printer is not ready\\n// The klippy host software is attempting to connect.  Please\\n// retry in a few moments.", "0|!! Printer is not ready", "0|ok"}));
  KC_CHECK_EQ(fx.printer->run_result(), std::string("error_exit")); }   // _respond_error requests error_exit in file input
KC_TEST(p4run_loop_extended_parse_failure_not_counted) { RuFixture fx(false); fx.cmd("T_NOP", ru_nop()); fx.ready(); fx.g().process_commands({"T_NOP", "ECHO hello", "T_NOP"});   // F6 3c: not counted, but answered
  KC_CHECK_EQ(fx.k(), (std::vector<std::string>{"-1|// Klipper state: Ready", "0|ok", "0|!! Malformed command 'ECHO hello'", "0|ok", "1|ok"})); KC_CHECK_EQ(fx.rec.gline, (int64_t)2); }
KC_TEST(p4run_loop_nested_script_no_ack_and_trailing_empty_counts) { RuFixture fx(false); fx.cmd("T_NOP", ru_nop()); fx.cmd("T_RUN", [&](ph::gc::GCodeCommand&) { fx.g().run_script_from_command("T_NOP\nT_NOP\n"); return ph::gc::Step::done(); }); fx.ready();
  fx.g().process_commands({"T_RUN"}); KC_CHECK_EQ(fx.rec.gline, (int64_t)4); KC_CHECK_EQ(fx.k(), (std::vector<std::string>{"-1|// Klipper state: Ready", "3|ok"})); }   // F1 4.1: the split ends with an empty counted line; only the outer frame acks
KC_TEST(p4run_loop_handler_may_reregister_itself) { RuFixture fx(false); fx.cmd("T_SELF", [&](ph::gc::GCodeCommand&) { auto e = fx.g().take_command("T_SELF"); fx.g().put_command("T_SELF", *e); return ph::gc::Step::done(); }); fx.ready();
  fx.g().process_commands({"T_SELF", "T_SELF"}); KC_CHECK_EQ(fx.k(), (std::vector<std::string>{"-1|// Klipper state: Ready", "0|ok", "1|ok"})); }   // the loop copies the Handler (F6 3.3); under ASan a use after free would show
KC_TEST(p4run_loop_run_script_takes_the_mutex) { RuFixture fx(false); bool held = false; fx.cmd("T_M", [&](ph::gc::GCodeCommand&) { held = fx.g().get_mutex().test(); return ph::gc::Step::done(); }); fx.ready();
  fx.g().run_script("T_M"); CHECK(held); CHECK(!fx.g().get_mutex().test()); held = false; fx.g().run_script_from_command("T_M"); CHECK(!held); }
KC_TEST(p4run_loop_cost_charged_per_counted_line) { RuFixture fx(false, "", {}, 2.0); double seen = -1; fx.cmd("T_C", [&](ph::gc::GCodeCommand&) { seen = fx.clock.monotonic(); return ph::gc::Step::done(); }); fx.ready();
  fx.g().process_commands({"T_C", ""}); KC_CHECK_BITS_EQ(seen, 0.0 + 2.0 / 1000.0); KC_CHECK_BITS_EQ(fx.clock.monotonic(), (0.0 + 2.0 / 1000.0) + 2.0 / 1000.0); }   // VTB 6: the charge comes before the handler, once per counted line
KC_TEST(p4run_loop_text_variants_one_counted_line_each) { std::vector<std::string> cmds, lines; RuFixture fx(false);   // Review Focus 1: gcode.py:191-209 (strip, cut at ';', upper-case, skip the N prefix); every source line is one counted line
  fx.cmd("T_NOP", [&](ph::gc::GCodeCommand& c) { cmds.push_back(c.command()); lines.push_back(c.commandline()); return ph::gc::Step::done(); }); fx.ready();
  fx.g().process_commands({"t_nop x=1 y=2", "N7 T_NOP *57", "  T_NOP ; trailing comment\r", "; only a comment", "   ", "\tt_nop\r", "t_nop x ; c"}); KC_CHECK_EQ(fx.rec.gline, (int64_t)6);   // T_NOP is an extended command: its parameters are `key=value` tokens (gcode.py:255-270), so the first line carries `x=1 y=2`; the checksum and the comment leave no tokens; the last line is the Malformed case
  KC_CHECK_EQ(cmds, (std::vector<std::string>{"T_NOP", "T_NOP", "T_NOP", "T_NOP"})); KC_CHECK_EQ(lines, (std::vector<std::string>{"t_nop x=1 y=2", "N7 T_NOP *57", "T_NOP ; trailing comment", "t_nop"}));   // origline = line.strip(): case and comment kept, spaces, tabs and \r gone
  KC_CHECK_EQ(fx.k(), (std::vector<std::string>{"-1|// Klipper state: Ready", "0|ok", "1|ok", "2|ok", "3|ok", "4|ok", "5|ok", "5|!! Malformed command 't_nop x ; c'", "5|ok"})); }   // the comment-only and blank lines have the command "" (cmd_default returns silently, gcode.py:290-293) and still ack; `t_nop x ; c` (a token without `=`) fails reparse_extended BEFORE begin_line: not counted (gline stays 6, so its rows carry g = 5), the text keeps the stripped original with its case and its comment (gcode.py:194-197: `origline` is only stripped, the cut at `;` is made on the parsed copy), the ok still follows (D20)
