// SPDX-License-Identifier: GPL-3.0-only
// GCodeRuntime core and ScriptRunner (frames, waits, FIFO mutex) against the goldens of the Python oracle.
#include "tests.h"

#include "recording_host.h"
#include "scenario.h"

#include <algorithm>
#include <fstream>
#include <set>
#include <string>
#include <vector>

using namespace ph::gc;
using namespace ph::gc::testkit;

namespace gcrt {
namespace {

const char* const kHappyPath[] = {"bare_simple", "bare_nested_ok", "bare_waits", "bare_fifo", "cmddefault_ready"};

std::string scen_path(const std::string& rel) { return hostsrc_path("test/gcode_rt/scenarios/" + rel); }

json find_scenario(const std::string& id) {
    std::ifstream f(scen_path("scenarios.json"));
    json all = json::parse(f);
    for (const json& sc : all)
        if (sc.at("id").get<std::string>() == id) return sc;
    throw std::runtime_error("no scenario " + id);
}

void report(const std::string& what, const StreamDiff& d) {
    if (!d.same) printf("%s: %s\n", what.c_str(), d.description.c_str());
    CHECK(d.same);
}

}  // namespace

void test_runner_scenarios_match_oracle() {
    for (const char* id : kHappyPath) report(id, check_scenario(id, ChaosConfig{}));
}

void test_runner_scenarios_match_oracle_chaos_60_seeds() {
    for (uint32_t seed = 1; seed <= 60; seed++) {
        ChaosConfig c;
        c.seed = seed;
        c.max_wait_ticks = 5;
        c.budget_min = 1;
        c.budget_max = 60;
        c.max_submit_delay = 5;
        for (const char* id : kHappyPath) report(std::string(id) + " seed " + std::to_string(seed), check_scenario(id, c));
    }
}

void test_runner_mutex_fifo_order() {
    auto worlds = World::load_all();
    json sc = find_scenario("bare_fifo");
    Harness h(sc, worlds.at("bare"), ChaosConfig{});
    json jobs = sc.at("jobs");
    jobs.push_back(json{{"kind", "console"}, {"text", "P_A"}});
    jobs.push_back(json{{"kind", "script"}, {"text", "P_B"}});
    CHECK(jobs.size() >= 5);
    // everything is submitted before the first tick
    for (const json& j : jobs) h.submit_job(j);
    for (int i = 0; i < 1000 && h.busy(); i++) h.tick();
    CHECK(!h.busy());

    std::vector<std::string> cmds, jobkinds;
    bool held = false, alternates = true;
    int acquires = 0;
    for (const json& ev : h.events()) {
        const std::string e = ev.at("e").get<std::string>();
        if (e == "cmd") cmds.push_back(ev.at("cmd").get<std::string>());
        if (e == "job") jobkinds.push_back(ev.at("kind").get<std::string>());
        if (e == "mutex") {
            bool acq = ev.at("op").get<std::string>() == "acquire";
            if (acq == held) alternates = false;
            held = acq;
            acquires += acq;
        }
    }
    CHECK(alternates);
    CHECK(!held);
    CHECK(acquires == int(jobs.size()));
    CHECK(jobkinds.size() == jobs.size());
    for (size_t i = 0; i < jobkinds.size(); i++) CHECK(jobkinds[i] == jobs[i].at("kind").get<std::string>());
    // the order of the commands of the three scenario jobs is the golden's, then the two added jobs
    std::vector<std::string> expect;
    for (const json& ev : read_jsonl(scen_path("expected/bare_fifo.jsonl")))
        if (ev.at("e") == "cmd") expect.push_back(ev.at("cmd").get<std::string>());
    expect.push_back("P_A");
    expect.push_back("P_B");
    CHECK(cmds == expect);
}

void test_runner_tick_budget_one_line() {
    auto worlds = World::load_all();
    for (const char* id : {"bare_simple", "bare_nested_ok"}) {
        json sc = find_scenario(id);
        ChaosConfig c;
        c.budget_min = c.budget_max = 1;
        Harness h(sc, worlds.at("bare"), c);
        for (const json& j : sc.at("jobs")) h.submit_job(j);
        size_t max_per_tick = 0;
        int ticks = 0;
        while (h.busy() && ticks < 1000) {
            auto count_cmds = [&h] {
                size_t n = 0;
                for (const json& ev : h.events()) n += ev.at("e") == "cmd";
                return n;
            };
            size_t before = count_cmds();
            h.tick();
            ticks++;
            max_per_tick = std::max(max_per_tick, count_cmds() - before);
        }
        CHECK(!h.busy());
        CHECK(max_per_tick == 1);
        CHECK(ticks > 1);
        h.finish();
        report(id, compare_streams(read_jsonl(scen_path(std::string("expected/") + id + ".jsonl")), h.events()));
    }
}

void test_cmd_default_m117_space_redispatch() {
    auto worlds = World::load_all();
    ScenarioRun run = run_scenario(find_scenario("cmddefault_ready"), worlds.at("cmddefault"), ChaosConfig{});
    const json* found = nullptr;
    for (const json& ev : run.events)
        if (ev.at("e") == "cmd" && ev.at("line") == "M117 3D PRINT") found = &ev;
    CHECK(found != nullptr);
    if (!found) return;
    CHECK(found->at("cmd") == "M117");
    CHECK(found->at("raw") == "3D PRINT");
    CHECK(strict_equal(found->at("params"), json::parse(R"([["M","117 3"],["D",""],["PRINT",""]])")));
}

// The effects table gives a command at most one wait, and no wait together with a script: the Step a recorder
// returns is a single value (Task 7's EffectResult.wait is a single optional too).
void test_runner_effects_table_one_step_per_command() {
    EffectsTable t = EffectsTable::load(hostsrc_path("tools/ratos_oracle/effects.json"));
    auto worlds = World::load_all();
    for (const auto& kv : worlds) t.add_extra(kv.second.effects_extra);
    CHECK(!t.names().empty());
    for (const std::string& name : t.names()) {
        int waits = 0, scripts = 0;
        for (const json& op : *t.ops(name)) {
            waits += op.at("op") == "wait";
            scripts += op.at("op") == "script";
        }
        if (waits > 1 || (waits && scripts)) printf("command %s yields %d waits and %d scripts\n", name.c_str(), waits, scripts);
        CHECK(waits <= 1);
        CHECK(!(waits && scripts));
    }
}

// respond_error of the not-ready text goes out the way the oracle's dispatcher sent it (the golden of
// cmddefault_not_ready holds the pair after its first failing line).
void test_runtime_respond_error_multiline() {
    auto worlds = World::load_all();
    json sc = find_scenario("cmddefault_not_ready");
    Harness h(sc, worlds.at("cmddefault"), ChaosConfig{});
    h.runtime().respond_error(h.host().state_message(false, ""));
    std::vector<json> golden = read_jsonl(scen_path("expected/cmddefault_not_ready.jsonl"));
    std::vector<json> want;
    for (size_t i = 0; i < golden.size() && want.empty(); i++)
        if (golden[i].at("e") == "say" && golden[i].at("text").get<std::string>().rfind("!! ", 0) == 0)
            want = {golden[i - 1], golden[i]};
    CHECK(want.size() == 2);
    report("respond_error", compare_streams(want, h.events()));
    // single-line errors have no info block, and respond_info strips each line
    Harness h2(sc, worlds.at("cmddefault"), ChaosConfig{});
    h2.runtime().respond_error("  boom  ");
    h2.runtime().respond_info("  a  \n  b\n");
    CHECK(h2.events().size() == 2);
    if (h2.events().size() == 2) {
        CHECK(h2.events()[0].at("text") == "!! boom");
        CHECK(h2.events()[1].at("text") == "// a\n// b");
    }
}

// invoke_shutdown: the order of events and the table swap, from the golden of builtins_m112; a second shutdown
// does nothing (klippy.py:203-216).
void test_runtime_shutdown_order_and_idempotence() {
    auto worlds = World::load_all();
    Harness h(find_scenario("bare_simple"), worlds.at("bare"), ChaosConfig{});
    CHECK(h.runtime().is_ready());
    CHECK(h.runtime().registry().find("P_A") != nullptr);
    h.runtime().shutdown("Shutdown due to M112 command");
    h.runtime().shutdown("second");
    CHECK(h.runtime().is_shutdown());
    CHECK(!h.runtime().is_ready());
    CHECK(h.runtime().registry().find("P_A") == nullptr);
    std::vector<json> golden = read_jsonl(scen_path("expected/builtins_m112.jsonl"));
    CHECK(golden.size() > 5 && golden[2].at("e") == "shutdown");
    std::vector<json> want = {golden[0], golden[2], golden[3], golden[4]};
    report("shutdown order", compare_streams(want, h.events()));
    CHECK(h.host().state_message(true, "why") == "why");
}

}  // namespace gcrt
