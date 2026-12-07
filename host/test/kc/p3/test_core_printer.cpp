// SPDX-License-Identifier: GPL-3.0-only
// Printer (contract 4.11, klippy.py:28-227): the construction rows, the registry rules, load_object and its row, the timer and callback rows, the state
// text and shutdown, and the per-MCU sinks of Recorders.
#include "../kctest.h"
#include "p3_testenv.h"
#include <ph/kc/errors.h>
#include <exception>
#include <functional>
#include <memory>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace ph::kc;

namespace {

// the what() of the std::exception that f throws, "" when none
std::string what_of(const std::function<void()>& f) {
    try { f(); } catch (const std::exception& e) { return e.what(); }
    return std::string();
}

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
struct TestMod : Module {
    explicit TestMod(const char* l) : label(l) {}
    const char* class_label() const override { return label; }
    const char* label;
};
std::vector<std::string> g_dtor_log;   // the names of the Logged objects in the order they died
struct Logged : Module {               // logs its name when it dies: the teardown order of the registry (early review EF4)
    explicit Logged(std::string n) : name(std::move(n)) {}
    ~Logged() override { g_dtor_log.push_back(name); }
    const char* class_label() const override { return "Logged"; }
    std::string name;
};
struct ForeignThrow { int v; };   // neither a kc error nor a std::exception
int g_foreign = 0;                // make_foreign throws ForeignThrow{7} for 0 and std::out_of_range("x") for 1
std::string g_prefix_seen;

ModulePtr make_a(Printer& p, Config&) {
    p.register_event_handler("klippy:connect", "UnitA.connect", [](const EventArgs&) {});
    return std::make_shared<UnitA>();
}
ModulePtr make_bad(Printer& p, Config&) {
    p.register_event_handler("klippy:connect", "Bad.connect", [](const EventArgs&) {});
    throw ConfigError("boom");
}
ModulePtr make_none(Printer&, Config&) { return nullptr; }
ModulePtr make_foreign(Printer& p, Config&) {
    p.register_event_handler("klippy:connect", "Foreign.connect", [](const EventArgs&) {});
    if (g_foreign == 0) throw ForeignThrow{7};
    throw std::out_of_range("x");
}
ModulePtr make_prefix(Printer&, Config& c) { g_prefix_seen = c.get_name(); return std::make_shared<UnitA>(); }

void rows(FactoryTable& t) {
    t.add({"unit_a", UnitStatus::Implemented, make_a, nullptr, "UnitA"});
    t.add({"unit_bad", UnitStatus::Implemented, make_bad, nullptr, "Bad"});
    t.add({"unit_none", UnitStatus::Implemented, make_none, nullptr, "None"});
    t.add({"unit_foreign", UnitStatus::Implemented, make_foreign, nullptr, "Foreign"});
    t.add({"unit_p", UnitStatus::Implemented, nullptr, make_prefix, "UnitP"});
    t.add({"unit_null", UnitStatus::Implemented, nullptr, nullptr, "UnitNull"});
}

}  // namespace

KC_TEST(core_printer_construction_rows) { TestPrinter tp(""); KC_CHECK_EQ(std::string(tp.e_rows()[0]), std::string("{\"i\":0,\"ev\":\"timer\",\"op\":\"register\",\"owner\":\"ReactorCallback.invoke\",\"wake\":{\"f\":\"0x0.0p+0\"}}"));   // klippy.py:32
  KC_CHECK_EQ(tp.printer->get_state_message().first, std::string(Printer::kMessageStartup)); KC_CHECK_EQ(tp.printer->get_state_message().second, std::string("startup")); KC_CHECK_EQ(tp.printer->run_result(), std::string()); CHECK(!tp.printer->config_done()); }
