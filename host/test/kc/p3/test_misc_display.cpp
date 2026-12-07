// SPDX-License-Identifier: GPL-3.0-only
// display_status, respond and tuning_tower (K/extras/display_status.py:10-24, respond.py:15-28, tuning_tower.py:10-23; F2c 3.10, 3.11, 7.2; contract 6.4).
#include "../kctest.h"
#include "p3_testenv.h"
#include <ph/gcode_rt/registry.h>
#include <ph/kc/errors.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/gcode_move.h>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

using Root = TestRoot;

// a GCodeMove that registers nothing (the real one is the motion track's)
struct FakeGCodeMove : GCodeMove {
    const char* class_label() const override { return kLabel; }
    MoveTransform* set_move_transform(MoveTransform*, bool) override { return nullptr; }
    void reset_last_position() override {}
};

ModulePtr make_fake_gcode_move(Printer&, Config&) { return std::make_shared<FakeGCodeMove>(); }

void add_rows(FactoryTable& f) {
    register_misc_factories(f);
    f.add({"gcode_move", UnitStatus::Implemented, &make_fake_gcode_move, nullptr, "Test"});
}

ModulePtr load(TestPrinter& t, Root& r, const std::string& section) {
    return t.printer->load_object(r.cfg, section, Printer::OnMissing::ReturnNull, "Printer._read_config");
}

std::string lo(const std::string& name, const std::string& module, const std::string& by) {
    return "\"ev\":\"load_object\",\"name\":\"" + name + "\",\"module\":\"" + module + "\",\"by\":\"" + by + "\"";
}
std::string gc(const std::string& op, const std::string& cmd, const std::string& owner) {
    return "\"ev\":\"gcode_cmd\",\"op\":\"" + op + "\",\"cmd\":\"" + cmd + "\",\"owner\":\"" + owner + "\"";
}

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

// the help text of a command once the printer is ready; "<none>" when the command has no help and "<missing>" when it is not registered
std::string help_of(TestPrinter& t, const std::string& cmd) {
    const ph::gc::Entry* e = t.printer->gcode().registry().find(cmd);
    if (!e) return "<missing>";
    return e->help ? *e->help : std::string("<none>");
}

// "ConfigError|<text>" when loading the section throws a ConfigError, "no error" when it loads
std::string load_error(const std::string& cfg_text, const std::string& section) {
    TestPrinter t(cfg_text, add_rows);
    Root r = t.root(cfg_text);
    try { load(t, r, section); } catch (const ConfigError& e) { return std::string("ConfigError|") + e.what(); }
    return "no error";
}

}  // namespace

KC_TEST(misc_display_status_commands_no_reads) {   // F2c 3.10; display_status.py:10-24
    const char* cfg = "[display_status]\n";
    TestPrinter t(cfg, add_rows);
    Root r = t.root(cfg);
    const size_t m = t.e_rows().size();
    ModulePtr obj = load(t, r, "display_status");
    CHECK(obj != nullptr);
    if (!obj) return;
    KC_CHECK_EQ(std::string(obj->class_label()), "DisplayStatus");
    CHECK(obj->has_get_status());
    const std::vector<std::string> rows = bare_rows(t, m);
    const int a = at(rows, lo("display_status", "display_status", "Printer._read_config"));
    const int b = at(rows, gc("register", "M73", "DisplayStatus.cmd_M73"));
    const int c = at(rows, gc("register", "M117", "DisplayStatus.cmd_M117"));
    const int d = at(rows, gc("register", "SET_DISPLAY_TEXT", "DisplayStatus.cmd_SET_DISPLAY_TEXT"));
    CHECK(a == 0 && b == 1 && c == 2 && d == 3);
    KC_CHECK_EQ(rows.size(), (size_t)4);
    CHECK(r.cf->tracker().items().empty());   // reads no option
    t.printer->gcode().registry().set_ready(true);
    KC_CHECK_EQ(help_of(t, "SET_DISPLAY_TEXT"), "Set or clear the display message");
    KC_CHECK_EQ(help_of(t, "M73"), "<none>");
    KC_CHECK_EQ(help_of(t, "M117"), "<none>");
}

