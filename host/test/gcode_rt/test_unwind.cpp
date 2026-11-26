// SPDX-License-Identifier: GPL-3.0-only
// ScriptRunner error unwinding (gcode.py:191-230), catch frames, internal errors, the frame limit and abort_all,
// against the goldens of the Python oracle.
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

std::vector<std::string> says(const std::vector<json>& ev) {
    std::vector<std::string> out;
    for (const json& e : ev)
        if (e.at("e") == "say") out.push_back(e.at("text").get<std::string>());
    return out;
}

json job_console(const std::string& text) { return json{{"kind", "console"}, {"text", text}}; }

}  // namespace

void test_runner_scenarios_match_oracle_all() {
    std::vector<std::string> ids;
    for (const json& sc : all_scenarios()) {
        const std::string id = sc.at("id").get<std::string>();
        if (id.rfind("bare_", 0) == 0 || id == "effects_matrix" || id.rfind("cmddefault_", 0) == 0) ids.push_back(id);
    }
    CHECK(ids.size() >= 12);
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

void test_runner_nested_error_echo_per_level() {
    auto worlds = World::load_all();
    ScenarioRun run = run_scenario(find_scenario("bare_nested_prim_fail"), worlds.at("bare"), ChaosConfig{});
    const auto& ev = run.events;
    std::vector<size_t> echoes;
    for (size_t i = 0; i < ev.size(); i++)
        if (ev[i].at("e") == "say" && ev[i].at("text") == "!! inject failed") echoes.push_back(i);
    CHECK(echoes.size() == 4);
    if (echoes.size() != 4) return;
    size_t pc = 0;
    for (size_t i = echoes.back(); i < ev.size(); i++)
        if (ev[i].at("e") == "cmd" && ev[i].at("cmd") == "P_C") {
            pc = i;
            break;
        }
    CHECK(pc != 0);
    // between the last echo and P_C: its gcode:command_error event and exactly one ok
    int oks = 0;
    for (size_t i = echoes.back(); i < pc; i++) oks += ev[i].at("e") == "say" && ev[i].at("text") == "ok";
    CHECK(oks == 1);
    CHECK(run.depth_after == 0 && !run.busy_after);
}

void test_runner_console_continues_after_error() {
    auto worlds = World::load_all();
    ScenarioRun run = run_scenario(find_scenario("bare_console_continues"), worlds.at("bare"), ChaosConfig{});
    const auto& ev = run.events;
    size_t pa = ev.size();
    for (size_t i = 0; i < ev.size(); i++)
        if (ev[i].at("e") == "cmd" && ev[i].at("cmd") == "P_A") {
            pa = i;
            break;
        }
    CHECK(pa + 7 < ev.size());
    if (pa + 7 >= ev.size()) return;
    CHECK(ev[pa + 1].at("e") == "say" && ev[pa + 1].at("text") == "ok");
    CHECK(ev[pa + 2].at("e") == "say" && ev[pa + 2].at("text") == "!! nope");
    CHECK(ev[pa + 3].at("e") == "event" && ev[pa + 3].at("name") == "gcode:command_error");
    CHECK(ev[pa + 4].at("e") == "say" && ev[pa + 4].at("text") == "ok");
    CHECK(ev[pa + 5].at("e") == "cmd" && ev[pa + 5].at("cmd") == "P_B");
    CHECK(ev[pa + 6].at("e") == "say" && ev[pa + 6].at("text") == "ok");
}

void test_runner_catch_frame_stops_error() {
    auto worlds = World::load_all();
    ScenarioRun run = run_scenario(find_scenario("bare_catch"), worlds.at("bare"), ChaosConfig{});
    bool pb = false, pc = false, caught = false;
    for (const json& e : run.events) {
        pb = pb || (e.at("e") == "cmd" && e.at("cmd") == "P_B");
        pc = pc || (e.at("e") == "cmd" && e.at("cmd") == "P_C");
        caught = caught || (e.at("e") == "caught" && e.at("error") == "nope");
    }
    CHECK(!pb);
    CHECK(caught);
    CHECK(pc);
    CHECK(run.events.back().at("e") == "final");
}

void test_runner_internal_error_shuts_down() {
    auto worlds = World::load_all();
    ScenarioRun run = run_scenario(find_scenario("bare_internal_error"), worlds.at("bare"), ChaosConfig{});
    bool shutdown = false, cmd_error = false;
    for (const json& e : run.events) {
        shutdown = shutdown || e.at("e") == "shutdown";
        cmd_error = cmd_error || (e.at("e") == "event" && e.at("name") == "gcode:command_error");
    }
    CHECK(shutdown);
    CHECK(!cmd_error);
    std::vector<std::string> errs;
    for (const std::string& t : says(run.events))
        if (t.rfind("!! ", 0) == 0) errs.push_back(t);
    const std::vector<std::string> want = {"!! Internal error on command:\"P_Y\"", "!! Internal error on command:\"S_LEAF\"",
                                           "!! Internal error on command:\"S_MID\"", "!! Internal error on command:\"S_TOP\""};
    CHECK(errs == want);
    CHECK(run.depth_after == 0 && !run.busy_after);
}

void test_runner_depth_limit_32() {
    auto worlds = World::load_all();
    World w = worlds.at("bare");
    w.effects_extra["DEEP"] = json::parse(R"([{"op":"script","text":"DEEP","catch":false}])");
    json sc = find_scenario("bare_simple");
    sc["jobs"] = json::array({job_console("DEEP"), job_console("P_A")});
    Harness h(sc, w, ChaosConfig{});
    for (const json& j : sc.at("jobs")) h.submit_job(j);
    for (int i = 0; i < 1000 && h.busy(); i++) h.tick();
    CHECK(!h.busy());
    CHECK(h.runtime().runner().depth() == 0);
    CHECK(h.runtime().runner().max_depth_seen() == ScriptRunner::kMaxFrames);
    int echoes = 0, oks_before_pa = 0;
    bool pa = false;
    for (const json& e : h.events()) {
        if (e.at("e") == "cmd" && e.at("cmd") == "P_A") pa = true;
        if (e.at("e") != "say") continue;
        const std::string t = e.at("text").get<std::string>();
        echoes += t == "!! Macro nesting too deep (32)";
        if (!pa) oks_before_pa += t == "ok";
    }
    CHECK(echoes == 32);
    CHECK(oks_before_pa == 1);
    CHECK(pa);
    // the P_A job ran normally: its cmd is followed by ok and the mutex alternates to the end
    CHECK(says(h.events()).back() == "ok");
    CHECK(!h.host().mutex_held);
}

void test_runner_abort_all_leaves_no_state() {
    auto worlds = World::load_all();
    json sc = find_scenario("bare_simple");
    Harness h(sc, worlds.at("bare"), ChaosConfig{});
    int pops = 0;
    auto pusher = [&pops](const char* script) {
        return [&pops, script](GCodeCommand&) {
            FrameOpts o;
            o.on_pop = [&pops] { pops++; };
            return Step::push(script, o);
        };
    };
    h.runtime().registry().register_command("PUSH1", pusher("PUSH2"));
    h.runtime().registry().register_command("PUSH2", pusher("WAIT_HOME\nP_A"));
    h.host().hold_waits = true;
    h.submit_job(job_console("PUSH1\nP_A"));
    h.submit_job(job_console("P_B"));  // queued behind the first
    for (int i = 0; i < 5; i++) h.tick();
    CHECK(h.busy());
    CHECK(h.runtime().runner().depth() == 3);

    h.runtime().runner().abort_all("test");
    CHECK(pops == 2);
    CHECK(!h.busy());
    CHECK(h.runtime().runner().depth() == 0);
    CHECK(h.runtime().runner().max_depth_seen() >= 3);
    CHECK(h.host().cancel_count == 1);
    CHECK(!h.host().mutex_held);
    int failed_jobs = 0;
    for (const json& e : h.events())
        if (e.at("e") == "job") {
            CHECK(e.at("ok") == false);
            CHECK(e.at("error") == "test");
            failed_jobs++;
        }
    CHECK(failed_jobs == 2);
    // no echo for the abort, and P_A / P_B never ran
    for (const json& e : h.events()) {
        CHECK(!(e.at("e") == "cmd" && (e.at("cmd") == "P_A" || e.at("cmd") == "P_B")));
        CHECK(!(e.at("e") == "event" && e.at("name") == "gcode:command_error"));
    }
    // the next job runs
    h.host().hold_waits = false;
    h.submit_job(job_console("P_C"));
    for (int i = 0; i < 100 && h.busy(); i++) h.tick();
    CHECK(!h.busy());
    bool pc = false;
    for (const json& e : h.events()) pc = pc || (e.at("e") == "cmd" && e.at("cmd") == "P_C");
    CHECK(pc);
    CHECK(h.events().back().at("e") == "job" && h.events().back().at("ok") == true);
    // an abort of an idle runner changes nothing
    size_t n = h.events().size();
    h.runtime().runner().abort_all("again");
    CHECK(h.events().size() == n);
}

void test_runner_wait_failed_unwinds() {
    auto worlds = World::load_all();
    World w = worlds.at("bare");
    w.effects_extra["HOME_IN"] = json::parse(R"([{"op":"script","text":"P_A\nWAIT_HOME\nP_B","catch":false}])");
    json sc = find_scenario("bare_simple");
    sc["jobs"] = json::array({job_console("HOME_IN\nP_C")});
    ChaosConfig c;
    c.seed = 3;
    c.max_wait_ticks = 4;
    Harness h(sc, w, c);
    h.host().arm_wait_failure("homing failed");
    for (const json& j : sc.at("jobs")) h.submit_job(j);
    for (int i = 0; i < 1000 && h.busy(); i++) h.tick();
    CHECK(!h.busy());
    std::vector<std::string> errs;
    bool pb = false, pc = false;
    for (const json& e : h.events()) {
        pb = pb || (e.at("e") == "cmd" && e.at("cmd") == "P_B");
        pc = pc || (e.at("e") == "cmd" && e.at("cmd") == "P_C");
    }
    for (const std::string& t : says(h.events()))
        if (t.rfind("!!", 0) == 0 || t == "ok") errs.push_back(t);
    // the child frame (WAIT_HOME's line) and the console (HOME_IN's line): two echoes, then the console's ok, then
    // P_C and its ok
    const std::vector<std::string> want = {"!! homing failed", "!! homing failed", "ok", "ok"};
    CHECK(errs == want);
    CHECK(!pb);
    CHECK(pc);
    CHECK(h.runtime().runner().depth() == 0);
    // the same through a script root: the job fails with the message
    Harness h2(sc, w, ChaosConfig{});
    h2.host().arm_wait_failure("homing failed");
    h2.submit_job(json{{"kind", "script"}, {"text", "HOME_IN\nP_C"}});
    for (int i = 0; i < 100 && h2.busy(); i++) h2.tick();
    json job;
    for (const json& e : h2.events())
        if (e.at("e") == "job") job = e;
    CHECK(job.at("ok") == false);
    CHECK(job.at("error") == "homing failed");
}

void test_cmd_default_blank_line_when_not_ready_raises() {
    auto worlds = World::load_all();
    ScenarioRun run = run_scenario(find_scenario("cmddefault_not_ready"), worlds.at("cmddefault"), ChaosConfig{});
    const auto& ev = run.events;
    // M105 and M21 answer before the state check; the blank line after them raises the state message
    size_t i = 0;
    while (i < ev.size() && !(ev[i].at("e") == "say" && ev[i].at("text") == "ok T:0")) i++;  // M105's
    CHECK(i + 6 < ev.size());
    if (i + 6 >= ev.size()) return;
    CHECK(ev[i + 1].at("e") == "say" && ev[i + 1].at("text") == "ok");  // M21's
    CHECK(ev[i + 2].at("text").get<std::string>().rfind("// Printer is not ready", 0) == 0);
    CHECK(ev[i + 3].at("text") == "!! Printer is not ready");
    CHECK(ev[i + 4].at("e") == "event" && ev[i + 4].at("name") == "gcode:command_error");
    CHECK(ev[i + 5].at("text") == "ok");
    CHECK(run.depth_after == 0);
}

}  // namespace gcrt