KC_TEST(core_printer_registry_rules) { TestPrinter tp("", rows); size_t n0 = tp.e_rows().size(); auto a = std::make_shared<UnitA>(); tp.printer->add_object("x", a, "S.s");
  KC_CHECK_EQ(std::string(delta(tp, n0)[0]), "{\"i\":" + std::to_string(n0) + ",\"ev\":\"add_object\",\"name\":\"x\",\"by\":\"S.s\"}");
  KC_CHECK_EQ(what_of([&] { tp.printer->add_object("x", a, "S.s"); }), std::string("Printer object 'x' already created")); KC_CHECK_EQ(delta(tp, n0).size(), (size_t)1);   // a failed add writes no row
  KC_CHECK_EQ(what_of([&] { tp.printer->lookup_object("y"); }), std::string("Unknown config object 'y'")); CHECK(tp.printer->lookup_object("y", nullptr) == nullptr); CHECK(tp.printer->lookup_as<UnitA>("x") == a);
  tp.printer->add_object("w", std::make_shared<TestMod>("Other"), "S.s"); KC_CHECK_EQ(what_of([&] { tp.printer->lookup_as<UnitA>("w"); }).empty(), false);   // wrong class label: KcError
  tp.printer->add_object("mcu", a, "S.s"); tp.printer->add_object("mcu b", a, "S.s"); KC_CHECK_EQ(tp.printer->lookup_objects("mcu").size(), (size_t)2); KC_CHECK_EQ(tp.printer->lookup_objects().size(), tp.printer->registry().entries().size());
  g_dtor_log.clear(); { TestPrinter t2("", rows); for (const char* n : {"d1", "d2", "d3"}) t2.printer->add_object(n, std::make_shared<Logged>(n), "S.s"); }   // ~Printer: the entries die from the last built to the first (EF4)
  KC_CHECK_EQ(g_dtor_log, (std::vector<std::string>{"d3", "d2", "d1"})); }
KC_TEST(core_printer_load_as_rows) { TestPrinter tp("", rows); size_t n0 = tp.e_rows().size();
  auto loaded = load_text(tp.env, ""); ph::cfg::AccessTracker tracker; Config cfg(*tp.printer, ph::cfg::ConfigWrapper(*loaded->config, tracker, "printer"));   // loaded before cfg: the wrapper keeps a reference to the store
  auto a = tp.printer->load_as<UnitA>(cfg, "unit_a", "TestSite.run");
  KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"load_object|unit_a|TestSite.run", "event_handler|klippy:connect|UnitA.connect"}));   // the factory's own rows follow the load_object row
  KC_CHECK_EQ(std::string(delta(tp, n0)[0]), "{\"i\":" + std::to_string(n0) + ",\"ev\":\"load_object\",\"name\":\"unit_a\",\"module\":\"unit_a\",\"by\":\"TestSite.run\"}");
  n0 = tp.e_rows().size(); CHECK(tp.printer->load_as<UnitA>(cfg, "unit_a", "TestSite.run") == a); KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"load_hit|unit_a|TestSite.run"}));
  n0 = tp.e_rows().size(); CHECK(tp.printer->lookup_as<UnitA>("unit_a") == a); KC_CHECK_EQ(delta(tp, n0).size(), (size_t)0); }   // a lookup writes no row
KC_TEST(core_printer_load_object_drops_failed_row) { TestPrinter tp("", rows); size_t n0 = tp.e_rows().size();
  auto loaded = load_text(tp.env, ""); ph::cfg::AccessTracker tracker; Config cfg(*tp.printer, ph::cfg::ConfigWrapper(*loaded->config, tracker, "printer"));
  KC_CHECK_EQ(what_of([&] { tp.printer->load_object(cfg, "unit_bad", Printer::OnMissing::Raise, "S.s"); }), std::string("boom")); KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"event_handler|klippy:connect|Bad.connect"}));   // only the load_object row is dropped; i renumbered
  CHECK(!tp.printer->registry().contains("unit_bad")); n0 = tp.e_rows().size();
  CHECK(tp.printer->load_object(cfg, "unit_none", Printer::OnMissing::Raise, "S.s") == nullptr); CHECK(tp.printer->registry().contains("unit_none")); KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"load_object|unit_none|S.s"}));   // None kept: class NoneType
  n0 = tp.e_rows().size(); CHECK(tp.printer->load_object(cfg, "nosuch", Printer::OnMissing::ReturnNull, "S.s") == nullptr); CHECK(tp.printer->load_object(cfg, "unit_null", Printer::OnMissing::ReturnNull, "S.s") == nullptr); CHECK(tp.printer->load_object(cfg, "unit_p", Printer::OnMissing::ReturnNull, "S.s") == nullptr);   // no row, a one-word section with only load_config_prefix is missing
  KC_CHECK_EQ(delta(tp, n0).size(), (size_t)0); KC_CHECK_EQ(what_of([&] { tp.printer->load_object(cfg, "nosuch", Printer::OnMissing::Raise, "S.s"); }), std::string("Unable to load module 'nosuch'"));
  KC_CHECK_EQ(delta(tp, n0).size(), (size_t)0);   // the failing Raise form leaves no row either
  tp.printer->load_object(cfg, "unit_p x", Printer::OnMissing::Raise, "S.s"); /* make_prefix saw a Config named "unit_p x" and the row says module "unit_p" */
  KC_CHECK_EQ(g_prefix_seen, std::string("unit_p x")); auto d = delta(tp, n0); KC_CHECK_EQ(d.size(), (size_t)1); KC_CHECK_EQ(d[0], "{\"i\":" + std::to_string(n0) + ",\"ev\":\"load_object\",\"name\":\"unit_p x\",\"module\":\"unit_p\",\"by\":\"S.s\"}"); }
