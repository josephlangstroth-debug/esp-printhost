// SPDX-License-Identifier: GPL-3.0-only
// Test kit: the scenario driver. It replays a scenario of scenarios.json against a GCodeRuntime whose commands
// are recorders (the C++ twin of RtPrinter/World in runtime_oracle.py) and returns the event stream, which must
// equal expected/<id>.jsonl.
#pragma once
#include "effects.h"
#include "ph/gcode_rt/macro.h"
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
    bool wait_fail_injections = false;  // deliver an injected command failure as a failing wait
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

// The directory worlds.json, the worlds' cfg and ctx files and expected/<world>.macros_raw.json are read from by
// World::load_all and the Harness: test/gcode_rt/scenarios unless set. Set it once, before the first load (probe mode
// of gcode_rt_diff: --synthetic --dir DIR). The ctx files are cached by name.
void set_scenarios_dir(const std::string& dir);
std::string scenarios_dir();

struct ScenarioRun {
    std::vector<json> events;
    size_t depth_after = 0;
    bool busy_after = false;
    // the macro store after the last job (empty for a world without a cfg)
    std::vector<std::string> in_script_after;  // sections whose in_script is still set
    std::map<std::string, std::vector<std::pair<std::string, std::string>>> vars_after;  // section -> kj_repr per variable
    size_t max_frames = 0;    // high-water mark of the runner's frame depth
    int max_macro_depth = 0;  // high-water mark of nested macro calls (Observer::macro enter minus exit)
};

class RecordingHost;

// The inputs of the RatOS world (host/test/ratos/golden): the whole config set as macros_raw.json and the recorded
// contexts. A scenario of that world names its context in its `ctx` key, and its world has no cfg of its own.
struct RatosInputs {
    json macros_raw;
    std::map<std::string, json> ctxs;  // "cold", "ready", "printing" -> the `printer` tree (tuples tagged)
    std::vector<MacroSpec> specs;
    std::vector<DelayedSpec> delayed;
    // reads macros_raw.json and ctx_<name>.json from `golden_dir`; throws std::runtime_error
    static RatosInputs load(const std::string& golden_dir);
};

// How a scenario's runtime is built beyond the world's own spec
struct HarnessOptions {
    const RatosInputs* ratos = nullptr;  // macros and contexts of the RatOS world instead of scenarios/
    bool effects_off = false;            // every command of the effects table has no ops (streams_noeffects.jsonl)
    RenderStats* render_stats = nullptr; // see MacroStore::set_render_stats
};

// The one template cache of the process: a template is compiled once, whatever scenario needs it
TemplateCache& scenario_template_cache();

// One scenario's runtime, for tests that need to drive the runner by hand (jobs, ticks) instead of through
// run_scenario. Not copyable.
class Harness {
public:
    Harness(const json& scenario, const World& world, const ChaosConfig& chaos, const HarnessOptions& opts = {});
    ~Harness();
    Harness(const Harness&) = delete;
    Harness& operator=(const Harness&) = delete;

    GCodeRuntime& runtime() { return *rt_; }
    RecordingHost& host() { return *host_; }
    const std::vector<json>& events() const;
    EffectsTable& effects() { return effects_; }
    // the macro store of a world with a cfg, else nullptr
    MacroStore* macros() { return macros_.get(); }
    // {"kind":"console"|"script","text"}: submits a root job whose completion emits the `job` event.
    // {"kind":"advance","to"} and {"kind":"fire","timer"} are timer jobs: they run to the end inside this call (see
    // advance_timers) and need an idle runner; they throw std::runtime_error otherwise.
    void submit_job(const json& job);
    // True for the job kinds that run synchronously (advance, fire): run_scenario lets the runner go idle before them
    static bool is_timer_job(const json& job);
    // Python's World.advance: every timer due at or before `to` is started in wake order (ties by registration order)
    // with the clock at its wake time, and the runner is ticked to idle after each; then the clock is max(clock, to).
    void advance_timers(double to);
    // Python's World.fire: the timer of `section` runs at the current clock whatever its wake time
    void fire_timer(const std::string& section);
    // one tick with a budget drawn from the chaos config. The host clock is not touched: chaos never changes it.
    void tick();
    bool busy() const;
    int max_macro_depth() const;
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
    StatusRegistry status_;
    std::unique_ptr<MacroStore> macros_;
    double tick_time_ = 0.0;  // what the runner is told as `now`; the host clock (RecordingHost::clock) is separate
};

// Runs every job of the scenario to the end (the jobs are submitted per the chaos config), then `final`.
ScenarioRun run_scenario(const json& scenario, const World&, ChaosConfig, const HarnessOptions& = {});

// Replays scenario `id` of scenarios.json and compares with expected/<id>.jsonl; it also fails when the runner is
// not idle afterwards (depth_after != 0 or busy_after: the post-scenario state check of design section 9).
StreamDiff check_scenario(const std::string& id, ChaosConfig);

// The macros of a macros_raw.json (expected/<world>.macros_raw.json, written by the oracle) as MacroSpecs, in config
// order. `delayed` entries are read by delayed_specs.
std::vector<MacroSpec> macro_specs(const json& macros_raw);
// The [delayed_gcode] sections of a macros_raw.json, in config order
std::vector<DelayedSpec> delayed_specs(const json& macros_raw);
// The "order" of a macros_raw.json (section names of both kinds in config order; empty when the file has none, as the
// RatOS file) and the loading of the two lists in that order (macros, then delayed ones, without an order).
std::vector<std::string> raw_order(const json& macros_raw);
void load_in_order(MacroStore& store, const std::vector<MacroSpec>& specs, const std::vector<DelayedSpec>& delayed,
                   const std::vector<std::string>& order);

// What loading a config does (the cases of config_errors.json): the macros of `macros_raw` are loaded into the world
// `bare` and the runtime is connected. stage is "load" or "connect" when a ConfigError came, with its what() in
// `error`; stage is empty when nothing failed.
struct ConfigCaseResult {
    std::string stage, error;
};
ConfigCaseResult run_config_case(const json& macros_raw, const std::vector<std::string>& natives = {});
// One record of expected/config_errors.json ({id, stage, error, raw}) against what the runtime does with its `raw`:
// "" when the stage and the error text agree, else a description of the difference. A text stored cut after ": "
// carries Python's own reason (Decision 6d): only the part up to the cut is compared, and the runtime must give some
// reason after it. A text stored cut after " already registered (" (a dict of function objects) is compared up to it.
std::string check_config_case(const json& record);

// The recorder rule: every command of the effects table (unless skip_global) and of the world's effects_extra and
// recorders, except the names a macro of the world's cfg renames to (they get their entry at connect).
// `natives` stay registered although a macro renames onto them (config-error cases: "rename target already exists").
std::vector<std::string> recorder_names(const EffectsTable& base, const World&, const std::set<std::string>& rename_targets,
                                        const std::vector<std::string>& natives = {});

}  // namespace ph::gc::testkit
