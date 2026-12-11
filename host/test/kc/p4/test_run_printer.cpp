// SPDX-License-Identifier: GPL-3.0-only
// The run mode of Printer (contract 4.3; K/klippy.py:169-197, 224-227): with run_after_ready the connect callback no longer ends the reactor at
// config_end, run() runs the epilogue (klippy:firmware_restart when that is the result, then klippy:disconnect, in ONE try that swallows a
// std::exception and so stops the remaining handlers as the list comprehension of send_event does), whatever the end, also after a failed connect;
// an exception out of the reactor propagates without the epilogue (Changes 20, 101); end_kind() is the end that meta.json writes. The config mode
// stays plan 2's (no epilogue, result config_done). Every test runs the Reactor through Printer::run() on RuFixture with the rows of this file, except
// the last two: a construction hook that throws must not leave the chelper tape slot pointing at the caller's Recorders (Changes 125), nor the connect
// callback's timer in the caller's Reactor.
#include "../kctest.h"
#include "run_testenv.h"
#include <ph/kc/chelper.h>
#include <ph/kc/clock.h>
#include <ph/kc/errors.h>
#include <ph/kc/feed.h>
#include <ph/kc/poller.h>
#include <ph/kc/printer.h>
#include <ph/kc/reactor.h>
#include <algorithm>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

std::vector<std::string> g_log;      // what the handlers and the timer of the rows below did, in call order
std::string g_result = "exit";       // the result the Ru.tm timer requests
bool g_fr_throws = false;            // the klippy:firmware_restart handler throws std::runtime_error("f") after its entry
bool g_dc_throws = false;            // the first klippy:disconnect handler (dcA) throws std::runtime_error("x") after its entry
bool g_timer_throws = false;         // the Ru.tm timer throws std::runtime_error("zz") after its entry, before it requests the exit

void reset_globals() {
    g_log.clear();
    g_result = "exit";
    g_fr_throws = false;
    g_dc_throws = false;
    g_timer_throws = false;
}

bool contains(const std::vector<std::string>& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); }

struct RuUnit : ph::kc::Module {
    const char* class_label() const override { return "RuUnit"; }
};

// [ru_boot]: fr on klippy:firmware_restart, dcA then dcB on klippy:disconnect, and a klippy:ready handler that arms the Ru.tm timer at once; the timer
// logs, may throw, and requests the exit with g_result. Only a reactor that keeps running after config_end fires it.
ph::kc::ModulePtr make_boot(ph::kc::Printer& p, ph::kc::Config&) {
    p.register_event_handler("klippy:firmware_restart", "Ru.fr", [](const ph::kc::EventArgs&) {
        g_log.push_back("fr");
        if (g_fr_throws) throw std::runtime_error("f");
    });
    p.register_event_handler("klippy:disconnect", "Ru.dcA", [](const ph::kc::EventArgs&) {
        g_log.push_back("dcA");
        if (g_dc_throws) throw std::runtime_error("x");
    });
    p.register_event_handler("klippy:disconnect", "Ru.dcB", [](const ph::kc::EventArgs&) { g_log.push_back("dcB"); });
    ph::kc::Printer* pp = &p;
    p.register_event_handler("klippy:ready", "Ru.ready", [pp](const ph::kc::EventArgs&) {
        pp->register_timer("Ru.tm", [pp](double) -> double {
            g_log.push_back("timer");
            if (g_timer_throws) throw std::runtime_error("zz");
            pp->request_exit(g_result);
            return ph::kc::kNever;
        }, ph::kc::kNow);
    });
    return std::make_shared<RuUnit>();
}

// [ru_cfgerr]: a klippy:disconnect handler that logs dc, then a ConfigError, so that the connect fails (error_exit)
ph::kc::ModulePtr make_cfgerr(ph::kc::Printer& p, ph::kc::Config&) {
    p.register_event_handler("klippy:disconnect", "Ru.dc", [](const ph::kc::EventArgs&) { g_log.push_back("dc"); });
    throw ph::kc::ConfigError("bad");
}

