// SPDX-License-Identifier: GPL-3.0-only
// P4Run, the run mode driven by the Reactor (contract 3.1 item 4, 4.3, 4.4, 4.6, Q12, D22; F1 2.2, 3.3): the program arrives as one chunk at 5.0 with EOF
// at once, the feed reads run through the Reactor, the EOF tail and its empty line, the error end without a tail, the unterminated tail that never runs, the
// fiber that a pause parks after request_exit and that finalize() unwinds without a row, the absence of pause rows in E, the twenty empty lines that a
// pause lets the nested EOF reads queue (w1), a plan 4 shell that ends the run loudly (Review Focus 2), the idempotent Reactor::finalize, the lone M112 line
// that reaches the command shell, and the UTF-8 character cut by the 4096-byte read boundary that loses both reads, as in Klipper.
#include "../kctest.h"
#include "run_testenv.h"
#include <ph/kc/clock.h>
#include <ph/kc/feed.h>
#include <ph/kc/poller.h>
#include <ph/kc/reactor.h>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace {

// the number of rows of ru_k(rows) whose text is "ok"
int ru_ok(const std::vector<std::string>& rows) {
    int n = 0;
    for (const std::string& r : ru_k(rows)) {
        const size_t bar = r.find('|');
        if (bar != std::string::npos && r.compare(bar + 1, std::string::npos, "ok") == 0) ++n;
    }
    return n;
}

}  // namespace

KC_TEST(p4run_feed_runs_through_reactor) {
    RuToolHead::log().clear();
    P4Run r("[ru_head]\n", "T_NOP\n", "k,e", ru_add_rows);
    KC_CHECK_EQ(r.run(), 0);
    KC_CHECK_EQ(r.end(), std::string("eof_restart"));
    KC_CHECK_BITS_EQ(r.virtual_end(), 5.0);
    KC_CHECK_EQ(ru_k(r.k_rows()), (std::vector<std::string>{"-1|// Klipper state: Ready", "0|ok", "1|ok", "1|// Klipper state: Disconnect"}));
    KC_CHECK_EQ(RuToolHead::log(), (std::vector<std::string>{"get_last_move_time", "dwell 0.5", "wait_moves"}));
}   // F1 8.4 (m01): ok for each line and the EOF empty line, then Disconnect with the last g

KC_TEST(p4run_feed_error_ends_without_tail) {
    RuToolHead::log().clear();
    P4Run r("[ru_head]\n", "T_BAD\nT_NOP\n", "k,e", ru_add_rows);
    r.run();
    KC_CHECK_EQ(r.end(), std::string("error_exit"));
    KC_CHECK_EQ(ru_k(r.k_rows()), (std::vector<std::string>{"-1|// Klipper state: Ready", "0|!! boom", "0|ok", "1|ok", "1|// Klipper state: Disconnect"}));
    CHECK(RuToolHead::log().empty());
}   // F1 4.4: the batch continues after the error, then no EOF tail and no empty line

KC_TEST(p4run_feed_unterminated_tail_never_runs) {
    RuToolHead::log().clear();
    P4Run r("[ru_head]\n", "T_NOP\nT_NOP", "k,e", ru_add_rows);
    r.run();
    KC_CHECK_EQ(ru_ok(r.k_rows()), 2);   // the first T_NOP and the EOF empty line
}   // F1 2.2, probe s3f1a

