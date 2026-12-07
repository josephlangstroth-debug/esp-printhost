// SPDX-License-Identifier: GPL-3.0-only
// The start sequence, success path (contract 4.11 steps 1 to 4, 6 and 7; klippy.py:114-170): read_config with its early hooks, section loop, late hooks and the
// unused-option check, the connect and ready loops, config_end. A config phase takes no virtual time (contract Q2).
#include "../kctest.h"
#include "p3_testenv.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_core.h>
#include <algorithm>
#include <memory>
#include <nlohmann/json.hpp>
#include <string>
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
