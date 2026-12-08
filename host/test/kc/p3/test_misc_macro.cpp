// SPDX-License-Identifier: GPL-3.0-only
// The gcode_macro module object and load_template (K/extras/gcode_macro.py:86-96; F2c 3.5; contract 4.17, 6.4 row gcode_macro).
#include "../kctest.h"
#include "p3_testenv.h"
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/step.h"
#include <ph/kc/errors.h>
#include <ph/kc/module.h>
#include <ph/kc/events.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/gcode_macro.h>
#include <optional>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

using Root = TestRoot;

void add_misc(FactoryTable& f) { register_misc_factories(f); }

ModulePtr load(TestPrinter& t, Root& r, const std::string& section) {
    return t.printer->load_object(r.cfg, section, Printer::OnMissing::ReturnNull, "Printer._read_config");
}

std::string hit(const std::string& name, const std::string& by) { return "\"ev\":\"load_hit\",\"name\":\"" + name + "\",\"by\":\"" + by + "\""; }
std::string lo(const std::string& name, const std::string& module, const std::string& by) {
    return "\"ev\":\"load_object\",\"name\":\"" + name + "\",\"module\":\"" + module + "\",\"by\":\"" + by + "\"";
}

// the rows from `from` on, each with its `{"i":N,` prefix cut off
std::vector<std::string> bare_rows(const TestPrinter& t, size_t from) {
    std::vector<std::string> out;
    const auto all = t.e_rows();
    for (size_t i = from; i < all.size(); i++) out.push_back(all[i].substr(all[i].find("\"ev\"")));
    return out;
}

// the tracker entry at `i` is (section, option) with a value of the same kind and value as `v`
bool entry_is(const TestRoot& r, size_t i, const char* section, const char* option, const PyVal& v) {
    const auto& items = r.cf->tracker().items();
    return i < items.size() && items[i].first.first == section && items[i].first.second == option && items[i].second.same_as(v);
}

// what() of the ConfigError that f throws, "" when none
template <class F> std::string config_error_of(F&& f) {
    try { f(); } catch (const ConfigError& e) { return e.what(); }
    return std::string();
}


std::string gc(const std::string& op, const std::string& cmd, const std::string& owner) {
    return "\"ev\":\"gcode_cmd\",\"op\":\"" + op + "\",\"cmd\":\"" + cmd + "\",\"owner\":\"" + owner + "\"";
}
// a gcode_cmd row of any owner
std::string gcp(const std::string& op, const std::string& cmd) { return "\"ev\":\"gcode_cmd\",\"op\":\"" + op + "\",\"cmd\":\"" + cmd + "\""; }
std::string eh(const std::string& event, const std::string& owner) { return "\"ev\":\"event_handler\",\"event\":\"" + event + "\",\"owner\":\"" + owner + "\""; }
std::string inv(const std::string& event, const std::string& owner) { return "\"ev\":\"invoke\",\"event\":\"" + event + "\",\"owner\":\"" + owner + "\""; }

// index of the first row from `from` that contains the needle, else -1
int at(const std::vector<std::string>& rows, const std::string& needle, size_t from = 0) {
    for (size_t i = from; i < rows.size(); i++)
        if (rows[i].find(needle) != std::string::npos) return static_cast<int>(i);
    return -1;
}

// a base command that a rename takes over, registered the way its own module would (owner label as the Python gives it)
void base_command(TestPrinter& t, const char* name, const char* owner) {
    t.printer->gcode().register_command(name, owner, [](ph::gc::GCodeCommand&) { return ph::gc::Step::done(); }, false, std::string("base ") + name);
}

struct SlotMark : Module {
    const char* class_label() const override { return "SlotMark"; }
};

// a test-only section whose connect handler marks the slot of its own section
ModulePtr make_slotmark(Printer& p, Config&) {
    p.register_event_handler("klippy:connect", "Test.slot", [](const EventArgs&) {});
    return std::make_shared<SlotMark>();
}

