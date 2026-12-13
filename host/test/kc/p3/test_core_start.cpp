// SPDX-License-Identifier: GPL-3.0-only
// The start sequence (contract 4.11 steps 1 to 7; klippy.py:114-170): the success path (read_config with its early hooks, section loop, late hooks and the
// unused-option check, the connect and ready loops, config_end; a config phase takes no virtual time, contract Q2) and the failure branches (C.12).
#include "../kctest.h"
#include "p3_testenv.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_core.h>
#include <algorithm>
#include <functional>
#include <memory>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

using namespace ph::kc;

namespace {

// each E line reduced to <ev>|<a>|<b>: a the first present of name event cmd op msg k, b the value of owner or by (empty when absent or null)
std::vector<std::string> evs(const std::vector<std::string>& rows) {
    std::vector<std::string> out;
    for (const std::string& line : rows) {
        nlohmann::json j = nlohmann::json::parse(line);
        std::string a, b;
        for (const char* k : {"name", "event", "cmd", "op", "msg", "k"}) {
            if (!j.contains(k)) continue;
            a = j[k].is_string() ? j[k].get<std::string>() : j[k].dump();
            break;
        }
        for (const char* k : {"owner", "by"}) {
            if (!j.contains(k) || j[k].is_null()) continue;
            b = j[k].get<std::string>();
            break;
        }
        out.push_back(j["ev"].get<std::string>() + "|" + a + "|" + b);
    }
    return out;
}

// the E rows from index n0
std::vector<std::string> delta(TestPrinter& tp, size_t n0) {
    auto all = tp.e_rows();
    return std::vector<std::string>(all.begin() + static_cast<std::ptrdiff_t>(n0), all.end());
}

struct UnitA : Module {
    static constexpr const char* kLabel = "UnitA";
    const char* class_label() const override { return kLabel; }
};
struct TestObj : Module {
    const char* class_label() const override { return "TestObj"; }
};

ModulePtr make_a(Printer& p, Config& c) {
    p.register_event_handler("klippy:connect", "UnitA.connect", [](const EventArgs&) {});
    p.register_event_handler("klippy:ready", "UnitA.ready", [](const EventArgs&) {});
    c.getint("x", PyVal::integer(1));
    return std::make_shared<UnitA>();
}

void early_b(Printer& p, Config& c) {
    p.add_object("t_b", std::make_shared<TestObj>(), lbl::AddPrinterObjects);
    c.getsection("t_b").getint("v", PyVal::integer(0));
}
void early_a(Printer& p, Config& c) {
    p.add_object("t_a", std::make_shared<TestObj>(), lbl::AddPrinterObjects);
    c.getsection("t_a").getint("v", PyVal::integer(0));
}
void late_hook(Printer& p, Config& c) {   // as Klipper's late toolhead: reads options of a section no early hook or factory touched
    p.add_object("t_late", std::make_shared<TestObj>(), lbl::AddPrinterObjects);
    c.getsection("t_late_sec").getint("w", PyVal::integer(0));
}

void rows(FactoryTable& t) {
    t.add({"unit_a", UnitStatus::Implemented, make_a, nullptr, "UnitA"});
    t.add_early_hook("t_early_b", 30, early_b);
    t.add_early_hook("t_early_a", 20, early_a);
    t.add_late_hook("t_late", 10, late_hook);
}

const char* const kCfg = "[unit_a]\nx: 2\n[t_a]\nv: 1\n[t_b]\nv: 2\n[t_late_sec]\nw: 1\n";


// ---- the failure branches (C.12) ----

std::function<void()> g_throw;
std::vector<Value> g_err;   // the values of the last klippy:notify_mcu_error
int g_calls = 0;
int g_rc = -1;              // the return value of the last run()
const std::string R = Printer::kMessageRestart;

struct TestMod : Module {
    const char* class_label() const override { return "TestMod"; }
};

ModulePtr make_f(Printer&, Config& c) { c.getint("v", PyVal::integer(0)); g_throw(); return std::make_shared<TestMod>(); }
ModulePtr make_c(Printer& p, Config&) {
    p.register_event_handler("klippy:connect", "T.conn", [](const EventArgs&) { g_throw(); });
    p.register_event_handler("klippy:notify_mcu_error", "T.err", [](const EventArgs& a) { g_err = a.values; });
    return std::make_shared<TestMod>();
}
ModulePtr make_r(Printer& p, Config&) {
    p.register_event_handler("klippy:ready", "T.rdy", [](const EventArgs&) { g_throw(); });
    return std::make_shared<TestMod>();
}
ModulePtr make_h(Printer& p, Config&) {
    Printer* pp = &p;
    p.register_event_handler("klippy:connect", "T.h1", [pp](const EventArgs&) { g_calls++; pp->set_state("halt"); });
    p.register_event_handler("klippy:connect", "T.h2", [](const EventArgs&) { g_calls++; });
    return std::make_shared<TestMod>();
}
ModulePtr make_h2(Printer& p, Config&) {
    Printer* pp = &p;
    p.register_event_handler("klippy:ready", "T.r1", [pp](const EventArgs&) { g_calls++; pp->set_state("halt2"); });
    p.register_event_handler("klippy:ready", "T.r2", [](const EventArgs&) { g_calls++; });
    return std::make_shared<TestMod>();
}

void fail_rows(FactoryTable& t) {
    t.add({"unit_f", UnitStatus::Implemented, make_f, nullptr, "UnitF"});
    t.add({"unit_c", UnitStatus::Implemented, make_c, nullptr, "UnitC"});
    t.add({"unit_r", UnitStatus::Implemented, make_r, nullptr, "UnitR"});
    t.add({"unit_h", UnitStatus::Implemented, make_h, nullptr, "UnitH"});
    t.add({"unit_h2", UnitStatus::Implemented, make_h2, nullptr, "UnitH2"});
}

// one run() over the text with the thrower installed; a stuck run throws "virtual time limit" instead of spinning
std::unique_ptr<TestPrinter> run_case(const std::string& text, std::function<void()> thrower) {
    g_throw = std::move(thrower);
    g_err.clear();
    auto tp = std::make_unique<TestPrinter>(text, fail_rows);
    tp->poller.set_limit(1.0);
    g_rc = tp->printer->run();
    return tp;
}

// the run stopped in the given state: exit 4, error_exit, no config_end row
void halted(TestPrinter& tp, const std::string& state, const std::string& category) {
    KC_CHECK_EQ(g_rc, 4);
    KC_CHECK_EQ(tp.printer->run_result(), std::string("error_exit"));
    CHECK(!tp.printer->config_done());
    auto msg = tp.printer->get_state_message();
    KC_CHECK_EQ(msg.first, state);
    KC_CHECK_EQ(msg.second, category);
    for (const std::string& s : evs(tp.e_rows())) CHECK(s.rfind("config_end|", 0) != 0);
}

// ---- the error end with the real error_mcu (early review EF2): its two notify handlers are shells of plan 4 and throw NotPortedError; the Printer drops it ----
ModulePtr make_cx(Printer& p, Config&) {   // a klippy:connect thrower with no notify handler of its own: the only one on the notify events is error_mcu's shell
    p.register_event_handler("klippy:connect", "T.connx", [](const EventArgs&) { g_throw(); });
    return std::make_shared<TestMod>();
}

void real_rows(FactoryTable& t) {
    register_misc_factories(t);
    t.add({"unit_cx", UnitStatus::Implemented, make_cx, nullptr, "UnitCx"});
    t.add({"unit_r", UnitStatus::Implemented, make_r, nullptr, "UnitR"});
}

std::unique_ptr<TestPrinter> run_real(const std::string& text, std::function<void()> thrower) {
    g_throw = std::move(thrower);
    auto tp = std::make_unique<TestPrinter>(text, real_rows);
    tp->poller.set_limit(1.0);
    g_rc = tp->printer->run();
    return tp;
}
}  // namespace

