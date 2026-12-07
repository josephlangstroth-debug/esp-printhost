// SPDX-License-Identifier: GPL-3.0-only
// named_offsets (R/named_offsets.py:79-140, 347-353; F2c 3.3, 7.1; contract 6.4).
#include "../kctest.h"
#include "p3_testenv.h"
#include "../../../src/kc/misc/shell.h"
#include "ph/gcode_rt/registry.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/gcode_move.h>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

using Root = TestRoot;

// the transform that a gcode_move chain already holds when named_offsets joins it
struct PrevTransform : MoveTransform {
    std::vector<double> get_position() override { return {1.0, 2.0, 3.0, 4.0}; }
    void move(const std::vector<double>&, double) override {}
};

// a GCodeMove that records the arguments of set_move_transform (the real one is the motion track's)
struct FakeGCodeMove : GCodeMove {
    const char* class_label() const override { return kLabel; }
    MoveTransform* set_move_transform(MoveTransform* transform, bool force) override {
        calls++;
        last = transform;
        last_force = force;
        return &prev;
    }
    void reset_last_position() override {}
    PrevTransform prev;
    int calls = 0;
    MoveTransform* last = nullptr;
    bool last_force = false;
};

struct FakeObject : Module {
    explicit FakeObject(const char* label) : label_(label) {}
    const char* class_label() const override { return label_; }
    const char* label_;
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
std::string eh(const std::string& event, const std::string& owner) { return "\"ev\":\"event_handler\",\"event\":\"" + event + "\",\"owner\":\"" + owner + "\""; }
std::string inv(const std::string& event, const std::string& owner) { return "\"ev\":\"invoke\",\"event\":\"" + event + "\",\"owner\":\"" + owner + "\""; }

// the rows from `from` on, each with its `{"i":N,` prefix cut off
std::vector<std::string> bare_rows(const TestPrinter& t, size_t from) {
    std::vector<std::string> out;
    const auto all = t.e_rows();
    for (size_t i = from; i < all.size(); i++) out.push_back(all[i].substr(all[i].find("\"ev\"")));
    return out;
}

// the first row from `from` that contains the needle is at its index, else -1
int at(const std::vector<std::string>& rows, const std::string& needle, size_t from = 0) {
    for (size_t i = from; i < rows.size(); i++)
        if (rows[i].find(needle) != std::string::npos) return static_cast<int>(i);
    return -1;
}

// the three commands that GCodeMove registers and named_offsets takes over, with the helps the test checks afterwards
void register_gcode_move_commands(TestPrinter& t) {
    GCodeDispatch& g = t.printer->gcode();
    g.register_command("SAVE_GCODE_STATE", "GCodeMove.cmd_SAVE_GCODE_STATE", shell_handler("GCodeMove.cmd_SAVE_GCODE_STATE", 4), false, "h1");
    g.register_command("RESTORE_GCODE_STATE", "GCodeMove.cmd_RESTORE_GCODE_STATE", shell_handler("GCodeMove.cmd_RESTORE_GCODE_STATE", 4), false, "h2");
    g.register_command("GET_POSITION", "GCodeMove.cmd_GET_POSITION", shell_handler("GCodeMove.cmd_GET_POSITION", 4), true, "h3");
}

// "ConfigError|<text>" when the connect pass throws a ConfigError, "no error" when it runs through
std::string connect_error(TestPrinter& t) {
    try { t.printer->events().run_loop("klippy:connect", [] { return true; }); }
    catch (const ConfigError& e) { return std::string("ConfigError|") + e.what(); }
    return "no error";
}

// the help of a command in the ready table, "<none>" when it has no help and "<absent>" when it is not registered
std::string ready_help(TestPrinter& t, const std::string& cmd) {
    t.printer->gcode().registry().set_ready(true);
    const ph::gc::Entry* e = t.printer->gcode().registry().find(cmd);
    t.printer->gcode().registry().set_ready(false);
    if (!e) return "<absent>";
    return e->help ? *e->help : "<none>";
}

}  // namespace