KC_TEST(p4run_feed_abandoned_fiber_unwinds_silently) {
    RuToolHead::log().clear();
    P4Run r("[ru_head]\n", "T_BAD\nT_PAUSE\nT_NOP\n", "s,t,k,e", ru_add_rows);   // T_BAD requests error_exit, the batch goes on, T_PAUSE parks its fiber at its first pause after request_exit
    int rc = -1;
    KC_CHECK_EQ(ru_what_of([&] { rc = r.run(); }), std::string(""));
    KC_CHECK_EQ(rc, 0);   // no exception out of run()
    KC_CHECK_EQ(r.end(), std::string("error_exit"));
    KC_CHECK_EQ(r.printer().recorders().gline, (int64_t)2);
    KC_CHECK_EQ(ru_k(r.k_rows()), (std::vector<std::string>{"-1|// Klipper state: Ready", "0|!! boom", "0|ok", "1|// Klipper state: Disconnect"}));
    const std::vector<std::string> tl = r.tape_lines();
    const std::vector<std::string> sl = r.s_lines();   // bound first: KC_CHECK_EQ binds with auto&&
    if (!tl.empty()) {   // live once the writers are merged (the HO-A checkpoint proves they write); the T0.7 stubs write nothing, Changes 24, so this branch passes without it
        int gl1 = 0;
        size_t at = tl.size();
        for (size_t k = 0; k < tl.size(); k++)
            if (tl[k].find("\"ev\":\"GLINE\",\"i\":1}") != std::string::npos) {
                gl1++;
                at = k;
            }
        KC_CHECK_EQ(gl1, 1);   // exactly one GLINE row for the abandoned line
        for (size_t k = at + 1; k < tl.size(); k++)   // after it only the epilogue's rows (this config has no MCU, so none is expected)
            CHECK(tl[k].find("\"ev\":\"DRAIN\"") != std::string::npos || tl[k].find("\"fn\":\"serialqueue_exit\"") != std::string::npos);
        for (const std::string& l : sl) CHECK(l.rfind("{\"i\":1,", 0) != 0);   // no S record for the abandoned line
        KC_CHECK_EQ(sl.size(), (size_t)1);   // T_BAD's record only: the unwind adds no S row
        std::printf("abandoned: tape rows %zu s rows %zu\n", tl.size() - 1, sl.size());
    }
}   // F7 3.3, F6 fact 10 (s3f6g): the T_PAUSE line is counted (gline 2, so Disconnect carries g = 1) but has no ok, T_NOP never starts, and the unwind of the
    // parked fiber (FiberKilled in finalize(), D22) writes no row, no S record and no event; a destructor-written ok or a loop that resumes the batch fails
    // here. The program exists only in ru_add_rows, so no kc_run job can run it (the rows are not in full_factory_table())

KC_TEST(p4run_e_has_no_pause_rows) {
    RuToolHead::log().clear();
    P4Run r("[ru_head]\n", "T_PAUSE\n", "k,e", ru_add_rows);
    r.run();
    const std::vector<std::string> e = r.e_rows();
    CHECK(!e.empty());
    for (const std::string& row : e) CHECK(!(row.find("\"ev\":\"timer\"") != std::string::npos && row.find("\"owner\":\"<anon>\"") != std::string::npos));
    KC_CHECK_EQ(r.end(), std::string("eof_restart"));
}   // Q12: the reference writes a pause as a timer register row and a timer unregister row with owner <anon> (F7 3.4, hooks.py:436-452; there is no
    // "ev":"pause" row anywhere); Reactor has no observer, so none appears here, and plan 4's observer, which writes exactly those rows, must fail this test

KC_TEST(p4run_feed_pause_queues_twenty_empty_lines) {
    RuToolHead::log().clear();
    P4Run r("[ru_head]\n", "T_PAUSE\n", "k,e", ru_add_rows);
    r.run();
    KC_CHECK_EQ(ru_ok(r.k_rows()), 22);
}   // F1 2.2 (w1): the pause lets 20 nested EOF reads queue "" (the 20th unregisters the fd), then the EOF read after the batch adds the 21st; with T_PAUSE
    // that is 22 ok rows