KC_TEST(core_start_takes_no_virtual_time) { TestPrinter tp("[unit_a]\nx: 2\n", rows); tp.poller.set_limit(1.0); KC_CHECK_EQ(tp.printer->run(), 0); KC_CHECK_BITS_EQ(tp.clock.monotonic(), 0.0); KC_CHECK_BITS_EQ(tp.reactor.monotonic(), 0.0);   // contract Q2: a config phase takes 0 virtual seconds
  CHECK(tp.printer->config_done()); KC_CHECK_EQ(tp.printer->run_result(), std::string("config_done")); KC_CHECK_EQ(tp.printer->get_state_message().second, std::string("ready")); }
KC_TEST(core_start_row_order) { TestPrinter tp(kCfg, rows); tp.poller.set_limit(1.0); size_t n0 = tp.e_rows().size(); KC_CHECK_EQ(n0, (size_t)16); KC_CHECK_EQ(tp.printer->run(), 0);   // rows 0-15 are the construction rows of C.7
  KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"timer|unregister|ReactorCallback.invoke", "gcode_cmd|SAVE_CONFIG|ConfigAutoSave.cmd_SAVE_CONFIG", "add_object|pins|add_printer_objects", "add_object|t_a|add_printer_objects", "add_object|t_b|add_printer_objects",
    "load_object|unit_a|Printer._read_config", "event_handler|klippy:connect|UnitA.connect", "event_handler|klippy:ready|UnitA.ready", "load_hit|t_a|Printer._read_config", "load_hit|t_b|Printer._read_config", "add_object|t_late|add_printer_objects",
    "send_event|klippy:mcu_identify|", "invoke|klippy:connect|UnitA.connect", "invoke|klippy:ready|GCodeDispatch._handle_ready", "invoke|klippy:ready|GCodeIO._handle_ready", "invoke|klippy:ready|UnitA.ready", "config_end|1|"}));   // K rows so far: the one ready line
  KC_CHECK_EQ(std::string(tp.e_rows().back()), "{\"i\":" + std::to_string(tp.e_rows().size() - 1) + ",\"ev\":\"config_end\",\"k\":1}"); KC_CHECK_EQ(tp.k_rows().size(), (size_t)1);
  std::vector<std::string> names; for (auto& e : tp.printer->registry().entries()) names.push_back(e.name); KC_CHECK_EQ(names, (std::vector<std::string>{"gcode", "gcode_io", "configfile", "pins", "t_a", "t_b", "unit_a", "t_late"}));   // configfile is a direct store: no add_object row
  KC_CHECK_EQ(tp.printer->configfile().settings().size(), (size_t)4); }   // x, v, v, w (the late hook's read: an early check_unused would stop at "Section 't_late_sec' is not a valid config section")