KC_TEST(misc_offsets_constructor_rows) {   // F2c 3.3: E#477-481
    const char* cfg = "[named_offsets]\n";
    TestPrinter t(cfg, add_rows);
    Root r = t.root(cfg);
    const size_t m = t.e_rows().size();
    ModulePtr obj = load(t, r, "named_offsets");
    CHECK(obj != nullptr);
    if (!obj) return;
    KC_CHECK_EQ(std::string(obj->class_label()), "NamedOffsetManager");
    CHECK(obj->has_get_status());
    KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)0);   // no option is read
    const std::vector<std::string> rows = bare_rows(t, m);
    const std::vector<std::string> needles = {lo("named_offsets", "named_offsets", "Printer._read_config"),
                                              eh("klippy:connect", "NamedOffsetManager._handle_connect"),
                                              eh("stepper_enable:motor_off", "NamedOffsetManager._handle_motor_off"),
                                              gc("register", "GET_NAMED_OFFSETS", "NamedOffsetManager.cmd_GET_NAMED_OFFSETS"),
                                              gc("register", "SET_NAMED_OFFSET", "NamedOffsetManager.cmd_SET_NAMED_OFFSET"),
                                              gc("register", "RESET_NAMED_OFFSET", "NamedOffsetManager.cmd_RESET_NAMED_OFFSET")};
    int prev = -1;
    for (const std::string& n : needles) {
        const int i = at(rows, n);
        if (i <= prev) printf("order broken at %s (row %d after %d)\n", n.c_str(), i, prev);
        CHECK(i > prev);
        prev = i;
    }
    KC_CHECK_EQ(rows.size(), needles.size());   // nothing else: no timer, no load of another object
    KC_CHECK_EQ(ready_help(t, "GET_NAMED_OFFSETS"), "Report information about named offsets");
    KC_CHECK_EQ(ready_help(t, "SET_NAMED_OFFSET"), "Set a named offset.");
    const std::string reset_help = ready_help(t, "RESET_NAMED_OFFSET");
    KC_CHECK_EQ(reset_help.size(), (size_t)136);
    CHECK(reset_help.rfind("Reset a named offset, or one or more offsets", 0) == 0);
    // the motor-off body is a shell for plan 3
    std::string what = "no error";
    try { t.printer->events().send("stepper_enable:motor_off", EventArgs{}); }
    catch (const NotPortedError& e) { what = e.what(); }
    KC_CHECK_EQ(what, "NamedOffsetManager._handle_motor_off: plan 3");
}