void add_misc_slotmark(FactoryTable& f) {
    register_misc_factories(f);
    f.add({"slotmark", UnitStatus::Implemented, &make_slotmark, nullptr, "Test"});
}

void connect_pass(TestPrinter& t) {
    t.printer->events().run_loop("klippy:connect", [] { return true; });
}

// the options of the tracker entries of one section, in order
std::vector<std::string> section_options(const TestRoot& r, const std::string& section) {
    std::vector<std::string> out;
    for (const auto& it : r.cf->tracker().items())
        if (it.first.first == section) out.push_back(it.first.second);
    return out;
}
}  // namespace

KC_TEST(misc_macro_module_object_rows) {   // K/gcode_macro.py:86-89; F2c 3.5
    const char* cfg = "[printer]\n";
    TestPrinter t(cfg, add_misc);
    Root r = t.root(cfg);
    const size_t m = t.e_rows().size();
    ModulePtr obj = load(t, r, "gcode_macro");
    CHECK(obj != nullptr);
    if (!obj) return;
    const std::vector<std::string> rows = bare_rows(t, m);
    KC_CHECK_EQ(rows.size(), (size_t)1);   // no gcode_cmd, no event_handler
    CHECK(rows[0].find(lo("gcode_macro", "gcode_macro", "Printer._read_config")) == 0);
    KC_CHECK_EQ(std::string(obj->class_label()), "PrinterGCodeMacro");
    CHECK(!obj->has_get_status());
    // a second load is a hit and nothing else
    const size_t m2 = t.e_rows().size();
    CHECK(load(t, r, "gcode_macro") == obj);
    const std::vector<std::string> again = bare_rows(t, m2);
    KC_CHECK_EQ(again.size(), (size_t)1);
    CHECK(again[0].find(hit("gcode_macro", "Printer._read_config")) == 0);
}

KC_TEST(misc_macro_load_template_records_default_text) {   // K/gcode_macro.py:90-96: config.get(option, default) or config.get(option)
    {
        const char* cfg = "[printer]\n\n[tmpl_user]\nother: 1\n";
        TestPrinter t(cfg, add_misc);
        Root r = t.root(cfg);
        CHECK(load(t, r, "gcode_macro") != nullptr);
        auto m = t.printer->lookup_as<PrinterGCodeMacro>("gcode_macro");
        CHECK(m != nullptr);
        if (!m) return;
        Config s = r.cfg.getsection("tmpl_user");
        KC_CHECK_EQ(m->load_template(s, "gcode", std::string("M117 hi\n")), std::string("M117 hi\n"));
        KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)1);
        CHECK(entry_is(r, 0, "tmpl_user", "gcode", PyVal::str("M117 hi\n")));
    }
    {   // the file's text wins over the default
        const char* cfg = "[printer]\n\n[tmpl_user]\ngcode: M118 x\n";
        TestPrinter t(cfg, add_misc);
        Root r = t.root(cfg);
        CHECK(load(t, r, "gcode_macro") != nullptr);
        auto m = t.printer->lookup_as<PrinterGCodeMacro>("gcode_macro");
        CHECK(m != nullptr);
        if (!m) return;
        Config s = r.cfg.getsection("tmpl_user");
        KC_CHECK_EQ(m->load_template(s, "gcode", std::string("M117 hi\n")), std::string("M118 x"));
        KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)1);
        CHECK(entry_is(r, 0, "tmpl_user", "gcode", PyVal::str("M118 x")));
    }
    {   // no default and no option: the required-option text
        const char* cfg = "[printer]\n\n[tmpl_user]\nother: 1\n";
        TestPrinter t(cfg, add_misc);
        Root r = t.root(cfg);
        CHECK(load(t, r, "gcode_macro") != nullptr);
        auto m = t.printer->lookup_as<PrinterGCodeMacro>("gcode_macro");
        CHECK(m != nullptr);
        if (!m) return;
        Config s = r.cfg.getsection("tmpl_user");
        const std::string what = config_error_of([&] { m->load_template(s, "gcode"); });
        KC_CHECK_EQ(what, std::string("Option 'gcode' in section 'tmpl_user' must be specified"));
        CHECK(r.cf->tracker().items().empty());
    }
}