KC_TEST(core_start_hook_order_and_hits) { TestPrinter tp(kCfg, rows); tp.poller.set_limit(1.0); CHECK(tp.printer->run() == 0); auto e = evs(tp.e_rows());   // early hooks ascending by order (pins 10, t_a 20, t_b 30) before the section loop, late hooks after it
  auto at = [&](const std::string& s) { return std::find(e.begin(), e.end(), s) - e.begin(); }; for (const char* x : {"add_object|t_b|add_printer_objects", "load_object|unit_a|Printer._read_config", "add_object|t_late|add_printer_objects"}) CHECK(at(x) < (long)e.size());   // a missing row is index size(): it must not pass the order checks below
  CHECK(at("add_object|t_b|add_printer_objects") < at("load_object|unit_a|Printer._read_config")); CHECK(at("load_object|unit_a|Printer._read_config") < at("add_object|t_late|add_printer_objects")); }

// klippy.py:136-158, F1 2.5: one test per failure text; each run ends in the state text of its class
KC_TEST(core_start_failure_config_error) { auto tp = run_case("[unit_f]\n", [] { throw ConfigError("bad"); }); halted(*tp, "bad\n" + R, "error"); }   // from the section loop
KC_TEST(core_start_failure_pin_error) { auto tp = run_case("[unit_f]\n", [] { throw PinError("pe"); }); halted(*tp, "pe\n" + R, "error"); }
KC_TEST(core_start_failure_unknown_section) { auto tp = run_case("[nosuch_kind]\nq: 1\n", [] {}); halted(*tp, "Section 'nosuch_kind' is not a valid config section\n" + R, "error"); }   // no row, ReturnNull, then check_unused_options
KC_TEST(core_start_failure_std_exception) { auto tp = run_case("[unit_c]\n", [] { throw std::runtime_error("x"); }); halted(*tp, "Internal error during connect: x\n" + R, "error"); }   // from a klippy:connect handler
KC_TEST(core_start_failure_not_ported) { auto tp = run_case("[unit_c]\n", [] { throw NotPortedError("A.b", 3); }); halted(*tp, "Internal error during connect: A.b: plan 3\n" + R, "error"); }
KC_TEST(core_start_failure_command_error) { auto tp = run_case("[unit_c]\n", [] { throw CommandError("c"); }); halted(*tp, "Internal error during connect: c\n" + R, "error"); }
KC_TEST(core_start_failure_protocol_error) { auto tp = run_case("[unit_c]\n", [] { throw ProtocolError("p"); }); halted(*tp, "Protocol error", "error");
  KC_CHECK_EQ(g_err.size(), (size_t)2); KC_CHECK_EQ(std::get<std::string>(g_err[0]), std::string("Protocol error")); KC_CHECK_EQ(std::get<std::string>(g_err[1]), std::string("p"));   // values {message, what}
  auto d = evs(tp->e_rows()); CHECK(std::find(d.begin(), d.end(), "send_event|klippy:notify_mcu_error|") != d.end()); }
