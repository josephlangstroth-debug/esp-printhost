// SPDX-License-Identifier: GPL-3.0-only
// save_variables (K/extras/save_variables.py:10-35; F2c 3.7; contract 6.4).
#include "../kctest.h"
#include "p3_testenv.h"
#include "../../../src/kc/misc/save_variables.h"
#include "ph/cfg/vfs.h"
#include "ph/gcode_rt/registry.h"
#include <ph/kc/errors.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

using Root = TestRoot;

const char* const kCfg = "[save_variables]\nfilename: ~/printer_data/config/vars.cfg\n";

void add_rows(FactoryTable& f) { register_misc_factories(f); }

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

// "loaded" when the section loads, else "<ConfigError or KcError>|<text>" of what the constructor threw
std::string load_result(TestPrinter& t, Root& r) {
    try { load(t, r, "save_variables"); }
    catch (const ConfigError& e) { return std::string("ConfigError|") + e.what(); }
    catch (const KcError& e) { return std::string("KcError|") + e.what(); }
    return "loaded";
}

}  // namespace

KC_TEST(misc_savevars_loads_existing_file) {   // F2c 3.7 items 1-3
    TestPrinter t(kCfg, add_rows);
    t.env.put("printer_data/config/vars.cfg", "[Variables]\nalpha = 1\nbeta = 2.5\n");
    Root r = t.root(kCfg);
    const size_t m = t.e_rows().size();
    ModulePtr obj = load(t, r, "save_variables");
    CHECK(obj != nullptr);
    if (!obj) return;
    KC_CHECK_EQ(std::string(obj->class_label()), "SaveVariables");
    CHECK(obj->has_get_status());
    const auto& vars = static_cast<SaveVariables&>(*obj).variables();
    KC_CHECK_EQ(vars.size(), (size_t)2);
    if (vars.size() == 2) {
        KC_CHECK_EQ(vars[0].name, "alpha");
        KC_CHECK_EQ(vars[1].name, "beta");
    }
    KC_CHECK_EQ(r.cf->tracker().items().size(), (size_t)1);
    CHECK(entry_is(r, 0, "save_variables", "filename", PyVal::str("~/printer_data/config/vars.cfg")));
    const std::vector<std::string> rows = bare_rows(t, m);
    const int first = at(rows, lo("save_variables", "save_variables", "Printer._read_config"));
    CHECK(first == 0);
    const int reg = at(rows, gc("register", "SAVE_VARIABLE", "SaveVariables.cmd_SAVE_VARIABLE"));
    CHECK(reg == 1);
    KC_CHECK_EQ(rows.size(), (size_t)2);   // nothing else
    t.printer->gcode().registry().set_ready(true);
    const ph::gc::Entry* e = t.printer->gcode().registry().find("SAVE_VARIABLE");
    CHECK(e != nullptr);
    if (e) {
        CHECK(e->help.has_value());
        if (e->help) KC_CHECK_EQ(*e->help, "Save arbitrary variables to disk");
    }
}

KC_TEST(misc_savevars_creates_missing_file) {   // save_variables.py:14-15
    TestPrinter t(kCfg, add_rows);
    t.env.put("printer_data/config/other.txt", "x");   // the directory exists, the file does not
    Root r = t.root(kCfg);
    ModulePtr obj = load(t, r, "save_variables");
    CHECK(obj != nullptr);
    if (!obj) return;
    CHECK(t.env.vfs().stat("/home/pi/printer_data/config/vars.cfg") == ph::cfg::NodeKind::File);
    std::string text = "unset";
    KC_CHECK_EQ(t.env.vfs().read("/home/pi/printer_data/config/vars.cfg", text, 1 << 20), 0);
    KC_CHECK_EQ(text, "");
    CHECK(static_cast<SaveVariables&>(*obj).variables().empty());
}

KC_TEST(misc_savevars_unparsable_file) {   // save_variables.py:23-31
    {
        TestPrinter t(kCfg, add_rows);
        t.env.put("printer_data/config/vars.cfg", "[Variables]\nx = (\n");
        Root r = t.root(kCfg);
        KC_CHECK_EQ(load_result(t, r), "ConfigError|Unable to parse existing variable file");
    }
    {
        // an option name of the two bytes 0xC3 0xA9: valid UTF-8, refused only through the host_refused flag of variables_read
        TestPrinter t(kCfg, add_rows);
        t.env.put("printer_data/config/vars.cfg", std::string("[Variables]\n\xC3\xA9 = 1\n"));
        Root r = t.root(kCfg);
        KC_CHECK_EQ(load_result(t, r), "ConfigError|Unable to parse existing variable file");
    }
}

KC_TEST(misc_savevars_missing_directory) {   // open(filename, "w") raises FileNotFoundError, which is no command_error
    const char* cfg = "[save_variables]\nfilename: ~/nodir/x.cfg\n";
    TestPrinter t(cfg, add_rows);
    Root r = t.root(cfg);
    KC_CHECK_EQ(load_result(t, r), "KcError|[Errno 2] No such file or directory: '/home/pi/nodir/x.cfg'");
}