KC_TEST(misc_macro_load_template_compile_error_text) {   // K/gcode_macro.py:57-63
    const char* cfg = "[printer]\n\n[tmpl_user]\nother: 1\n";
    TestPrinter t(cfg, add_misc);
    Root r = t.root(cfg);
    CHECK(load(t, r, "gcode_macro") != nullptr);
    auto m = t.printer->lookup_as<PrinterGCodeMacro>("gcode_macro");
    CHECK(m != nullptr);
    if (!m) return;
    Config s = r.cfg.getsection("tmpl_user");
    const std::string prefix = "Error loading template 'tmpl_user:gcode': ";
    const std::string what = config_error_of([&] { m->load_template(s, "gcode", std::string("{% if x %}")); });
    CHECK(what.rfind(prefix, 0) == 0);
    CHECK(what.size() > prefix.size());
}

KC_TEST(misc_macro_plain_rows) {   // K/gcode_macro.py:127-160; F2c 3.5
    const char* cfg = "[printer]\n\n[gcode_macro A]\ngcode: M117 a\n\n[gcode_macro B]\ngcode: M117 b\n";
    TestPrinter t(cfg, add_misc);
    Root r = t.root(cfg);
    const size_t m = t.e_rows().size();
    ModulePtr a = load(t, r, "gcode_macro A");
    CHECK(a != nullptr);
    const std::vector<std::string> ra = bare_rows(t, m);
    KC_CHECK_EQ(ra.size(), (size_t)4);
    if (ra.size() == 4) {
        CHECK(ra[0].find(lo("gcode_macro A", "gcode_macro", "Printer._read_config")) == 0);
        CHECK(ra[1].find(lo("gcode_macro", "gcode_macro", "GCodeMacro.__init__")) == 0);
        CHECK(ra[2].find(gc("register", "A", "GCodeMacro.cmd")) == 0);
        CHECK(ra[3].find(gc("register", "SET_GCODE_VARIABLE", "<anon>")) == 0);
    }
    const size_t m2 = t.e_rows().size();
    ModulePtr b = load(t, r, "gcode_macro B");
    CHECK(b != nullptr);
    const std::vector<std::string> rb = bare_rows(t, m2);
    KC_CHECK_EQ(rb.size(), (size_t)3);   // no second SET_GCODE_VARIABLE row
    if (rb.size() == 3) {
        CHECK(rb[0].find(lo("gcode_macro B", "gcode_macro", "Printer._read_config")) == 0);
        CHECK(rb[1].find(hit("gcode_macro", "GCodeMacro.__init__")) == 0);
        CHECK(rb[2].find(gc("register", "B", "GCodeMacro.cmd")) == 0);
    }
    const auto& ents = t.printer->registry().entries();
    CHECK(ents.size() >= 3);
    if (ents.size() >= 3) {
        const size_t n = ents.size();
        KC_CHECK_EQ(ents[n - 3].name, std::string("gcode_macro"));
        KC_CHECK_EQ(ents[n - 2].name, std::string("gcode_macro A"));
        KC_CHECK_EQ(ents[n - 1].name, std::string("gcode_macro B"));
        KC_CHECK_EQ(std::string(ModuleRegistry::class_of(ents[n - 3])), std::string("PrinterGCodeMacro"));
        KC_CHECK_EQ(std::string(ModuleRegistry::class_of(ents[n - 2])), std::string("GCodeMacro"));
        KC_CHECK_EQ(std::string(ModuleRegistry::class_of(ents[n - 1])), std::string("GCodeMacro"));
        CHECK(ents[n - 2].obj->has_get_status());
        CHECK(ents[n - 1].obj->has_get_status());
    }
}