// [ru_head]: a RuToolHead as toolhead
ph::kc::ModulePtr make_head(ph::kc::Printer& p, ph::kc::Config&) {
    p.add_object("toolhead", std::make_shared<RuToolHead>(p), "Ru.head");
    return std::make_shared<RuUnit>();
}

void rows(ph::kc::FactoryTable& t) {
    t.add({"ru_boot", ph::kc::UnitStatus::Implemented, make_boot, nullptr, "RuBoot"});
    t.add({"ru_cfgerr", ph::kc::UnitStatus::Implemented, make_cfgerr, nullptr, "RuCfgErr"});
    t.add({"ru_head", ph::kc::UnitStatus::Implemented, make_head, nullptr, "RuHead"});
}

ph::kc::chan::TapeLog* g_hook_slot = nullptr;   // the tape slot that throwing_hook saw

// a construction hook after gcode's: notes the slot, then throws std::runtime_error("hook")
void throwing_hook(ph::kc::Printer&) {
    g_hook_slot = ph::kc::chelper::tape_log();
    throw std::runtime_error("hook");
}

}  // namespace

KC_TEST(p4run_printer_run_mode_continues_past_config_end) {
    reset_globals();
    g_result = "exit";
    RuFixture fx(true, "[ru_boot]\n", rows);
    fx.poller.set_limit(60.0);
    const int rc = fx.printer->run();
    KC_CHECK_EQ(rc, 0);
    CHECK(fx.printer->config_done());
    KC_CHECK_EQ(g_log, (std::vector<std::string>{"timer", "dcA", "dcB"}));   // only a reactor that kept running after config_end fires the timer
    KC_CHECK_EQ(fx.printer->end_kind(), std::string("eof_restart"));
}

KC_TEST(p4run_printer_epilogue_order) {
    reset_globals();
    g_result = "firmware_restart";
    RuFixture fx(true, "[ru_boot]\n", rows);
    fx.poller.set_limit(60.0);
    const int rc = fx.printer->run();
    KC_CHECK_EQ(rc, 0);
    KC_CHECK_EQ(g_log, (std::vector<std::string>{"timer", "fr", "dcA", "dcB"}));   // klippy.py:191-196
    KC_CHECK_EQ(fx.printer->end_kind(), std::string("firmware_restart"));
}

KC_TEST(p4run_printer_epilogue_swallows_and_stops) {
    reset_globals();
    g_result = "exit";
    g_dc_throws = true;
    {
        RuFixture fx(true, "[ru_boot]\n", rows);
        fx.poller.set_limit(60.0);
        const int rc = fx.printer->run();
        KC_CHECK_EQ(rc, 0);
        KC_CHECK_EQ(g_log, (std::vector<std::string>{"timer", "dcA"}));   // the list comprehension stops at the first throwing handler
    }
    g_log.clear();
    g_dc_throws = false;
    g_result = "firmware_restart";
    g_fr_throws = true;
    {
        RuFixture fx(true, "[ru_boot]\n", rows);
        fx.poller.set_limit(60.0);
        const int rc = fx.printer->run();
        KC_CHECK_EQ(rc, 0);
        KC_CHECK_EQ(g_log, (std::vector<std::string>{"timer", "fr"}));   // one try: disconnect is not sent after a throwing firmware_restart
    }
}

KC_TEST(p4run_printer_epilogue_runs_after_failed_connect) {
    reset_globals();
    RuFixture fx(true, "[ru_cfgerr]\n", rows);
    fx.poller.set_limit(60.0);
    const int rc = fx.printer->run();
    KC_CHECK_EQ(rc, 4);
    KC_CHECK_EQ(fx.printer->run_result(), std::string("error_exit"));
    KC_CHECK_EQ(fx.printer->end_kind(), std::string("error_exit"));
    CHECK(contains(g_log, "dc"));   // contract 4.3: whatever the end
}

