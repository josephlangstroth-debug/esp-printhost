// SPDX-License-Identifier: GPL-3.0-only
// The gcode_macro module object and load_template (K/extras/gcode_macro.py:86-96; F2c 3.5; contract 4.17, 6.4 row gcode_macro).
#include "../kctest.h"
#include "p3_testenv.h"
#include <ph/kc/errors.h>
#include <ph/kc/module.h>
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
