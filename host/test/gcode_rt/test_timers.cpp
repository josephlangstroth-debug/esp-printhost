// SPDX-License-Identifier: GPL-3.0-only
// delayed_gcode timers (delayed_gcode.py) on the virtual clock, against the goldens of the Python oracle, plus
// by-hand checks of the TimerList.
#include "tests.h"

#include "ph/gcode_rt/macro.h"
#include "ph/gcode_rt/runtime.h"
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

ScenarioRun run(const std::string& id) {
    static const auto worlds = World::load_all();
    json sc = find_scenario(id);
    return run_scenario(sc, worlds.at(sc.at("world").get<std::string>()), ChaosConfig{});
}

std::vector<std::string> timer_scenario_ids() {
    std::vector<std::string> ids;
    for (const json& sc : all_scenarios()) {
        const std::string id = sc.at("id").get<std::string>();
        if (id.rfind("timer_", 0) == 0) ids.push_back(id);
    }
    return ids;
}

void report(const std::string& what, const StreamDiff& d) {
    if (!d.same) printf("%s: %s\n", what.c_str(), d.description.c_str());
    CHECK(d.same);
}

constexpr double kStart = 1000.0;
const char* const kBad = "delayed_gcode T_BAD";
const char* const kSlide = "delayed_gcode T_SLIDE";
const char* const kRepeat = "delayed_gcode T_REPEAT";

std::vector<json> timer_events(const std::vector<json>& ev, const std::string& op, const std::string& timer) {
    std::vector<json> out;
    for (const json& e : ev)
        if (e.at("e") == "timer" && e.at("op") == op && e.at("timer") == timer) out.push_back(e);
    return out;
}

// the `at` of every `fired` event of the timer (null as -1)
std::vector<double> fired_at(const std::vector<json>& ev, const std::string& timer) {
    std::vector<double> out;
    for (const json& e : timer_events(ev, "fired", timer)) out.push_back(e.at("at").is_null() ? -1.0 : e.at("at").get<double>());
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
    for (const json& e : ev)
        if (e.at("e") == "say") out.push_back(e.at("text").get<std::string>());
    return out;
}

bool has(const std::vector<std::string>& v, const std::string& s) {
    for (const std::string& x : v)
        if (x == s) return true;
    return false;
}

}  // namespace