KC_TEST(misc_display_respond_choice_key) {   // F2c 3.11; respond.py:15-28
    {
        const char* cfg = "[respond]\n";
        TestPrinter t(cfg, add_rows);
        Root r = t.root(cfg);
        ModulePtr obj = load(t, r, "respond");
        CHECK(obj != nullptr);
        if (!obj) return;
        KC_CHECK_EQ(std::string(obj->class_label()), "HostResponder");
        CHECK(!obj->has_get_status());
        // the choice KEY is recorded, then the prefix with the choice's value as its default
        KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)2);
        CHECK(entry_is(r, 0, "respond", "default_type", PyVal::str("echo")));
        CHECK(entry_is(r, 1, "respond", "default_prefix", PyVal::str("echo:")));
        // not ready yet: the base table holds both commands (when_not_ready)
        const ph::gc::CommandRegistry& reg = t.printer->gcode().registry();
        CHECK(reg.find("M118") != nullptr);
        CHECK(reg.find("RESPOND") != nullptr);
        const std::vector<std::string> rows = bare_rows(t, 0);
        CHECK(at(rows, gc("register", "M118", "HostResponder.cmd_M118")) >= 0);
        CHECK(at(rows, gc("register", "RESPOND", "HostResponder.cmd_RESPOND")) >= 0);
        t.printer->gcode().registry().set_ready(true);
        KC_CHECK_EQ(help_of(t, "RESPOND"), "Echo the message prepended with a prefix");
        KC_CHECK_EQ(help_of(t, "M118"), "<none>");
    }
    {
        const char* cfg = "[respond]\ndefault_type: command\n";
        TestPrinter t(cfg, add_rows);
        Root r = t.root(cfg);
        CHECK(load(t, r, "respond") != nullptr);
        KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)2);
        CHECK(entry_is(r, 0, "respond", "default_type", PyVal::str("command")));
        CHECK(entry_is(r, 1, "respond", "default_prefix", PyVal::str("//")));
    }
    {
        const char* cfg = "[respond]\ndefault_type: error\ndefault_prefix: >>\n";
        TestPrinter t(cfg, add_rows);
        Root r = t.root(cfg);
        CHECK(load(t, r, "respond") != nullptr);
        CHECK(entry_is(r, 0, "respond", "default_type", PyVal::str("error")));
        CHECK(entry_is(r, 1, "respond", "default_prefix", PyVal::str(">>")));
    }
    KC_CHECK_EQ(load_error("[respond]\ndefault_type: bogus\n", "respond"),
                "ConfigError|Choice 'bogus' for option 'default_type' in section 'respond' is not a valid choice");
}

KC_TEST(misc_display_tuning_tower_rows) {   // F2a 4.21; tuning_tower.py:10-23
    const char* cfg = "[tuning_tower]\n";
    TestPrinter t(cfg, add_rows);
    Root r = t.root(cfg);
    const size_t m = t.e_rows().size();
    ModulePtr obj = load(t, r, "tuning_tower");
    CHECK(obj != nullptr);
    if (!obj) return;
    KC_CHECK_EQ(std::string(obj->class_label()), "TuningTower");
    CHECK(!obj->has_get_status());
    const std::vector<std::string> rows = bare_rows(t, m);
    const int a = at(rows, lo("tuning_tower", "tuning_tower", "Printer._read_config"));
    const int b = at(rows, lo("gcode_move", "gcode_move", "TuningTower.__init__"));
    const int c = at(rows, gc("register", "TUNING_TOWER", "TuningTower.cmd_TUNING_TOWER"));
    CHECK(a == 0 && b == 1 && c == 2);
    KC_CHECK_EQ(rows.size(), (size_t)3);
    CHECK(r.cf->tracker().items().empty());
    t.printer->gcode().registry().set_ready(true);
    KC_CHECK_EQ(help_of(t, "TUNING_TOWER"), "Tool to adjust a parameter at each Z height");
}