KC_TEST(p4run_feed_plan4_command_ends_loudly) {   // Review Focus 2 (contract 7.2, D10): the full factory table and bare1.kcfg, one program per command; each command is a plan 4 shell of plan 2 (heaters, extruder, configfile)
    RuToolHead::log().clear();
    for (const char* prog : {"M105\n", "M104 S200\n", "M109 S200\n", "SAVE_CONFIG\n"}) {
        P4Run r(kRuBare, prog);
        KC_CHECK_EQ(r.run(), 4);
        CHECK(r.end() != std::string("eof_restart"));
        const std::vector<std::string> d = r.diags();
        CHECK(!d.empty() && d.front().find(": plan 4") != std::string::npos);   // exit 4 and the site text (4.6)
        for (const std::string& row : ru_k(r.k_rows())) CHECK(row != std::string("0|ok"));   // the shell throws before gcmd.ack(): no ok for the line
    }
}

KC_TEST(p4run_reactor_finalize_idempotent) {
    ph::kc::VirtualClock clock(0.0);
    ph::kc::Feed feed(0.0, {}, ph::kc::kNever);
    ph::kc::VirtualPoller poller(clock, &feed, -1);
    ph::kc::Reactor r(clock, poller);
    bool unwound = false;
    r.register_callback([&](double) -> ph::kc::Value {
        struct D { bool* f; ~D() { *f = true; } } d{&unwound};
        r.pause(r.monotonic() + 100.0);
        return {};
    });
    r.register_callback([&](double) -> ph::kc::Value { r.end(); return {}; });
    r.run();
    CHECK(!unwound);
    r.finalize();
    CHECK(unwound);
    r.finalize();
    r.finalize();
    KC_CHECK_EQ(r.fiber_count(), (size_t)0);
}   // D22: run_scenario calls finalize() and the destructor calls it again

KC_TEST(p4run_feed_lone_m112_ends_loudly) {
    RuToolHead::log().clear();
    P4Run r(kRuBare, "M112\n");
    KC_CHECK_EQ(r.run(), 4);
    const std::vector<std::string> d = r.diags();
    KC_CHECK_EQ(d.empty() ? std::string() : d.front(), std::string("GCodeDispatch.cmd_M112: plan 4"));
    for (const std::string& row : ru_k(r.k_rows())) CHECK(row != std::string("0|ok"));   // the shell throws before gcmd.ack()
}   // gcode.py:320-322: cmd_M112 calls printer.invoke_shutdown, a plan 4 path (D10). One pending line and nothing running skip the pre-check
    // (gcode.py:432-436), so the line reaches the command itself, whose body is a shell: exit 4 with its site text (4.6)

KC_TEST(p4run_feed_utf8_cut_by_read_boundary_drops_both_reads) {
    std::string head;
    for (int i = 0; i < 682; ++i) head += "T_NOP\n";                               // 4092 bytes
    const std::string cut = head + ";ab" + "\xc3\xbc" + "\nT_NOP\n";               // 0xc3 is byte 4096 (offset 4095), 0xbc opens the second read
    const std::string whole = head + ";a" + "\xc3\xbc" + "b\nT_NOP\n";             // the same character at offsets 4094-4095, inside the first read
    {
        RuToolHead::log().clear();
        P4Run r("[ru_head]\n", cut, "k,e", ru_add_rows);
        KC_CHECK_EQ(r.run(), 0);
        KC_CHECK_EQ(r.end(), std::string("eof_restart"));
        KC_CHECK_EQ(ru_k(r.k_rows()), (std::vector<std::string>{"-1|// Klipper state: Ready", "0|ok", "0|// Klipper state: Disconnect"}));
    }
    {
        RuToolHead::log().clear();
        P4Run r("[ru_head]\n", whole, "k,e", ru_add_rows);
        KC_CHECK_EQ(r.run(), 0);
        KC_CHECK_EQ(ru_ok(r.k_rows()), 685);                                       // 682 T_NOP, the comment line, the last T_NOP, the EOF empty line
    }
}   // gcode.py:412-415. Feed::read hands out what has arrived, up to 4096 bytes, as os.read(fd, 4096) does on the reference's pipe (and on a regular
    // file), so both sides read at the same offsets. The first read ends inside the character ("unexpected end of data"), the second starts with its
    // continuation byte ("invalid start byte"): both are dropped, no line of either runs, and only the EOF empty line answers ok.
