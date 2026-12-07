// SPDX-License-Identifier: GPL-3.0-only
// ratos_homing and fastconfig (R/ratos_homing.py:13-24, R/fastconfig.py:22-35; F2c 3.1, 3.4; contract 6.4).
#include "../kctest.h"
#include "p3_testenv.h"
#include "../../../src/kc/misc/shell.h"
#include "ph/gcode_rt/registry.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

using Root = TestRoot;

// a homing object that registers G28 as the real one does (K/extras/homing.py:242-243), so that the take-over has something to take
struct FakeHoming : Module {
    explicit FakeHoming(Printer& printer) {
        printer.gcode().register_command("G28", "PrinterHoming.cmd_G28", shell_handler("PrinterHoming.cmd_G28", 4));
    }
    const char* class_label() const override { return "PrinterHoming"; }
};

ModulePtr make_fake_homing(Printer& printer, Config&) { return std::make_shared<FakeHoming>(printer); }

void add_rows(FactoryTable& f) {
    register_misc_factories(f);
    f.add({"homing", UnitStatus::Implemented, &make_fake_homing, nullptr, "Test"});
}

ModulePtr load(TestPrinter& t, Root& r, const std::string& section) {
    return t.printer->load_object(r.cfg, section, Printer::OnMissing::ReturnNull, "Printer._read_config");
}

std::string hit(const std::string& name, const std::string& by) { return "\"ev\":\"load_hit\",\"name\":\"" + name + "\",\"by\":\"" + by + "\""; }
std::string lo(const std::string& name, const std::string& module, const std::string& by) {
    return "\"ev\":\"load_object\",\"name\":\"" + name + "\",\"module\":\"" + module + "\",\"by\":\"" + by + "\"";
}
std::string gc(const std::string& op, const std::string& cmd, const std::string& owner) {
    return "\"ev\":\"gcode_cmd\",\"op\":\"" + op + "\",\"cmd\":\"" + cmd + "\",\"owner\":\"" + owner + "\"";
}
std::string eh(const std::string& event, const std::string& owner) { return "\"ev\":\"event_handler\",\"event\":\"" + event + "\",\"owner\":\"" + owner + "\""; }
std::string inv(const std::string& event, const std::string& owner) { return "\"ev\":\"invoke\",\"event\":\"" + event + "\",\"owner\":\"" + owner + "\""; }

// the rows from `from` on, each with its `{"i":N,` prefix cut off
std::vector<std::string> bare_rows(const TestPrinter& t, size_t from) {
    std::vector<std::string> out;
    const auto all = t.e_rows();
    for (size_t i = from; i < all.size(); i++) out.push_back(all[i].substr(all[i].find("\"ev\"")));
    return out;
}

// index of the first row from `from` that contains the needle, else -1
int at(const std::vector<std::string>& rows, const std::string& needle, size_t from = 0) {
    for (size_t i = from; i < rows.size(); i++)
        if (rows[i].find(needle) != std::string::npos) return static_cast<int>(i);
    return -1;
}

// the tracker entry at `i` is (section, option) with a value of the same kind and value as `v`
bool entry_is(const TestRoot& r, size_t i, const char* section, const char* option, const PyVal& v) {
    const auto& items = r.cf->tracker().items();
    return i < items.size() && items[i].first.first == section && items[i].first.second == option && items[i].second.same_as(v);
}

// "ConfigError|<text>" when loading the section throws a ConfigError, "no error" when it loads
std::string load_error(TestPrinter& t, Root& r, const std::string& section) {
    try { load(t, r, section); } catch (const ConfigError& e) { return std::string("ConfigError|") + e.what(); }
    return "no error";
}

// the index of a registry object by name, -1 when it is not there
int registry_index(TestPrinter& t, const std::string& name) {
    const auto objs = t.printer->lookup_objects();
    for (size_t i = 0; i < objs.size(); i++)
        if (objs[i].name == name) return static_cast<int>(i);
    return -1;
}

}  // namespace

