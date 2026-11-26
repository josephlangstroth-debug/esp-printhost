// SPDX-License-Identifier: GPL-3.0-only
// Test kit: the scenario driver. It replays a scenario of scenarios.json against a GCodeRuntime whose commands
// are recorders (the C++ twin of RtPrinter/World in runtime_oracle.py) and returns the event stream, which must
// equal expected/<id>.jsonl.
#pragma once
#include "effects.h"
#include "ph/gcode_rt/runtime.h"
#include "stream.h"

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace ph::gc::testkit {

// Chaos changes when things happen (how long a wait stays pending, how many lines a tick may run, when a root is
// submitted), never what the stream says.
struct ChaosConfig {
    uint32_t seed = 0;
    int max_wait_ticks = 0;
    int budget_min = 60, budget_max = 60;
    int max_submit_delay = 0;
    bool wait_fail_injections = false;  // Task 9: deliver an injected command failure as a failing wait
};

// A world of worlds.json
struct World {
    std::string name;
    std::optional<std::string> cfg;
    std::string ctx;
    std::vector<std::string> recorders;
    json effects_extra = json::object();
    bool skip_global = false;

    static World from_json(const std::string& name, const json& spec);
    // worlds.json by name; throws std::runtime_error when it cannot be read
    static std::map<std::string, World> load_all();
};

struct ScenarioRun {
    std::vector<json> events;
    size_t depth_after = 0;
    bool busy_after = false;
};

class RecordingHost;

// One scenario's runtime, for tests that need to drive the runner by hand (jobs, ticks) instead of through
// run_scenario. Not copyable.
class Harness {
public:
    Harness(const json& scenario, const World& world, const ChaosConfig& chaos);
    ~Harness();
    Harness(const Harness&) = delete;
    Harness& operator=(const Harness&) = delete;

    GCodeRuntime& runtime() { return *rt_; }
    RecordingHost& host() { return *host_; }
    const std::vector<json>& events() const;
    EffectsTable& effects() { return effects_; }
    // {"kind":"console"|"script","text"}: submits a root job whose completion emits the `job` event
    void submit_job(const json& job);
    // one tick with the clock advanced and a budget drawn from the chaos config
    void tick();
    bool busy() const;
    // appends the `final` event
    void finish();

private:
    friend class HarnessAccess;
    Step recorder(GCodeCommand& g);

    json scenario_;
    EffectsTable effects_;
    EffectsState state_;
    json initial_status_;
    json injections_ = json::array();
    std::map<std::string, int> counts_;
    std::set<size_t> fired_;
    std::unique_ptr<RecordingHost> host_;
    std::unique_ptr<GCodeRuntime> rt_;
};

// Runs every job of the scenario to the end (the jobs are submitted per the chaos config), then `final`.
ScenarioRun run_scenario(const json& scenario, const World&, ChaosConfig);

// Replays scenario `id` of scenarios.json and compares with expected/<id>.jsonl; it also fails when the runner is
// not idle afterwards (depth_after != 0 or busy_after: the post-scenario state check of design section 9).
StreamDiff check_scenario(const std::string& id, ChaosConfig);

// The recorder rule: every command of the effects table (unless skip_global) and of the world's effects_extra and
// recorders, except the names a macro of the world's cfg renames to (they get their entry at connect).
std::vector<std::string> recorder_names(const EffectsTable& base, const World&, const std::set<std::string>& rename_targets);

}  // namespace ph::gc::testkit