KC_TEST(misc_macro_rename_event_order) {   // contract 4.16; F2c 3.5 (the 15 renames), 7.1
    const char* cfg = "[printer]\n\n[gcode_macro M84]\nrename_existing: M84.1\ngcode: x\n\n[gcode_macro C]\ngcode: M117 c\n";
    TestPrinter t(cfg, add_misc);
    base_command(t, "M84", "PrinterStepperEnable.cmd_M18");
    Root r = t.root(cfg);
    const size_t m = t.e_rows().size();
    CHECK(load(t, r, "gcode_macro M84") != nullptr);
    const std::vector<std::string> rm = bare_rows(t, m);
    const int h = at(rm, eh("klippy:connect", "GCodeMacro.handle_connect"));
    const int sgv = at(rm, gc("register", "SET_GCODE_VARIABLE", "<anon>"));
    CHECK(h >= 0);
    CHECK(sgv >= 0);
    CHECK(h < sgv);   // Klipper registers the handler before the mux
    KC_CHECK_EQ(at(rm, "\"cmd\":\"M84\""), -1);           // nothing is registered or taken before connect
    const size_t m2 = t.e_rows().size();
    CHECK(load(t, r, "gcode_macro C") != nullptr);
    const std::vector<std::string> rc = bare_rows(t, m2);
    KC_CHECK_EQ(rc.size(), (size_t)3);   // lo, hit, and only its alias row
    if (rc.size() == 3) CHECK(rc[2].find(gc("register", "C", "GCodeMacro.cmd")) == 0);

    const size_t m3 = t.e_rows().size();
    connect_pass(t);
    const std::vector<std::string> rr = bare_rows(t, m3);
    KC_CHECK_EQ(rr.size(), (size_t)4);
    if (rr.size() == 4) {
        CHECK(rr[0].find(inv("klippy:connect", "GCodeMacro.handle_connect")) == 0);
        CHECK(rr[1].find(gc("unregister", "M84", "PrinterStepperEnable.cmd_M18")) == 0);
        CHECK(rr[2].find(gc("register", "M84.1", "PrinterStepperEnable.cmd_M18")) == 0);
        CHECK(rr[3].find(gc("register", "M84", "GCodeMacro.cmd")) == 0);
    }
    t.printer->gcode().registry().set_ready(true);
    const ph::gc::Entry* renamed = t.printer->gcode().registry().find("M84.1");
    const ph::gc::Entry* macro = t.printer->gcode().registry().find("M84");
    const ph::gc::Entry* setvar = t.printer->gcode().registry().find("SET_GCODE_VARIABLE");
    CHECK(renamed != nullptr && renamed->help.has_value());
    CHECK(macro != nullptr && macro->help.has_value());
    CHECK(setvar != nullptr && setvar->help.has_value());
    if (renamed && renamed->help) KC_CHECK_EQ(*renamed->help, std::string("Renamed builtin of 'M84'"));
    if (macro && macro->help) KC_CHECK_EQ(*macro->help, std::string("G-Code macro"));
    if (setvar && setvar->help) KC_CHECK_EQ(*setvar->help, std::string("Set the value of a G-Code macro variable"));
}

KC_TEST(misc_macro_rename_per_slot_order) {   // contract 4.16: each connect handler keeps the slot of its own section
    const char* cfg = "[printer]\n\n[gcode_macro M84]\nrename_existing: M84.1\ngcode: x\n\n[slotmark]\n\n[gcode_macro M104]\nrename_existing: M104.1\ngcode: x\n";
    TestPrinter t(cfg, add_misc_slotmark);
    base_command(t, "M84", "PrinterStepperEnable.cmd_M18");
    base_command(t, "M104", "PrinterExtruder.cmd_M104");
    Root r = t.root(cfg);
    CHECK(load(t, r, "gcode_macro M84") != nullptr);
    CHECK(load(t, r, "slotmark") != nullptr);
    CHECK(load(t, r, "gcode_macro M104") != nullptr);
    const size_t m = t.e_rows().size();
    connect_pass(t);
    const std::vector<std::string> rows = bare_rows(t, m);
    const std::string gm = inv("klippy:connect", "GCodeMacro.handle_connect");
    const int first = at(rows, gm);
    const int slot = at(rows, inv("klippy:connect", "Test.slot"));
    CHECK(first >= 0);
    CHECK(slot > first);
    const int second = slot >= 0 ? at(rows, gm, static_cast<size_t>(slot) + 1) : -1;
    CHECK(second > slot);
    KC_CHECK_EQ(at(rows, gm, second >= 0 ? static_cast<size_t>(second) + 1 : rows.size()), -1);   // exactly two macro handlers
    const int u84 = at(rows, gcp("unregister", "M84"));
    const int u104 = at(rows, gcp("unregister", "M104"));
    CHECK(u84 > first && u84 < slot);
    CHECK(u104 > slot && u104 > second);
}