KC_TEST(misc_offsets_connect_takeovers) {   // F2c 3.3: E#744-749
    const char* cfg = "[named_offsets]\n";
    TestPrinter t(cfg, add_rows);
    Root r = t.root(cfg);
    register_gcode_move_commands(t);
    t.printer->registry().set("ratos", std::make_shared<FakeObject>("Ratos"));
    ModulePtr gm = load(t, r, "gcode_move");
    CHECK(gm != nullptr);
    if (!gm) return;
    FakeGCodeMove& fake = static_cast<FakeGCodeMove&>(*gm);
    CHECK(load(t, r, "named_offsets") != nullptr);
    KC_CHECK_EQ(fake.calls, 0);   // the constructor does not touch gcode_move
    const size_t m = t.e_rows().size();
    t.printer->events().run_loop("klippy:connect", [] { return true; });
    const std::vector<std::string> rows = bare_rows(t, m);
    const std::vector<std::string> needles = {inv("klippy:connect", "NamedOffsetManager._handle_connect"),
                                              gc("unregister", "SAVE_GCODE_STATE", "GCodeMove.cmd_SAVE_GCODE_STATE"),
                                              gc("register", "SAVE_GCODE_STATE", "NamedOffsetManager.cmd_SAVE_GCODE_STATE"),
                                              gc("unregister", "RESTORE_GCODE_STATE", "GCodeMove.cmd_RESTORE_GCODE_STATE"),
                                              gc("register", "RESTORE_GCODE_STATE", "NamedOffsetManager.cmd_RESTORE_GCODE_STATE"),
                                              gc("unregister", "GET_POSITION", "GCodeMove.cmd_GET_POSITION"),
                                              gc("register", "GET_POSITION", "NamedOffsetManager.cmd_GET_POSITION")};
    int prev = -1;
    for (const std::string& n : needles) {
        const int i = at(rows, n);
        if (i <= prev) printf("order broken at %s (row %d after %d)\n", n.c_str(), i, prev);
        CHECK(i > prev);
        prev = i;
    }
    KC_CHECK_EQ(rows.size(), needles.size());
    // GET_POSITION stays a base command (found while the registry is not ready) and the three keep their helps
    CHECK(t.printer->gcode().registry().find("GET_POSITION") != nullptr);
    CHECK(t.printer->gcode().registry().find("SAVE_GCODE_STATE") == nullptr);
    KC_CHECK_EQ(ready_help(t, "SAVE_GCODE_STATE"), "h1");
    KC_CHECK_EQ(ready_help(t, "RESTORE_GCODE_STATE"), "h2");
    KC_CHECK_EQ(ready_help(t, "GET_POSITION"), "h3");
    // the transform: one call with force, the object itself
    KC_CHECK_EQ(fake.calls, 1);
    CHECK(fake.last != nullptr);
    CHECK(fake.last_force);
    if (!fake.last) return;
    std::vector<double> pos;
    std::string what = "no error";
    try { pos = fake.last->get_position(); } catch (const std::exception& e) { what = e.what(); }
    KC_CHECK_EQ(what, "no error");
    KC_CHECK_EQ(pos.size(), (size_t)4);
    if (pos.size() == 4) {
        KC_CHECK_EQ(pos[0], 1.0);
        KC_CHECK_EQ(pos[1], 2.0);
        KC_CHECK_EQ(pos[2], 3.0);
        KC_CHECK_EQ(pos[3], 4.0);
    }
    what = "no error";
    try { fake.last->move({0.0, 0.0, 0.0, 0.0}, 10.0); } catch (const NotPortedError& e) { what = e.what(); }
    KC_CHECK_EQ(what, "NamedOffsetManager.move: plan 3");
}

KC_TEST(misc_offsets_connect_error_texts) {   // R/named_offsets.py:128-140
    const char* cfg = "[named_offsets]\n";
    {   // SAVE_GCODE_STATE is a base command
        TestPrinter t(cfg, add_rows);
        Root r = t.root(cfg);
        t.printer->gcode().register_command("SAVE_GCODE_STATE", "GCodeMove.cmd_SAVE_GCODE_STATE", shell_handler("x", 4), true, "h1");
        CHECK(load(t, r, "named_offsets") != nullptr);
        KC_CHECK_EQ(connect_error(t), "ConfigError|SAVE_GCODE_STATE is a base (aka 'when-not-ready') gcode handler, this is not expected. named_offsets cannot be enabled.");
    }
    {   // GET_POSITION is a ready command
        TestPrinter t(cfg, add_rows);
        Root r = t.root(cfg);
        register_gcode_move_commands(t);
        t.printer->gcode().take_command("GET_POSITION");
        t.printer->gcode().register_command("GET_POSITION", "GCodeMove.cmd_GET_POSITION", shell_handler("x", 4), false, "h3");
        CHECK(load(t, r, "named_offsets") != nullptr);
        KC_CHECK_EQ(connect_error(t), "ConfigError|GET_POSITION is not a base (aka 'when-not-ready') gcode handler, this is not expected. named_offsets cannot be enabled.");
    }
    {   // RESTORE_GCODE_STATE is missing
        TestPrinter t(cfg, add_rows);
        Root r = t.root(cfg);
        register_gcode_move_commands(t);
        t.printer->gcode().take_command("RESTORE_GCODE_STATE");
        CHECK(load(t, r, "named_offsets") != nullptr);
        KC_CHECK_EQ(connect_error(t), "ConfigError|RESTORE_GCODE_STATE command is not registered, named_offsets cannot be enabled.");
    }
    {   // no ratos (and no gcode_move either: ratos is looked up first)
        TestPrinter t(cfg, add_rows);
        Root r = t.root(cfg);
        register_gcode_move_commands(t);
        CHECK(load(t, r, "named_offsets") != nullptr);
        KC_CHECK_EQ(connect_error(t), "ConfigError|Unknown config object 'ratos'");
    }
}