void test_timer_scenarios_match_oracle() {
    const std::vector<std::string> ids = timer_scenario_ids();
    CHECK(ids.size() == 7);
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

void test_timer_render_has_no_params_or_variables() {
    // T_SLIDE reads `count`, which a timer does not have: the default text comes out
    ScenarioRun slide = run("timer_slide");
    int n = 0;
    for (const json& e : slide.events)
        if (e.at("e") == "cmd" && e.at("cmd") == "P_SLIDE") {
            n++;
            CHECK(e.at("params") == json::array({json::array({"V", "novar"})}));
        }
    CHECK(n == 3);
    // T_BAD reads params.X: the render fails, the fired event carries the error, no script runs, nothing is echoed
    ScenarioRun bad = run("timer_bad");
    std::vector<json> fired = timer_events(bad.events, "fired", kBad);
    CHECK(fired.size() == 1);
    if (fired.size() == 1) {
        CHECK(!fired[0].at("error").is_null());
        const std::string err = fired[0].at("error").get<std::string>();
        CHECK(err.rfind("Error evaluating 'delayed_gcode T_BAD:gcode': ", 0) == 0);
        CHECK(err.size() > std::string("Error evaluating 'delayed_gcode T_BAD:gcode': ").size());
        CHECK(fired[0].at("at").is_null());
    }
    size_t i = 0;
    while (i < bad.events.size() && !(bad.events[i].at("e") == "timer" && bad.events[i].at("op") == "fired" &&
                                      bad.events[i].at("timer") == kBad))
        i++;
    CHECK(i > 0 && i < bad.events.size());
    if (i > 0 && i < bad.events.size()) CHECK(bad.events[i - 1].at("e") == "timer");  // no job, no say right before
    CHECK(says(bad.events).size() == 1);                                               // only the ready message
    CHECK(!has(cmd_names(bad.events), "P_A"));
}

void test_timer_update_inside_uses_duration_after_run() {
    ScenarioRun r = run("timer_slide");
    // fired at start+1, +4, +7; the next wake is the fire time plus the duration the timer has after the run (3)
    CHECK(fired_at(r.events, kSlide) == (std::vector<double>{kStart + 4, kStart + 7, kStart + 10}));
    std::vector<json> reg = timer_events(r.events, "register", kSlide);
    CHECK(reg.size() == 1 && reg[0].at("at") == kStart + 1);
}

void test_timer_never_interrupts_running_job() {
    ScenarioRun r = run("timer_between_jobs");
    std::vector<std::string> order = cmd_names(r.events);
    CHECK(order.size() >= 3);
    CHECK(!order.empty() && order.front() == "P_A" && order.back() == "P_B");
    CHECK(has(order, "P_TIMER_ONCE"));
    // by hand: a due timer does not start while a job is parked on a wait, and starts once the runner is idle
    static const auto worlds = World::load_all();
    json sc = find_scenario("timer_once");
    sc["jobs"] = json::array();
    Harness h(sc, worlds.at("delayed"), ChaosConfig{});
    h.host().hold_waits = true;
    h.submit_job(json{{"kind", "console"}, {"text", "M400"}});
    for (int i = 0; i < 5; i++) h.tick();
    CHECK(h.busy());
    TimerList& timers = h.runtime().timers();
    CHECK(timers.next_due(kStart + 100).has_value());
    CHECK(!timers.start_due(kStart + 100));  // the runner is busy
    CHECK(!timers.any_running());
    h.host().hold_waits = false;
    for (int i = 0; i < 100 && h.busy(); i++) h.tick();
    CHECK(!h.busy());
    CHECK(timers.start_due(kStart + 100));  // idle now: the earliest due timer (T_SLIDE and T_BAD at +1, SLIDE first)
    while (h.busy() || timers.any_running()) h.tick();
    CHECK(h.macros()->find_delayed(kSlide) && !h.macros()->find_delayed(kSlide)->inside_timer);
    CHECK(has(cmd_names(h.events()), "P_SLIDE"));
    CHECK(!has(cmd_names(h.events()), "P_TIMER_ONCE"));
}

void test_timer_update_outside_rearms_and_disarm_stops() {
    ScenarioRun r = run("timer_repeat");
    // ARM at the start arms T_REPEAT for +2; it fires at +2, +4, +6 (the next wake is fire + 2); DISARM at +7 stops it
    CHECK(fired_at(r.events, kRepeat) == (std::vector<double>{kStart + 4, kStart + 6, kStart + 8}));
    std::vector<json> ups = timer_events(r.events, "update", kRepeat);
    CHECK(ups.size() == 2);
    if (ups.size() == 2) {
        CHECK(ups[0].at("at") == kStart + 2);
        CHECK(ups[1].at("at").is_null());
    }
    int fires = 0;
    for (const std::string& c : cmd_names(r.events)) fires += c == "P_TIMER_REPEAT";
    CHECK(fires == 3);
}

void test_timer_update_errors() {
    ScenarioRun r = run("timer_update_errors");
    const std::vector<std::string> s = says(r.events);
    CHECK(has(s, "!! Error on 'UPDATE_DELAYED_GCODE ID=T_ONCE DURATION=-1': DURATION must have minimum of 0.0"));
    CHECK(has(s, "!! The value 'NOPE' is not valid for ID"));
    CHECK(has(s, "!! Error on 'UPDATE_DELAYED_GCODE ID=T_ONCE': missing DURATION"));
    CHECK(timer_events(r.events, "update", "delayed_gcode T_ONCE").empty());
    report("timer_update_errors", check_scenario("timer_update_errors", ChaosConfig{}));
}

void test_timer_list_ordering_and_states() {
    bool busy = false;
    TimerList tl([&busy] { return busy; });
    std::string log;  // "name@eventtime " per start
    std::vector<TimerList::Finished> fins;
    auto mk = [&](const std::string& name) {
        return [&log, &fins, name](double ev, TimerList::Finished f) {
            log += name + "@" + std::to_string(int(ev)) + " ";
            fins.push_back(std::move(f));
        };
    };
    int a = tl.add("a", mk("a"), 10.0);
    int b = tl.add("b", mk("b"), 5.0);
    int c = tl.add("c", mk("c"), 5.0);
    int d = tl.add("d", mk("d"), kNever);
    CHECK(a == 0 && b == 1 && c == 2 && d == 3);
    CHECK(tl.find("c") == 2 && tl.find("zz") == -1);
    CHECK(!tl.next_due(4.9).has_value());
    CHECK(tl.next_due(5.0) && *tl.next_due(5.0) == 5.0);
    CHECK(!tl.start_due(4.0));
    busy = true;
    CHECK(!tl.start_due(100.0));
    busy = false;
    CHECK(tl.start_due(100.0));  // b first: earliest wake, ties by registration order
    CHECK(log == "b@5 ");
    CHECK(tl.any_running());
    CHECK(!tl.start_due(100.0));  // one at a time
    CHECK(!tl.fire(b, 7.0));      // running
    CHECK(tl.fire(99, 7.0) == false);
    fins[0](12.0);
    fins[0](13.0);  // a second call is ignored
    CHECK(!tl.any_running());
    CHECK(tl.waketime(b) == 12.0);
    CHECK(tl.start_due(100.0));  // c (5), then a (10), then b (12)
    fins[1](kNever);
    CHECK(tl.start_due(100.0));
    fins[2](kNever);
    CHECK(tl.start_due(100.0));
    fins[3](kNever);
    CHECK(!tl.start_due(100.0));
    CHECK(log == "b@5 c@5 a@10 b@12 ");
    // fire starts a timer whatever its wake time is, with the given eventtime
    CHECK(tl.fire(d, 50.0));
    CHECK(log == "b@5 c@5 a@10 b@12 d@50 ");
    tl.update(d, 60.0);
    fins[4](kNever);  // the next wake given at the end wins over an update made while running
    CHECK(tl.waketime(d) == kNever);
    tl.update(d, 60.0);
    CHECK(tl.waketime(d) == 60.0);
}

}  // namespace gcrt
