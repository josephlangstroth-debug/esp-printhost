// SPDX-License-Identifier: GPL-3.0-only
// GCodeIo, the feed reader of the run phase (contract 4.4, D20; K/gcode.py:391-455; F1 2.2): the reads split on newlines and keep the unterminated tail in
// partial_input (also at EOF), the EOF read asks for the restart tail and then queues one empty line, a read nested inside a running line only queues, the
// M112 pre-check is a plan 4 shell (D10), the shutdown handler requests error_exit only while its own ready flag is set, and a read that CPython's strict
// UTF-8 decoder rejects is dropped whole while a well-formed one passes byte for byte (gcode.py:412-415). Every test queues chunks on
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

// gcode.py:412-415: `data = str(os.read(self.fd, 4096).decode())` raises UnicodeDecodeError, which is logged, and _process_data returns: the whole read is
// lost while partial_input and pending_commands keep what they held. Each sequence below is one that CPython's strict UTF-8 decoder rejects (a lone
// continuation byte, the overlong forms C0/C1 E0 80-9F F0 80-8F, the surrogates ED A0-BF, the code points above U+10FFFF F4 90+ F5-FF, a missing
// continuation byte, a sequence cut short by the next character, and a second byte just outside 80-BF after the leads E1, EC, F1 and F3, which pins
// the 80-BF range of the E1-EC and F1-F3 rows at both ends).
KC_TEST(p4run_io_invalid_utf8_read_is_dropped_whole) {
    const char* const bad[] = {"\x80", "\xbf", "\xc0\xaf", "\xc1\xbf", "\xc3\x28", "\xe0\x80\xaf", "\xe0\x9f\xbf", "\xe2\x28\xa1", "\xe2\x82", "\xed\xa0\x80",
                               "\xed\xbf\xbf", "\xf0\x80\x80\x80", "\xf0\x8f\xbf\xbf", "\xf0\x9f\x98", "\xf4\x90\x80\x80", "\xf5\x80\x80\x80", "\xf8\x88\x80\x80\x80",
                               "\xfe", "\xff", "\xe1\x7f\x80", "\xec\xc0\x80", "\xf1\x7f\x80\x80", "\xf3\xc0\x80\x80"};
    for (const char* b : bad) {
        RuFixture fx(true);
        int n = 0;
        fx.cmd("T_NOP", ru_nop(&n));
        fx.ready();
        fx.queue("T_NOP\nT_N");                                        // runs one T_NOP; "T_N" waits in partial_input
        fx.io().process_data(1.0);
        fx.queue(std::string("OP\nT_NOP ; ") + b + "\nT_NOP\n");        // one read holding the bad sequence: dropped whole
        fx.io().process_data(2.0);
        KC_CHECK_EQ(n, 1);
        KC_CHECK_EQ(fx.io().pending_count(), (size_t)0);
        fx.queue("OP\n");                                              // partial_input is still "T_N": the lines before and after the lost read join
        fx.io().process_data(3.0);
        KC_CHECK_EQ(n, 2);
        KC_CHECK_EQ(fx.k(), (std::vector<std::string>{"-1|// Klipper state: Ready", "0|ok", "1|ok"}));
    }
}

// Well-formed sequences from every row of Unicode Table 3-7 (U+007F, U+0080, U+07FF, U+0800, U+1000, U+CFFF, U+D7FF, U+E000, U+FFFF, U+10000, U+40000,
// U+FFFFF, U+10FFFF) and three everyday characters (the euro sign is E2 82 AC) decode, so the read is kept and the line reaches its handler byte for
// byte. The leads E1, EC, E2 and F1, F3 pin the E1-EC and F1-F3 branches of py_utf8_decodes: without either branch the whole read would be dropped.
KC_TEST(p4run_io_valid_utf8_passes_unchanged) {
    RuFixture fx(true);
    std::vector<std::string> seen;
    fx.cmd("T_RAW", [&seen](ph::gc::GCodeCommand& c) { seen.push_back(c.commandline()); return ph::gc::Step::done(); });
    fx.ready();
    const std::string line = std::string("T_RAW ; \x7f \xc2\x80 \xdf\xbf \xe0\xa0\x80 \xe1\x80\x80 \xec\xbf\xbf \xed\x9f\xbf \xee\x80\x80 \xef\xbf\xbf ") +
                             "\xf0\x90\x80\x80 \xf1\x80\x80\x80 \xf3\xbf\xbf\xbf \xf4\x8f\xbf\xbf W" + "\xc3\xbc" + "rfel 20" + "\xc2\xb0" + "C 5" + "\xe2\x82\xac";
    fx.queue(line + "\nT_RAW\n");
    fx.io().process_data(1.0);
    KC_CHECK_EQ(seen, (std::vector<std::string>{line, "T_RAW"}));
    KC_CHECK_EQ(fx.k(), (std::vector<std::string>{"-1|// Klipper state: Ready", "0|ok", "1|ok"}));
}
