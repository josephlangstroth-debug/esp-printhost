// SPDX-License-Identifier: GPL-3.0-only
// The macro store (gcode_macro.py:127-206) against the goldens of the Python oracle, plus the checks that have no
// oracle (render limits) and the by-hand ones.
#include "tests.h"

#include "ph/gcode_rt/limits.h"
#include "ph/gcode_rt/macro.h"
#include "recording_host.h"
#include "scenario.h"

#include <fstream>
#include <string>
#include <vector>

using namespace ph::gc;
using namespace ph::gc::testkit;

namespace gcrt {
namespace {

std::string scen_path(const std::string& rel) { return hostsrc_path("test/gcode_rt/scenarios/" + rel); }

json all_scenarios() {
    std::ifstream f(scen_path("scenarios.json"));
    return json::parse(f);
}

json find_scenario(const std::string& id) {
    for (const json& sc : all_scenarios())
        if (sc.at("id").get<std::string>() == id) return sc;
    throw std::runtime_error("no scenario " + id);
}

void report(const std::string& what, const StreamDiff& d) {
    if (!d.same) printf("%s: %s\n", what.c_str(), d.description.c_str());
    CHECK(d.same);
}

ScenarioRun run(const std::string& id) {
    static const auto worlds = World::load_all();
    json sc = find_scenario(id);
    return run_scenario(sc, worlds.at(sc.at("world").get<std::string>()), ChaosConfig{});
}

std::vector<std::string> macro_scenario_ids() {
    std::vector<std::string> ids;
    for (const json& sc : all_scenarios()) {
        const std::string id = sc.at("id").get<std::string>();
        if (id.rfind("basic_", 0) == 0 || id.rfind("rename_", 0) == 0) ids.push_back(id);
    }
    return ids;
}

std::vector<json> of_kind(const std::vector<json>& ev, const std::string& kind) {
    std::vector<json> out;
    for (const json& e : ev)
        if (e.at("e") == kind) out.push_back(e);
    return out;
}

std::vector<std::string> cmd_names(const std::vector<json>& ev) {
    std::vector<std::string> out;
    for (const json& e : ev)
        if (e.at("e") == "cmd") out.push_back(e.at("cmd").get<std::string>());
    return out;
}

std::vector<std::string> says(const std::vector<json>& ev) {
    std::vector<std::string> out;
    for (const json& e : of_kind(ev, "say")) out.push_back(e.at("text").get<std::string>());
    return out;
}

bool has_say(const std::vector<json>& ev, const std::string& text) {
    for (const std::string& s : says(ev))
        if (s == text) return true;
    return false;
}

bool starts_with(const std::string& s, const std::string& p) { return s.compare(0, p.size(), p) == 0; }

// the params of the single cmd event named `name`, as "K=V K=V"
std::string params_of(const std::vector<json>& ev, const std::string& name) {
    std::string out;
    int n = 0;
    for (const json& e : ev)
        if (e.at("e") == "cmd" && e.at("cmd") == name) {
            n++;
            for (const json& kv : e.at("params")) out += (out.empty() ? "" : " ") + kv.at(0).get<std::string>() + "=" + kv.at(1).get<std::string>();
        }
    return n == 1 ? out : "<" + std::to_string(n) + " events>";
}

// A bare runtime with a macro store, for tests that write their own specs.
struct Bare {
    RecordingHost host;
    GCodeRuntime rt;
    StatusRegistry status;
    MacroStore store;
    Bare() : host(EffectsTable::load(hostsrc_path("tools/ratos_oracle/effects.json")).constants, ChaosConfig{}),
             rt(host, &host), store(rt, status) {}
    void start() {
        rt.connect();
        rt.set_ready();
    }
    void console(const std::string& text) {
        rt.runner().submit_console(text);
        for (int i = 0; i < 100000 && rt.runner().busy(); i++) {
            host.clock += 0.001;
            rt.runner().tick(host.clock);
        }
    }
};

MacroSpec spec(const std::string& section, const std::string& gcode,
               std::vector<std::pair<std::string, std::string>> vars = {}) {
    MacroSpec s;
    s.section = section;
    s.gcode = gcode;
    s.variables = std::move(vars);
    return s;
}

}  // namespace

void test_macro_scenarios_match_oracle() {
    const std::vector<std::string> ids = macro_scenario_ids();
    CHECK(ids.size() >= 22);
    for (const std::string& id : ids) report(id, check_scenario(id, ChaosConfig{}));
    for (uint32_t seed = 1; seed <= 60; seed++) {
        ChaosConfig c;
        c.seed = seed;
        c.max_wait_ticks = 5;
        c.budget_min = 1;
        c.budget_max = 60;
        c.max_submit_delay = 5;
        c.wait_fail_injections = true;
        for (const std::string& id : ids) report(id + " seed " + std::to_string(seed), check_scenario(id, c));
    }
}

void test_config_errors_match_oracle() {
    std::ifstream f(scen_path("expected/config_errors.json"));
    json cases = json::parse(f);
    // one record for every case of the input file, in its order (the oracle's --check holds the two files together)
    std::ifstream in(scen_path("config_errors.json"));
    json inputs = json::parse(in);
    CHECK(cases.size() == inputs.size());
    CHECK(!cases.empty());
    for (size_t i = 0; i < cases.size() && i < inputs.size(); i++) CHECK(cases[i].at("id") == inputs[i].at("id"));
    // the shared check sees a difference in the stage and in the message: it is what gcode_rt_diff reports
    if (!cases.empty()) {
        json bad_stage = cases[0];
        bad_stage["stage"] = bad_stage.at("stage") == "load" ? "connect" : "load";
        CHECK(!check_config_case(bad_stage).empty());
        json bad_text = cases[0];
        bad_text["error"] = "not the error of this case";
        CHECK(!check_config_case(bad_text).empty());
    }
    for (const json& c : cases) {
        CHECK(c.contains("raw"));
        CHECK(c.at("stage") == "load" || c.at("stage") == "connect");
        const std::string bad = check_config_case(c);
        if (!bad.empty()) printf("%s\n", bad.c_str());
        CHECK(bad.empty());
    }
}

void test_macro_in_script_cleared_after_unwind() {
    ScenarioRun rec = run("basic_recursion");
    CHECK(rec.in_script_after.empty());
    CHECK(cmd_names(rec.events) == (std::vector<std::string>{"P_A", "P_A"}));
    ScenarioRun nested = run("basic_nested_render_fail");
    CHECK(nested.in_script_after.empty());
    // the enter and exit events balance (the hooks run once per call, on error too)
    for (const ScenarioRun* r : {&rec, &nested}) {
        int depth = 0;
        for (const json& e : of_kind(r->events, "macro")) depth += e.at("phase") == "enter" ? 1 : -1;
        CHECK(depth == 0);
    }
}

void test_emergency_stop_mid_render_aborts_chain() {
    static const auto worlds = World::load_all();
    json sc = find_scenario("basic_stop_mid_render");
    ChaosConfig cfg;
    Harness h(sc, worlds.at("basic"), cfg);
    for (const json& job : sc.at("jobs")) h.submit_job(job);
    for (int i = 0; i < 1000 && h.busy(); i++) h.tick();
    CHECK(!h.busy());
    CHECK(!h.runtime().is_ready());
    CHECK(h.runtime().is_shutdown());
    for (const std::string& n : cmd_names(h.events())) CHECK(n != "P_AFTER_STOP" && n != "P_LATER");
    CHECK(cmd_names(h.events()).empty());
    ScenarioRun def = run("basic_stop_default");
    bool found = false;
    for (const json& e : of_kind(def.events, "shutdown"))
        found = found || e.at("msg") == "Shutdown due to action_emergency_stop";
    CHECK(found);
}

void test_own_variable_mutation_survives_failed_render() {
    ScenarioRun r = run("basic_mutate_fail");
    std::vector<json> vars = of_kind(r.events, "vars");
    CHECK(vars.size() == 1);
    if (vars.size() == 1) {
        CHECK(vars[0].at("macro") == "gcode_macro MUTATE_FAIL");
        CHECK(vars[0].at("changed") == json::parse(R"({"cache":"{'k': 1}"})"));
    }
    CHECK(has_say(r.events, "!! Error evaluating 'gcode_macro MUTATE_FAIL:gcode': gcode.CommandError: x"));
    CHECK(r.events.back().at("vars").at("gcode_macro MUTATE_FAIL") == json::parse(R"({"cache":"{'k': 1}"})"));
    using Reprs = std::vector<std::pair<std::string, std::string>>;
    CHECK(r.vars_after.at("gcode_macro MUTATE_FAIL") == (Reprs{{"cache", "{'k': 1}"}}));
}

void test_macro_view_snapshot_at_first_access() {
    ScenarioRun r = run("basic_snapshot");
    CHECK(params_of(r.events, "P_SNAP") == "N=7 L=1 OWN=2");
    // the next render takes a new snapshot: the own variable is now {'a': 1, 'b': 2}, so the view starts from it
    CHECK(r.vars_after.at("gcode_macro SNAP").at(1).second == "{'a': 1, 'b': 2}");
}

void test_macro_view_mutation_is_not_stored() {
    ScenarioRun r = run("basic_view_mutation");
    int n = 0;
    for (const json& e : r.events)
        if (e.at("e") == "cmd" && e.at("cmd") == "P_V") {
            n++;
            CHECK(e.at("params") == json::parse(R"([["D","1"]])"));
        }
    CHECK(n == 2);
    using Reprs = std::vector<std::pair<std::string, std::string>>;
    CHECK(r.vars_after.at("gcode_macro VIEW_MUT") == (Reprs{{"d", "{'a': 1}"}}));
    CHECK(of_kind(r.events, "vars").empty());
}

void test_rename_chain_two_macros_same_alias() {
    ScenarioRun r = run("rename_chain");
    CHECK(cmd_names(r.events) == (std::vector<std::string>{"P_B", "P_A", "CHAIN_CMD_ONE"}));
    // the renamed handlers keep running the macro they belong to
    std::vector<std::string> macros;
    for (const json& e : of_kind(r.events, "macro"))
        if (e.at("phase") == "enter") macros.push_back(e.at("name").get<std::string>());
    CHECK(macros == (std::vector<std::string>{"CHAIN_CMD", "CHAIN_CMD"}));
    // M104 is taken over and the old recorder runs under M104.1 with its effects
    ScenarioRun b = run("rename_builtin");
    CHECK(cmd_names(b.events) == (std::vector<std::string>{"P_C", "M104.1", "P_C", "M104.1", "M104.1"}));
}

void test_rename_missing_base_is_config_error() {
    std::ifstream f(scen_path("expected/config_errors.json"));
    for (const json& c : json::parse(f)) {
        if (c.at("id") != "rename_missing_base") continue;
        ConfigCaseResult r = run_config_case(c.at("raw"));
        CHECK(r.stage == "connect");
        CHECK(r.error == "Existing command 'NOPE_CMD' not found in gcode_macro rename");
        return;
    }
    CHECK(false);
}

void test_set_gcode_variable_macro_is_case_sensitive() {
    ScenarioRun r = run("rename_set_var");
    CHECK(has_say(r.events, "!! The value 'Chain_Cmd' is not valid for MACRO"));
    std::vector<json> vars = of_kind(r.events, "vars");
    CHECK(vars.size() == 2);
    if (vars.size() == 2) {
        CHECK(vars[0].at("macro") == "gcode_macro chain_cmd" && vars[0].at("changed") == json::parse(R"({"v":"1"})"));
        CHECK(vars[1].at("macro") == "gcode_macro CHAIN_CMD" && vars[1].at("changed") == json::parse(R"({"v":"2"})"));
    }
    ScenarioRun b = run("basic_set_var");
    CHECK(has_say(b.events, "!! The value 'vars' is not valid for MACRO"));
}

void test_macro_variables_defaults_and_repr() {
    Bare b;
    b.store.load_macro(spec("gcode_macro T", "ECHO", {{"a", "1"}, {"b", "(1, 2)"}, {"c", "{'k': [1]}"}}));
    using Reprs = std::vector<std::pair<std::string, std::string>>;
    const Reprs initial{{"a", "1"}, {"b", "(1, 2)"}, {"c", "{'k': [1]}"}};
    CHECK(b.store.variable_reprs("gcode_macro T") == initial);
    CHECK(b.store.default_reprs("gcode_macro T") == initial);
    CHECK(b.store.variable_reprs("gcode_macro NOPE").empty());
    b.store.apply_overrides({{"gcode_macro T", {{"a", "7"}, {"d", "None"}}}});
    const Reprs after{{"a", "7"}, {"b", "(1, 2)"}, {"c", "{'k': [1]}"}, {"d", "None"}};
    CHECK(b.store.variable_reprs("gcode_macro T") == after);
    CHECK(b.store.default_reprs("gcode_macro T") == after);
    // a default is a copy: changing the variable in place does not change it
    MacroState* m = b.store.find("gcode_macro T");
    CHECK(m != nullptr);
    if (m) {
        m->vars[2].second->as_ordered_object();  // still the dict
        kj_render("{c.update({'z': 1})}", kj_obj({{"c", m->vars[2].second}}));
        CHECK(b.store.variable_reprs("gcode_macro T")[2].second == "{'k': [1], 'z': 1}");
        CHECK(b.store.default_reprs("gcode_macro T")[2].second == "{'k': [1]}");
    }
    bool threw = false;
    try {
        b.store.apply_overrides({{"gcode_macro T", {{"a", "1+"}}}});
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
}

void test_macro_limits_are_errors() {
    CHECK(kRenderMaxSteps == 102520 && kRenderMaxDepth == 64 && kRenderMaxOutput == 262144);
    Bare b;
    b.store.load_macro(spec("gcode_macro LOOP", "{% for i in range(10000000) %}x{% endfor %}"));
    b.store.load_macro(spec("gcode_macro BIG", "{'x' * 300000}"));
    b.store.load_macro(spec("gcode_macro FINE", "{action_respond_info('fine')}"));
    b.start();
    b.console("LOOP\nBIG\nLOOP\nFINE");
    const std::vector<std::string> s = says(b.host.events);
    bool step = false, out = false, fine = false, recursive = false;
    for (const std::string& t : s) {
        step = step || (starts_with(t, "!! Error evaluating 'gcode_macro LOOP:gcode': kjinja.RenderError: ") &&
                        t.find(kKjStepLimitMsg) != std::string::npos);
        out = out || (starts_with(t, "!! Error evaluating 'gcode_macro BIG:gcode': kjinja.RenderError: ") &&
                      t.find("output limit exceeded") != std::string::npos);
        fine = fine || t == "// fine";
        recursive = recursive || t.find("recursively") != std::string::npos;
    }
    CHECK(step);
    CHECK(out);
    CHECK(fine);
    CHECK(!recursive);
    for (const std::string& sec : b.store.sections()) CHECK(!b.store.find(sec)->in_script);
    int depth = 0;
    for (const json& e : of_kind(b.host.events, "macro")) depth += e.at("phase") == "enter" ? 1 : -1;
    CHECK(depth == 0);
    CHECK(b.host.macro_depth == 0);
}

void test_macro_bad_respond_info_argument() {
    report("basic_bad_info", check_scenario("basic_bad_info", ChaosConfig{}));
    ScenarioRun r = run("basic_bad_info");
    // no output of the macro: the only info line is the ready message at the start
    for (const std::string& t : says(r.events)) CHECK(!starts_with(t, "// ") || t == "// Klipper state: Ready");
    CHECK(cmd_names(r.events).empty());  // P_NEVER: the text of a failed render is never run
}

}  // namespace gcrt
