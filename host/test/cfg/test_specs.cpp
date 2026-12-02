// SPDX-License-Identifier: GPL-3.0-only
// macro_specs, section_module and build_snapshot: against the oracle vectors (the real GCodeMacro and DelayedGcode) and by hand.
#include "tests.h"
#include "testkit.h"
#include "result_json.h"

#include "ph/cfg/loader.h"
#include "ph/cfg/modules.h"
#include "ph/cfg/snapshot.h"
#include "ph/cfg/specs.h"
#include "ph/cfg/validate.h"
#include "ph/cfg/vfs.h"

#include <memory>
#include <string>
#include <vector>

namespace cfgt {

using namespace ph::cfg;
using nlohmann::json;

namespace {

struct Run {
    MemBackend mem;
    Vfs vfs;
    Loaded l;
    AccessTracker tracker;
    std::vector<ph::gc::MacroSpec> macros;
    std::vector<ph::gc::DelayedSpec> delayed;
    LoadReport report;
    explicit Run(const std::string& text) {
        vfs.mount("/v", &mem);
        mem.put("/printer.cfg", text);
        l = load_main_config(vfs, "/v/printer.cfg");
        CHECK(l.report.loaded());
        macro_specs(l, tracker, macros, delayed, report);
    }
    json errors() const {
        json e = json::array();
        for (const Diag& d : report.diags)
            if (d.sev == Sev::Error) e.push_back(d.klipper_text);
        return e;
    }
    json result() const { return {{"specs", specs_json(macros, delayed)}, {"tracker", tracker_json(tracker)}, {"errors", errors()}}; }
};

}  // namespace

void test_specs_vectors() {
    auto cases = read_jsonl(std::string(vector_dir()) + "/unit/specs.jsonl");
    CHECK(cases.size() >= 60);
    int bad = 0;
    for (const json& c : cases) {
        Run r(c["cfg"].get<std::string>());
        const json got = r.result();
        if (got == c["expect"]) {
            CHECK(true);
            continue;
        }
        CHECK(false);
        if (++bad <= 10)
            std::printf("  case %s\n    expected %s\n    got      %s\n", c["id"].get<std::string>().c_str(), c["expect"].dump().c_str(), got.dump().c_str());
    }
}

void test_specs_gcode_option_required() {
    Run r("[gcode_macro a]\ndescription: x\n");
    CHECK(r.macros.empty());
    CHECK(r.errors() == json::array({"Option 'gcode' in section 'gcode_macro a' must be specified"}));
    CHECK(r.report.diags.size() == 1 && r.report.diags[0].code == "module.error" && r.report.diags[0].section == "gcode_macro a");
    CHECK(r.tracker.items().empty());  // the required getter failed before anything was recorded
}

void test_specs_description_default_recorded() {
    Run r("[gcode_macro a]\ngcode: G1\n");
    CHECK(r.macros.size() == 1 && r.macros[0].description == "G-Code macro" && !r.macros[0].rename_existing);
    const auto& items = r.tracker.items();
    CHECK(items.size() == 2);  // gcode and description; the None default of rename_existing is not recorded
    CHECK(items[0].first.second == "gcode" && items[0].second.same_as(PyVal::str("G1")));
    CHECK(items[1].first.first == "gcode_macro a" && items[1].first.second == "description" && items[1].second.same_as(PyVal::str("G-Code macro")));
}

void test_specs_variable_options_order_raw_text() {
    Run r("[gcode_macro m]\nvariable_b: 2\nvariable_a: \"x\"\ngcode: G1\n");
    CHECK(r.macros.size() == 1);
    CHECK(specs_json(r.macros, r.delayed)["macros"][0]["variables"] == json::array({json::array({"b", "2"}), json::array({"a", "\"x\""})}));
    json order = json::array();
    for (const auto& it : r.tracker.items()) order.push_back(it.first.second);
    CHECK(order == json::array({"gcode", "description", "variable_b", "variable_a"}));
}

void test_specs_delayed_getfloat_minval() {
    Run neg("[delayed_gcode x]\ngcode: G1\ninitial_duration: -1\n");
    CHECK(neg.delayed.empty());
    CHECK(neg.errors() == json::array({"Option 'initial_duration' in section 'delayed_gcode x' must have minimum of 0.0"}));
    Run bad("[delayed_gcode x]\ngcode: G1\ninitial_duration: x\n");
    CHECK(bad.errors() == json::array({"Unable to parse option 'initial_duration' in section 'delayed_gcode x'"}));
    Run zero("[delayed_gcode x]\ngcode: G1\ninitial_duration: 0\n");
    CHECK(zero.delayed.size() == 1 && zero.delayed[0].initial_duration == 0.0 && zero.errors().empty());
    Run frac("[delayed_gcode x]\ngcode: G1\ninitial_duration: 1.5\n");
    CHECK(frac.delayed.size() == 1 && frac.delayed[0].initial_duration == 1.5);
    Run none("[delayed_gcode x]\ngcode: G1\n");
    CHECK(none.delayed.size() == 1 && none.tracker.items().size() == 2 && none.tracker.items()[1].second.same_as(PyVal::real(0.0)));
}

void test_specs_illegal_whitespace_name() {
    Run r("[gcode_macro a b]\ngcode: G1\n[gcode_macro ok]\ngcode: G2\n");
    CHECK(r.errors() == json::array({"Name of section 'gcode_macro a b' contains illegal whitespace"}));
    CHECK(r.macros.size() == 1 && r.macros[0].section == "gcode_macro ok");  // collect-all: the next section still loads
    CHECK(r.tracker.items().size() == 2);                                    // the name check comes before any read
    Run tab("[gcode_macro\tx]\ngcode: G1\n");
    CHECK(tab.errors().empty() && tab.macros.size() == 1 && tab.macros[0].section == "gcode_macro\tx");
}

void test_specs_bare_factory_sections_skipped() {
    Run r("[gcode_macro]\ngcode: G1\n[delayed_gcode]\ngcode: G2\n[gcode_macro m]\ngcode: G3\n");
    CHECK(r.errors().empty());
    CHECK(r.macros.size() == 1 && r.macros[0].section == "gcode_macro m" && r.delayed.empty());
    CHECK(r.tracker.items().size() == 2);  // the bare sections were not read
}

void test_specs_delayed_name_allows_extra_words() {
    Run r("[delayed_gcode a b c]\ngcode: G1\ninitial_duration: 2\n");
    CHECK(r.errors().empty());
    CHECK(r.delayed.size() == 1 && r.delayed[0].section == "delayed_gcode a b c" && r.delayed[0].initial_duration == 2.0);
}

void test_section_whitespace_only_name_is_index_error() {
    LoadReport rep;
    CHECK(!section_module(" \t ", rep));
    CHECK(rep.diags.size() == 1);
    const Diag& d = rep.diags[0];
    CHECK(d.sev == Sev::Error && d.code == "section.no-module-name" && d.klipper_text == "list index out of range" && d.section == " \t ");
    CHECK(d.klipper_first);
    LoadReport ok;
    CHECK(section_module("gcode_macro x", ok).value_or("") == "gcode_macro");
    CHECK(section_module("\x0b mcu\x1c" "rpi", ok).value_or("") == "mcu");  // \x0b and \x1c are Python whitespace
    CHECK(ok.diags.empty());
    const std::vector<std::string> w = py_split_words("  a\tb\x1c" "c  ");
    CHECK(w.size() == 3 && w[0] == "a" && w[1] == "b" && w[2] == "c");
    CHECK(py_split_words("   ").empty() && py_split_words("").empty());
    Run r("[ ]\nx: 1\n[gcode_macro m]\ngcode: G1\n");
    CHECK(r.errors() == json::array({"list index out of range"}) && r.macros.size() == 1);
}

void test_snapshot_settings_order_is_first_access() {
    Run r("[gcode_macro b]\ngcode: G1\nvariable_v: 1\n[delayed_gcode d]\ngcode: G2\n[gcode_macro a]\ngcode: G3\n");
    CHECK(r.errors().empty());
    std::vector<SettingEntry> settings;
    LoadReport rep;
    check_unused(*r.l.config, r.tracker, *r.l.autosave, {}, rep, settings);
    CHECK(rep.loaded());
    DeprecationLog dep;
    std::shared_ptr<const ConfigSnapshot> snap = build_snapshot(r.l, settings, dep);
    CHECK(snap->store == r.l.config);
    CHECK(snap->warnings.empty());
    CHECK(snap->settings.size() == r.tracker.items().size() && !snap->settings.empty());
    for (size_t i = 0; i < snap->settings.size() && i < r.tracker.items().size(); ++i) {
        const auto& it = r.tracker.items()[i];
        CHECK(snap->settings[i].section == it.first.first && snap->settings[i].option == it.first.second && snap->settings[i].value.same_as(it.second));
    }
    const json j = snapshot_json(*snap);
    CHECK(j["config"]["gcode_macro b"]["variable_v"] == "1" && j["config"]["gcode_macro a"]["gcode"] == "G3");
    CHECK(j["settings"].size() == snap->settings.size() && j["warnings"].empty());
    dep.runtime_warning("w");
    CHECK(build_snapshot(r.l, settings, dep)->warnings.size() == 1);
}

void test_snapshot_refused_for_failed_load() {
    MemBackend mem;
    Vfs vfs;
    vfs.mount("/v", &mem);
    mem.put("/printer.cfg", "[a\nk: 1\n");  // not parsable: the load fails
    Loaded l = load_main_config(vfs, "/v/printer.cfg");
    CHECK(!l.report.loaded());
    DeprecationLog dep;
    CHECK(build_snapshot(l, {}, dep) == nullptr);
    Loaded missing = load_main_config(vfs, "/v/nothere.cfg");
    CHECK(!missing.report.loaded() && build_snapshot(missing, {}, dep) == nullptr);
}

}  // namespace cfgt