KC_TEST(misc_homing_g28_takeover_rows) {   // F2c 3.1: E#74-E#78
    const char* cfg = "[ratos_homing]\nz_hop: 15\nz_hop_speed: 15\naxes: xyz\ngcode: M117 homed\n";
    TestPrinter t(cfg, add_rows);
    Root r = t.root(cfg);
    CHECK(load(t, r, "gcode_macro") != nullptr);
    const size_t m = t.e_rows().size();
    ModulePtr obj = load(t, r, "ratos_homing");
    CHECK(obj != nullptr);
    if (!obj) return;
    KC_CHECK_EQ(std::string(obj->class_label()), "RatOSHoming");
    const std::vector<std::string> rows = bare_rows(t, m);
    const std::vector<std::string> needles = {lo("ratos_homing", "ratos_homing", "Printer._read_config"), hit("gcode_macro", "RatOSHoming.__init__"),
                                              lo("homing", "homing", "RatOSHoming.__init__"), gc("register", "G28", "PrinterHoming.cmd_G28"),
                                              gc("unregister", "G28", "PrinterHoming.cmd_G28"), gc("register", "G28", "RatOSHoming.cmd_G28")};
    int prev = -1;
    for (const std::string& n : needles) {
        const int i = at(rows, n);
        if (i <= prev) printf("order broken at %s (row %d after %d)\n", n.c_str(), i, prev);
        CHECK(i > prev);
        prev = i;
    }
    KC_CHECK_EQ(rows.size(), needles.size());   // nothing else: no event handler, no timer
    // the tracker: the three reads, then the template text
    KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)4);
    CHECK(entry_is(r, 0, "ratos_homing", "z_hop", PyVal::real(15.0)));
    CHECK(entry_is(r, 1, "ratos_homing", "z_hop_speed", PyVal::real(15.0)));
    CHECK(entry_is(r, 2, "ratos_homing", "axes", PyVal::str("xyz")));
    CHECK(entry_is(r, 3, "ratos_homing", "gcode", PyVal::str("M117 homed")));
    // the registry: homing was created inside the constructor, so it sits before ratos_homing
    const int ih = registry_index(t, "homing");
    const int ir = registry_index(t, "ratos_homing");
    CHECK(ih >= 0);
    CHECK(ir >= 0);
    CHECK(ih < ir);
    // G28 now belongs to the takeover, and neither registration carries a help text
    t.printer->gcode().registry().set_ready(true);
    const ph::gc::Entry* e = t.printer->gcode().registry().find("G28");
    CHECK(e != nullptr);
    if (e) CHECK(!e->help.has_value());
}

KC_TEST(misc_homing_reads_and_errors) {   // R/ratos_homing.py:15-17
    {
        const char* cfg = "[ratos_homing]\ngcode: M117 x\n";
        TestPrinter t(cfg, add_rows);
        Root r = t.root(cfg);
        CHECK(load(t, r, "gcode_macro") != nullptr);
        CHECK(load(t, r, "ratos_homing") != nullptr);
        KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)4);
        CHECK(entry_is(r, 0, "ratos_homing", "z_hop", PyVal::real(0.0)));
        CHECK(entry_is(r, 1, "ratos_homing", "z_hop_speed", PyVal::real(15.0)));
        CHECK(entry_is(r, 2, "ratos_homing", "axes", PyVal::str("XYZ")));
        CHECK(entry_is(r, 3, "ratos_homing", "gcode", PyVal::str("M117 x")));
    }
    {
        const char* cfg = "[ratos_homing]\nz_hop_speed: 0\ngcode: M117 x\n";
        TestPrinter t(cfg, add_rows);
        Root r = t.root(cfg);
        CHECK(load(t, r, "gcode_macro") != nullptr);
        KC_CHECK_EQ(load_error(t, r, "ratos_homing"), "ConfigError|Option 'z_hop_speed' in section 'ratos_homing' must be above 0.0");
    }
}

KC_TEST(misc_homing_fastconfig_connect_handler) {   // F2c 3.4; contract 6.4: the body is empty
    const char* cfg = "[fastconfig]\n";
    TestPrinter t(cfg, add_rows);
    Root r = t.root(cfg);
    const size_t m = t.e_rows().size();
    ModulePtr obj = load(t, r, "fastconfig");
    CHECK(obj != nullptr);
    if (!obj) return;
    KC_CHECK_EQ(std::string(obj->class_label()), "ImmutablePrinterConfigStatusWrapper");
    CHECK(obj->has_get_status());
    KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)0);
    const std::vector<std::string> rows = bare_rows(t, m);
    CHECK(at(rows, lo("fastconfig", "fastconfig", "Printer._read_config")) == 0);
    CHECK(at(rows, eh("klippy:connect", "ImmutablePrinterConfigStatusWrapper._handle_connect")) == 1);
    KC_CHECK_EQ(rows.size(), (size_t)2);
    // the connect pass writes the invoke row and does not throw
    const size_t m2 = t.e_rows().size();
    t.printer->events().run_loop("klippy:connect", [] { return true; });
    const std::vector<std::string> after = bare_rows(t, m2);
    CHECK(at(after, inv("klippy:connect", "ImmutablePrinterConfigStatusWrapper._handle_connect")) >= 0);
    KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)0);
}