KC_TEST(p4run_printer_exception_propagates_without_epilogue) {
    reset_globals();
    g_timer_throws = true;
    RuFixture fx(true, "[ru_boot]\n", rows);
    fx.poller.set_limit(60.0);
    KC_CHECK_EQ(ru_what_of([&] { fx.printer->run(); }), std::string("zz"));
    CHECK(contains(g_log, "timer"));
    CHECK(!contains(g_log, "dcA"));   // Changes 20 and 101: the second reactor.run() of klippy.py:177-186 is not modelled, and no epilogue runs
}

KC_TEST(p4run_printer_config_mode_has_no_epilogue) {
    reset_globals();
    RuFixture fx(false, "[ru_boot]\n", rows);
    fx.poller.set_limit(60.0);
    KC_CHECK_EQ(fx.printer->run(), 0);
    KC_CHECK_EQ(fx.printer->run_result(), std::string("config_done"));
    CHECK(!contains(g_log, "dcA"));   // plan 2 behaviour (G4)
}

KC_TEST(p4run_printer_hook_throw_clears_tape_slot) {
    ph::kc::chelper::set_tape_log(nullptr);
    g_hook_slot = nullptr;
    TestHostEnv env;
    ph::kc::VirtualClock clock{0.0};
    ph::kc::Feed feed{0.0, {}, ph::kc::kNever};
    ph::kc::VirtualPoller poller{clock, &feed, 7};
    ph::kc::Reactor reactor{clock, poller};
    ph::kc::Recorders rec;
    rec.tape.begin("p4run", "d", [&clock] { return clock.monotonic(); });
    ph::kc::FactoryTable table;
    ph::kc::register_core_factories(table);
    table.add_construction_hook("ru_throw", 30, throwing_hook);
    auto loaded = load_text(env, "");
    const std::string what = ru_what_of([&] { ph::kc::Printer p(reactor, env, table, rec, ph::kc::StartArgs(), loaded); });
    ph::kc::chan::TapeLog* const left = ph::kc::chelper::tape_log();
    ph::kc::chelper::set_tape_log(nullptr);   // keeps the later tests of this process off a dangling slot while this test is red
    reactor.finalize();
    KC_CHECK_EQ(what, std::string("hook"));
    CHECK(g_hook_slot == &rec.tape);          // installed before the hooks run, and still while they run
    CHECK(left == nullptr);                   // ~Printer never runs for a constructor that throws: the constructor itself must clear the slot
}   // final review (printer.cpp:48): a slot left pointing at a Recorders that the caller destroys is a use after free in the next facade call of the
    // process (the next test of kc_p4_tests, a later run of a long-lived host)

KC_TEST(p4run_printer_hook_throw_unregisters_connect_timer) {
    TestHostEnv env;
    ph::kc::VirtualClock clock{0.0};
    ph::kc::Feed feed{0.0, {}, ph::kc::kNever};
    ph::kc::VirtualPoller poller{clock, &feed, 7};
    ph::kc::Reactor reactor{clock, poller};
    const ph::kc::TimerPtr mine = reactor.register_timer([](double) { return ph::kc::kNever; });   // the caller's own timer, which must stay
    ph::kc::Recorders rec;
    ph::kc::FactoryTable table;
    ph::kc::register_core_factories(table);
    table.add_construction_hook("ru_throw", 30, throwing_hook);
    auto loaded = load_text(env, "");
    const std::string what = ru_what_of([&] { ph::kc::Printer p(reactor, env, table, rec, ph::kc::StartArgs(), loaded); });
    std::vector<ph::kc::TimerPtr> left;
    reactor.for_each_timer([&left](const ph::kc::TimerPtr& t, bool) { left.push_back(t); });
    reactor.finalize();
    KC_CHECK_EQ(what, std::string("hook"));
    KC_CHECK_EQ(left.size(), (size_t)1);      // no timer of the Printer is left: its connect callback (klippy.py:32) captured the dead Printer and rec_
    CHECK(!left.empty() && left.front() == mine);
}   // final review residual (printer.cpp:57): a later run() of the caller's Reactor would fire that callback into the destroyed Printer (use after free)