KC_TEST(misc_macro_read_order_in_tracker) {   // K/gcode_macro.py:139-146; F2c 3.5: gcode, description, then the variables
    const char* cfg = "[printer]\n\n[gcode_macro RD]\nvariable_a: 1\nvariable_b: 'x'\ngcode: M117\n";
    TestPrinter t(cfg, add_misc);
    Root r = t.root(cfg);
    CHECK(load(t, r, "gcode_macro RD") != nullptr);
    const std::vector<std::string> opts = section_options(r, "gcode_macro rd");
    KC_CHECK_EQ(opts.size(), (size_t)4);   // rename_existing (absent, default None) leaves no entry
    const auto& items = r.cf->tracker().items();
    std::vector<size_t> idx;
    for (size_t i = 0; i < items.size(); i++)
        if (items[i].first.first == "gcode_macro rd") idx.push_back(i);
    if (idx.size() == 4) {
        CHECK(entry_is(r, idx[0], "gcode_macro rd", "gcode", PyVal::str("M117")));
        CHECK(entry_is(r, idx[1], "gcode_macro rd", "description", PyVal::str("G-Code macro")));
        CHECK(entry_is(r, idx[2], "gcode_macro rd", "variable_a", PyVal::str("1")));
        CHECK(entry_is(r, idx[3], "gcode_macro rd", "variable_b", PyVal::str("'x'")));
    }
}

KC_TEST(misc_macro_error_texts) {   // K/gcode_macro.py:128-132, 150-160; configfile.py
    {
        const char* cfg = "[printer]\n\n[gcode_macro a b]\ngcode: x\n";
        TestPrinter t(cfg, add_misc);
        Root r = t.root(cfg);
        KC_CHECK_EQ(config_error_of([&] { load(t, r, "gcode_macro a b"); }), std::string("Name of section 'gcode_macro a b' contains illegal whitespace"));
    }
    {
        const char* cfg = "[printer]\n\n[gcode_macro FOO]\nrename_existing: M99\ngcode: x\n";
        TestPrinter t(cfg, add_misc);
        Root r = t.root(cfg);
        KC_CHECK_EQ(config_error_of([&] { load(t, r, "gcode_macro FOO"); }), std::string("G-Code macro rename of different types ('FOO' vs 'M99')"));
    }
    {   // a rename of a base nobody registered: the connect pass throws the kc type
        const char* cfg = "[printer]\n\n[gcode_macro M84]\nrename_existing: M84.1\ngcode: x\n";
        TestPrinter t(cfg, add_misc);
        Root r = t.root(cfg);
        CHECK(load(t, r, "gcode_macro M84") != nullptr);
        KC_CHECK_EQ(config_error_of([&] { connect_pass(t); }), std::string("Existing command 'M84' not found in gcode_macro rename"));
    }
    {
        const char* cfg = "[printer]\n\n[gcode_macro e]\nvariable_x: (1\ngcode: x\n";
        TestPrinter t(cfg, add_misc);
        Root r = t.root(cfg);
        const std::string what = config_error_of([&] { load(t, r, "gcode_macro e"); });
        const std::string prefix = "Option 'variable_x' in section 'gcode_macro e' is not a valid literal: ";
        CHECK(what.rfind(prefix, 0) == 0);
        CHECK(what.size() > prefix.size());
    }
}