KC_TEST(core_printer_load_object_foreign_exception) {   // review focus 4: a factory may throw something that is neither kc::Error nor a std::exception (a unit bug, a FiberKilled, std::out_of_range from .at()); the greenlet carries any Python exception, so the port must too
  TestPrinter tp("", rows); size_t n0 = tp.e_rows().size(); bool seen = false; g_foreign = 0;   // the anonymous namespace holds `struct ForeignThrow { int v; }` and `int g_foreign`; make_foreign throws ForeignThrow{7} for 0 and std::out_of_range("x") for 1
  auto loaded = load_text(tp.env, ""); ph::cfg::AccessTracker tracker; Config cfg(*tp.printer, ph::cfg::ConfigWrapper(*loaded->config, tracker, "printer"));
  try { tp.printer->load_object(cfg, "unit_foreign", Printer::OnMissing::Raise, "S.s"); } catch (const ForeignThrow& f) { seen = (f.v == 7); }   // the dynamic type arrives unchanged: not a kc error, not a wrapper
  CHECK(seen); KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"event_handler|klippy:connect|Foreign.connect"})); CHECK(!tp.printer->registry().contains("unit_foreign"));   // only the load_object row is dropped
  g_foreign = 1; KC_CHECK_EQ(what_of([&] { tp.printer->load_object(cfg, "unit_foreign", Printer::OnMissing::Raise, "S.s"); }), std::string("x")); KC_CHECK_EQ(delta(tp, n0).size(), (size_t)2);   // one more handler row, no load_object row
  n0 = tp.e_rows().size(); tp.printer->load_object(cfg, "unit_a", Printer::OnMissing::Raise, "S.s");   // still works, and the row takes the next index
  KC_CHECK_EQ(std::string(delta(tp, n0)[0]), "{\"i\":" + std::to_string(n0) + ",\"ev\":\"load_object\",\"name\":\"unit_a\",\"module\":\"unit_a\",\"by\":\"S.s\"}"); }
KC_TEST(core_printer_timer_rows) { TestPrinter tp(""); size_t n0 = tp.e_rows().size(); auto t = tp.printer->register_timer("Foo.cb", [](double) { return kNever; }, 5.0); tp.printer->update_timer(t, 2.0); tp.printer->unregister_timer(t);
  auto d = delta(tp, n0); KC_CHECK_EQ(d.size(), (size_t)3); KC_CHECK_EQ(d[0], "{\"i\":" + std::to_string(n0) + ",\"ev\":\"timer\",\"op\":\"register\",\"owner\":\"Foo.cb\",\"wake\":{\"f\":\"0x1.4000000000000p+2\"}}");
  KC_CHECK_EQ(d[1].substr(d[1].find("\"op\"")), std::string("\"op\":\"update\",\"owner\":\"Foo.cb\",\"wake\":{\"f\":\"0x1.0000000000000p+1\"}}")); KC_CHECK_EQ(d[2].substr(d[2].find("\"op\"")), std::string("\"op\":\"unregister\",\"owner\":\"Foo.cb\",\"wake\":{\"f\":\"0x1.1c37937e08000p+53\"}}")); }   // the owner the timer was registered with