KC_TEST(core_start_failure_error_of_the_mcu) { auto tp = run_case("[unit_c]\n", [] { throw McuError("m"); }); halted(*tp, "MCU error during connect", "error");
  KC_CHECK_EQ(g_err.size(), (size_t)2); KC_CHECK_EQ(std::get<std::string>(g_err[0]), std::string("MCU error during connect")); KC_CHECK_EQ(std::get<std::string>(g_err[1]), std::string("m")); }
KC_TEST(core_start_ready_handler_error) { auto tp = run_case("[unit_r]\n", [] { throw std::runtime_error("r"); }); auto d = evs(tp->e_rows());   // klippy.py:165-168
  CHECK(std::find(d.begin(), d.end(), "shutdown|Internal error during ready callback: r|") != d.end()); CHECK(tp->printer->is_shutdown());
  KC_CHECK_EQ(tp->printer->get_state_message().first, std::string("Internal error during ready callback: r")); KC_CHECK_EQ(tp->printer->get_state_message().second, std::string("shutdown")); CHECK(!tp->printer->config_done()); KC_CHECK_EQ(g_rc, 4); }   // run() ran once, in run_case: invoke_shutdown requested error_exit, and a second run() would restart the idle loop
KC_TEST(core_start_failure_connect_real_notify_handlers) {   // ProtocolError and McuError at connect with the real error_mcu loaded: its notify handler throws, the run still ends in exit 4 with the state text
  struct Case { std::function<void()> thrower; const char* state; };
  const Case cases[] = {{[] { throw ProtocolError("p"); }, "Protocol error"}, {[] { throw McuError("m"); }, "MCU error during connect"}};
  for (const Case& c : cases) {
    auto tp = run_real("[error_mcu]\n[unit_cx]\n", c.thrower); halted(*tp, c.state, "error");
    auto d = evs(tp->e_rows()); CHECK(std::find(d.begin(), d.end(), "send_event|klippy:notify_mcu_error|") != d.end()); } }   // the send happened (its only handler is the shell that threw)
KC_TEST(core_start_ready_handler_error_real_notify_handlers) { auto tp = run_real("[error_mcu]\n[unit_r]\n", [] { throw std::runtime_error("r"); });   // klippy.py:165-168 with the real error_mcu: invoke_shutdown drops the shell's NotPortedError
  auto d = evs(tp->e_rows()); CHECK(std::find(d.begin(), d.end(), "shutdown|Internal error during ready callback: r|") != d.end()); CHECK(std::find(d.begin(), d.end(), "send_event|klippy:notify_mcu_shutdown|") != d.end());
  CHECK(tp->printer->is_shutdown()); KC_CHECK_EQ(tp->printer->get_state_message().first, std::string("Internal error during ready callback: r")); KC_CHECK_EQ(tp->printer->get_state_message().second, std::string("shutdown"));
  CHECK(!tp->printer->config_done()); KC_CHECK_EQ(g_rc, 4); KC_CHECK_EQ(tp->printer->run_result(), std::string("error_exit")); }
KC_TEST(core_start_stops_when_state_changes) { g_calls = 0; auto tp = run_case("[unit_h]\n", [] {});   // klippy.py:132-135: unit_h registers two klippy:connect handlers, T.h1 calls printer.set_state("halt") and counts, T.h2 only counts
  KC_CHECK_EQ(g_calls, 1); for (auto& s : evs(tp->e_rows())) CHECK(s != "invoke|klippy:connect|T.h2"); halted(*tp, "halt", "error");
  g_calls = 0; auto t2 = run_case("[unit_h2]\n", [] {}); KC_CHECK_EQ(g_calls, 1); halted(*t2, "halt2", "error"); }   // unit_h2: the same pair on klippy:ready (T.r1 sets "halt2"); the loop stops and no config_end row exists
