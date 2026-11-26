// SPDX-License-Identifier: GPL-3.0-only
// The dispatcher's own commands (M110, M112, M115, RESTART, FIRMWARE_RESTART, ECHO, STATUS, HELP) against the
// goldens of the Python oracle.
#include "tests.h"

#include "recording_host.h"
#include "scenario.h"

#include <fstream>
#include <string>
#include <vector>

using namespace ph::gc;
using namespace ph::gc::testkit;

namespace gcrt {
namespace {

json find_scenario(const std::string& id) {
    std::ifstream f(hostsrc_path("test/gcode_rt/scenarios/scenarios.json"));
    for (const json& sc : json::parse(f))
        if (sc.at("id").get<std::string>() == id) return sc;
    throw std::runtime_error("no scenario " + id);
}

void report(const std::string& what, const StreamDiff& d) {
    if (!d.same) printf("%s: %s\n", what.c_str(), d.description.c_str());
    CHECK(d.same);
}

std::vector<std::string> says(const std::vector<json>& ev) {
    std::vector<std::string> out;
    for (const json& e : ev)
        if (e.at("e") == "say") out.push_back(e.at("text").get<std::string>());
    return out;
}

const char* const kBuiltinIds[] = {"builtins_ready", "builtins_not_ready", "builtins_m112", "builtins_help",
                                   "builtins_help_not_ready"};

}  // namespace

void test_builtins_scenarios_match_oracle() {
    for (const char* id : kBuiltinIds) report(id, check_scenario(id, ChaosConfig{}));
    for (uint32_t seed = 1; seed <= 60; seed++) {
        ChaosConfig c;
        c.seed = seed;
        c.max_wait_ticks = 5;
        c.budget_min = 1;
        c.budget_max = 60;
        c.max_submit_delay = 5;
        for (const char* id : kBuiltinIds) report(std::string(id) + " seed " + std::to_string(seed), check_scenario(id, c));
    }
}

void test_builtins_echo_bare_word_is_malformed() {
    auto worlds = World::load_all();
    json sc = find_scenario("builtins_ready");
    ScenarioRun run = run_scenario(sc, worlds.at(sc.at("world").get<std::string>()), ChaosConfig{});
    std::vector<std::string> s = says(run.events);
    auto has = [&](const std::string& t) {
        for (const std::string& x : s)
            if (x == t) return true;
        return false;
    };
    CHECK(has("!! Malformed command 'ECHO hi'"));
    CHECK(has("// ECHO MSG=hi"));
}

void test_builtins_m112_then_everything_errors() {
    auto worlds = World::load_all();
    json sc = find_scenario("builtins_m112");
    ScenarioRun run = run_scenario(sc, worlds.at(sc.at("world").get<std::string>()), ChaosConfig{});
    const std::string state = "!! Shutdown due to M112 command";
    // after M112: the rest of the first batch (P_A) and the second job (P_B) both echo the state message and ack
    int echoes = 0;
    bool seen_m112 = false;
    std::vector<std::string> s = says(run.events);
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == "// Klipper state: Shutdown") seen_m112 = true;
        if (seen_m112 && s[i] == state) {
            echoes++;
            CHECK(i + 1 < s.size() && s[i + 1] == "ok");
        }
    }
    CHECK(echoes == 2);
    for (const json& e : run.events) CHECK(!(e.at("e") == "cmd"));  // neither P_A nor P_B ever reached a handler
    CHECK(run.depth_after == 0 && !run.busy_after);
}

}  // namespace gcrt