KC_TEST(core_printer_callback_rows) { TestPrinter tp(""); tp.poller.set_limit(1.0); size_t n0 = tp.e_rows().size(); bool ran = false; tp.printer->register_callback([&](double) -> Value { ran = true; tp.printer->request_exit("done"); return {}; });
  KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"timer|register|ReactorCallback.invoke"})); KC_CHECK_EQ(tp.printer->run(), 0); CHECK(ran); KC_CHECK_EQ(tp.printer->run_result(), std::string("config_done"));   // the constructor's callback ran the config phase first and its request wins; ours still runs: the reactor's pass calls every due timer (reactor.py:136-163)
  KC_CHECK_EQ(evs(delta(tp, n0)), (std::vector<std::string>{"timer|register|ReactorCallback.invoke", "timer|unregister|ReactorCallback.invoke", "gcode_cmd|SAVE_CONFIG|ConfigAutoSave.cmd_SAVE_CONFIG", "add_object|pins|add_printer_objects", "send_event|klippy:mcu_identify|",
    "invoke|klippy:ready|GCodeDispatch._handle_ready", "invoke|klippy:ready|GCodeIO._handle_ready", "config_end|1|", "timer|unregister|ReactorCallback.invoke"})); }   // the rows of kc_run on an empty home (C.14) without the construction rows; ours unregisters last, in the same pass
KC_TEST(core_printer_state_and_shutdown) { TestPrinter tp(""); tp.rec.new_sink("mcu"); tp.printer->set_state(Printer::kMessageReady); KC_CHECK_EQ(tp.printer->get_state_message().second, std::string("ready")); KC_CHECK_EQ(tp.printer->run_result(), std::string());
  McuMsg m; tp.rec.mcus[0].sink->send(m); CHECK(tp.rec.mcus[0].sink->records().back().phase == 'R');   // set_state(ready) marks every sink
  size_t n0 = tp.e_rows().size(); int second = 0; tp.printer->register_event_handler("klippy:shutdown", "A.a", [](const EventArgs&) { throw std::runtime_error("x"); }); tp.printer->register_event_handler("klippy:shutdown", "B.b", [&](const EventArgs&) { second++; });
  tp.printer->invoke_shutdown("m"); tp.printer->invoke_shutdown("m2"); CHECK(tp.printer->is_shutdown()); KC_CHECK_EQ(second, 1); KC_CHECK_EQ(tp.printer->get_state_message().first, std::string("m")); KC_CHECK_EQ(tp.printer->get_state_message().second, std::string("shutdown"));
  auto d = delta(tp, n0); KC_CHECK_EQ(d[d.size() - 2], "{\"i\":" + std::to_string(n0 + d.size() - 2) + ",\"ev\":\"shutdown\",\"msg\":\"m\"}"); CHECK(d.back().find("\"event\":\"klippy:notify_mcu_shutdown\",\"handlers\":[]") != std::string::npos);
  TestPrinter t2(""); t2.printer->set_state("boom"); KC_CHECK_EQ(t2.printer->get_state_message().second, std::string("error")); t2.printer->set_state("later"); KC_CHECK_EQ(t2.printer->get_state_message().first, std::string("boom")); KC_CHECK_EQ(t2.printer->run_result(), std::string("error_exit"));
  t2.printer->request_exit("again"); KC_CHECK_EQ(t2.printer->run_result(), std::string("error_exit")); }   // klippy.py:57-62, 224-227: set once
KC_TEST(core_printer_recorders_sinks_per_mcu) { Recorders r; auto& a = r.new_sink("mcu"); auto& b = r.new_sink("rpi"); CHECK(&a != &b && r.mcus.size() == 2 && r.mcus[1].name == "rpi"); KC_CHECK_EQ(a.alloc_command_queue(), 0u); KC_CHECK_EQ(b.alloc_command_queue(), 0u); }   // D30: ordinals per sink
