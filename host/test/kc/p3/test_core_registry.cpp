// SPDX-License-Identifier: GPL-3.0-only
// ModuleRegistry (contract 4.6, klippy.py:70-113) and EventBus (contract 4.5, klippy.py:132-164, 220-223) of the core track: the add and set rules,
// the module prefix lookup, the E rows of register and send, the live handler list, the first exception ending a pass, run_loop, the invoke set.
#include "../kctest.h"
#include <ph/kc/chan_e.h>
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/module.h>
#include <ph/kc/registry.h>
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
            if (!j.contains(k)) continue;
            if (j[k].is_string()) b = j[k].get<std::string>();
            break;
        }
        out.push_back(j["ev"].get<std::string>() + "|" + a + "|" + b);
    }
    return out;
}

struct TestMod : Module {
    explicit TestMod(std::string l) : label(std::move(l)) {}
    const char* class_label() const override { return label.c_str(); }
    std::string label;
};

}  // namespace

KC_TEST(core_registry_add_set_rules) { ModuleRegistry r; auto a = std::make_shared<TestMod>("A"); r.add("gcode", a);
  KC_CHECK_EQ(what_of([&] { r.add("gcode", a); }), std::string("Printer object 'gcode' already created"));   // klippy.py:73
  r.add("mcu", nullptr); r.set("gcode", std::make_shared<TestMod>("B"));   // set replaces IN PLACE
  KC_CHECK_EQ(r.entries()[0].name, std::string("gcode")); KC_CHECK_EQ(std::string(ModuleRegistry::class_of(r.entries()[0])), std::string("B")); KC_CHECK_EQ(std::string(ModuleRegistry::class_of(r.entries()[1])), std::string("NoneType"));
  CHECK(r.contains("mcu") && r.get("mcu") == nullptr && !r.contains("nope")); r.set("late", a); KC_CHECK_EQ(r.entries().size(), (size_t)3); KC_CHECK_EQ(r.names().count("late"), (size_t)1); }
KC_TEST(core_registry_module_prefix) { ModuleRegistry r; for (const char* n : {"heater_fan a", "mcu b", "mcu", "mcuX", "mcu rpi"}) r.add(n, nullptr);   // klippy.py:81-89
  auto v = r.with_module_prefix("mcu"); KC_CHECK_EQ(v.size(), (size_t)3); KC_CHECK_EQ(v[0].name, std::string("mcu")); KC_CHECK_EQ(v[1].name, std::string("mcu b")); KC_CHECK_EQ(v[2].name, std::string("mcu rpi"));
  KC_CHECK_EQ(r.with_module_prefix("heater_fan").size(), (size_t)1); KC_CHECK_EQ(r.with_module_prefix("zz").size(), (size_t)0); }
KC_TEST(core_events_rows_and_calls) { chan::EventLog l; EventBus b(l); std::vector<std::string> t; size_t at1 = 0, at2 = 0;
  b.register_handler("klippy:mcu_identify", "A.h1", [&](const EventArgs&) { t.push_back("h1"); at1 = l.size(); }); b.register_handler("klippy:mcu_identify", "B.h2", [&](const EventArgs&) { t.push_back("h2"); at2 = l.size(); });
  b.send("klippy:mcu_identify"); KC_CHECK_EQ(evs(l.lines()), (std::vector<std::string>{"event_handler|klippy:mcu_identify|A.h1", "event_handler|klippy:mcu_identify|B.h2", "send_event|klippy:mcu_identify|", "invoke|klippy:mcu_identify|A.h1", "invoke|klippy:mcu_identify|B.h2"}));
  KC_CHECK_EQ(at1, (size_t)4); KC_CHECK_EQ(at2, (size_t)5);   // the invoke row precedes each call
  auto ln = l.lines(); KC_CHECK_EQ(ln[2], std::string("{\"i\":2,\"ev\":\"send_event\",\"event\":\"klippy:mcu_identify\",\"handlers\":[\"A.h1\",\"B.h2\"]}"));
  b.register_handler("gcode:request_restart", "C.h3", [](const EventArgs&) {}); b.send("gcode:request_restart"); KC_CHECK_EQ(l.size(), (size_t)7);   // event_handler + send_event, no invoke row
  KC_CHECK_EQ(b.count("klippy:mcu_identify"), (size_t)2); auto ow = b.owners("klippy:mcu_identify"); KC_CHECK_EQ(ow[1], std::string("B.h2")); }
KC_TEST(core_events_live_list_and_exception) { chan::EventLog l; EventBus b(l); std::vector<std::string> t;   // klippy.py:220-223: the live list, the first exception ends the pass
  struct Live { EventBus* b; std::vector<std::string>* t; int tag; int seen; } live{&b, &t, 41, 0};   // the first closure holds one pointer, so std::function keeps it inside the vector's own storage: the push_back below reallocates (two handlers, capacity two) while the closure runs
  b.register_handler("e", "A.a", [p = &live](const EventArgs&) { p->t->push_back("a"); p->b->register_handler("e", "C.c", [p](const EventArgs&) { p->t->push_back("c"); }); p->seen = p->tag; }); b.register_handler("e", "B.b", [&](const EventArgs&) { t.push_back("b"); });
  b.send("e"); KC_CHECK_EQ(t, (std::vector<std::string>{"a", "b", "c"})); KC_CHECK_EQ(live.seen, 41);   // `p` is read from the running closure after it has registered the third handler (use after free under the ASan run if send() calls the handler in place)
  chan::EventLog l2; EventBus b2(l2); int later = 0; b2.register_handler("e", "A.a", [](const EventArgs&) { throw std::runtime_error("boom"); }); b2.register_handler("e", "B.b", [&](const EventArgs&) { later++; });
  KC_CHECK_EQ(what_of([&] { b2.send("e"); }), std::string("boom")); KC_CHECK_EQ(later, 0); }
KC_TEST(core_events_run_loop_stop) { chan::EventLog l; EventBus b(l); std::vector<std::string> t; for (const char* o : {"A.a", "B.b", "C.c"}) b.register_handler("klippy:connect", o, [&t, o](const EventArgs&) { t.push_back(o); });
  b.run_loop("klippy:connect", [&] { return t.empty(); });   // klippy.py:132-135: keep_going is asked before each handler
  KC_CHECK_EQ(t, (std::vector<std::string>{"A.a"})); auto ev = evs(l.lines()); KC_CHECK_EQ(ev.back(), std::string("invoke|klippy:connect|A.a")); for (auto& s : ev) CHECK(s.rfind("send_event", 0) != 0); }   // no send_event row
KC_TEST(core_events_invoke_set) { for (const char* e : {"klippy:mcu_identify", "klippy:connect", "klippy:ready"}) CHECK(EventBus::records_invoke(e));
  for (const char* e : {"klippy:shutdown", "klippy:disconnect", "klippy:firmware_restart", "toolhead:sync_print_time", "klippy:notify_mcu_error"}) CHECK(!EventBus::records_invoke(e)); }   // D26
