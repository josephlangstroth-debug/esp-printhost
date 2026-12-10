// SPDX-License-Identifier: GPL-3.0-only
// GCodeIo, the feed reader of the run phase (contract 4.4, D20; K/gcode.py:391-455; F1 2.2): the reads split on newlines and keep the unterminated tail in
// partial_input (also at EOF), the EOF read asks for the restart tail and then queues one empty line, a read nested inside a running line only queues, the
// M112 pre-check is a plan 4 shell (D10) and the shutdown handler requests error_exit only while its own ready flag is set. Every test queues chunks on
// RuFixture(true), sends klippy:ready and calls process_data itself: the reads, not the Reactor, drive these tests (the Reactor-driven run is RU.9).
#include "../kctest.h"
#include "run_testenv.h"
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/step.h"
#include <cstddef>
#include <string>
#include <vector>

namespace {

// the number of K rows (in the <g>|<text> form of ru_k) whose text is "ok"
int count_ok(const std::vector<std::string>& rows) {
    int n = 0;
    for (const std::string& r : rows) {
        const size_t bar = r.find('|');
        if (bar != std::string::npos && r.compare(bar + 1, std::string::npos, "ok") == 0) ++n;
    }
    return n;
}

}  // namespace

KC_TEST(p4run_io_partial_tail_never_runs) { RuFixture fx(true); int n = 0; fx.cmd("T_NOP", ru_nop(&n)); fx.ready(); fx.queue("T_NOP\nT_NO"); fx.io().process_data(1.0); KC_CHECK_EQ(n, 1); CHECK(!fx.io().is_processing_data()); KC_CHECK_EQ(fx.io().pending_count(), (size_t)0);
  fx.io().process_data(2.0); /* EOF */ KC_CHECK_EQ(fx.k(), (std::vector<std::string>{"-1|// Klipper state: Ready", "0|ok", "1|ok"})); KC_CHECK_EQ(n, 1); }   // F1 2.2: the unterminated tail stays in partial_input, also at EOF; the 1|ok is the EOF empty line
KC_TEST(p4run_io_eof_tail_then_empty_line) { RuFixture fx(true); int n = 0; fx.cmd("T_NOP", ru_nop(&n)); fx.ready(); fx.queue("T_NOP\n"); fx.io().process_data(1.0); fx.io().process_data(2.0);   // the second read is the EOF (the queue is empty)
  KC_CHECK_EQ(RuToolHead::log(), (std::vector<std::string>{"get_last_move_time", "dwell 0.5", "wait_moves"})); KC_CHECK_EQ(fx.printer->run_result(), std::string("exit")); KC_CHECK_EQ(fx.head->k_at_wait, (size_t)2);
  KC_CHECK_EQ(fx.k(), (std::vector<std::string>{"-1|// Klipper state: Ready", "0|ok", "1|ok"})); KC_CHECK_EQ(n, 1); }   // the tail runs BEFORE the trailing empty line (F1 2.2): at wait_moves the K rows are Ready and the first ok
KC_TEST(p4run_io_lines_split_across_reads) { RuFixture fx(true); int n = 0; fx.cmd("T_NOP", ru_nop(&n)); fx.ready(); fx.queue("T_NO"); fx.queue("P\nT_NOP\n");
  fx.io().process_data(1.0); KC_CHECK_EQ(n, 0); KC_CHECK_EQ(fx.io().pending_count(), (size_t)0);   // "T_NO" has no newline: it waits in partial_input
  fx.io().process_data(2.0); KC_CHECK_EQ(n, 2); KC_CHECK_EQ(fx.k(), (std::vector<std::string>{"-1|// Klipper state: Ready", "0|ok", "1|ok"})); }   // the second read completes "T_NOP" and adds one more line
KC_TEST(p4run_io_nested_read_only_queues) { RuFixture fx(true); int n = 0; size_t seen_pending = 0; bool seen_processing = false; fx.cmd("T_NOP", ru_nop(&n));
  fx.cmd("T_NEST", [&](ph::gc::GCodeCommand&) { fx.queue("T_NOP\n"); fx.io().process_data(2.0); seen_pending = fx.io().pending_count(); seen_processing = fx.io().is_processing_data(); return ph::gc::Step::done(); });
  fx.ready(); fx.queue("T_NEST\n"); fx.io().process_data(1.0); KC_CHECK_EQ(seen_pending, (size_t)1); CHECK(seen_processing); KC_CHECK_EQ(n, 1);
  KC_CHECK_EQ(fx.k(), (std::vector<std::string>{"-1|// Klipper state: Ready", "0|ok", "1|ok"})); }   // the nested line runs after the outer line's ok (a second iteration of the while loop)
KC_TEST(p4run_io_nested_eof_queues_empty_lines) { RuFixture fx(true); size_t seen_pending = 0; size_t seen_log_size = 99;
  fx.cmd("T_NEST3", [&](ph::gc::GCodeCommand&) { for (int r = 0; r < 3; ++r) fx.io().process_data(2.0); seen_pending = fx.io().pending_count(); seen_log_size = RuToolHead::log().size(); return ph::gc::Step::done(); });   // the queue is empty: three EOF reads
  fx.ready(); fx.queue("T_NEST3\n"); fx.io().process_data(1.0); KC_CHECK_EQ(seen_pending, (size_t)3); CHECK(seen_log_size == 0);   // no restart tail while a line runs
  KC_CHECK_EQ(count_ok(fx.k()), 4); KC_CHECK_EQ(fx.printer->run_result(), std::string("")); }   // F1 2.2: a nested EOF read appends one "" and does not restart; each empty line is a counted line with an ok
KC_TEST(p4run_io_m112_precheck_is_a_shell) { RuFixture a(true); int n = 0; a.cmd("T_NOP", ru_nop(&n)); a.ready(); a.queue("T_NOP\nM112\nT_NOP\n"); KC_CHECK_EQ(ru_what_of([&] { a.io().process_data(1.0); }), std::string("GCodeIO._process_data: M112 pre-check: plan 4")); KC_CHECK_EQ(n, 0);
  RuFixture b(true); b.ready(); b.queue("N7 m112\nT_NOP\n"); KC_CHECK_EQ(ru_what_of([&] { b.io().process_data(1.0); }), std::string("GCodeIO._process_data: M112 pre-check: plan 4")); }   // D10; regex of contract 4.4
KC_TEST(p4run_io_shutdown_requests_error_exit) { RuFixture a(true); a.printer->send_event("klippy:shutdown"); KC_CHECK_EQ(a.printer->run_result(), std::string("")); RuFixture b(true); b.ready(); b.printer->send_event("klippy:shutdown"); KC_CHECK_EQ(b.printer->run_result(), std::string("error_exit")); }   // gcode.py:402-408: only when its own ready flag is set
