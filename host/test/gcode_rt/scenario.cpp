// SPDX-License-Identifier: GPL-3.0-only
#include "scenario.h"

#include "recording_host.h"

#include "json_bridge.h"

#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace ph::gc::testkit {

namespace {

std::string& scen_dir_override() {
    static std::string dir;
    return dir;
}

std::string scen_path(const std::string& rel) {
    if (!scen_dir_override().empty()) return scen_dir_override() + "/" + rel;
    return hostsrc_path("test/gcode_rt/scenarios/" + rel);
}

json load_json_file(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot open " + path);
    return json::parse(f);
}

const EffectsTable& base_effects() {
    static const EffectsTable t = EffectsTable::load(hostsrc_path("tools/ratos_oracle/effects.json"));
    return t;
}

const json& ctx_file(const std::string& name) {
    static std::map<std::string, json> cache;
    auto it = cache.find(name);
    if (it == cache.end()) it = cache.emplace(name, load_json_file(scen_path(name))).first;
    return it->second;
}

void set_path(json& root, const std::string& path, const json& value) {
    json* node = &root;
    size_t pos = 0;
    for (;;) {
        size_t slash = path.find('/', pos);
        std::string key = path.substr(pos, slash == std::string::npos ? std::string::npos : slash - pos);
        if (slash == std::string::npos) {
            (*node)[key] = value;
            return;
        }
        json& nxt = (*node)[key];
        if (!nxt.is_object()) nxt = json::object();
        node = &nxt;
        pos = slash + 1;
    }
}

}  // namespace

// One cache for every scenario run of the process: a template is compiled once.
TemplateCache& scenario_template_cache() {
    static TemplateCache cache;
    return cache;
}

RatosInputs RatosInputs::load(const std::string& golden_dir) {
    RatosInputs in;
    in.macros_raw = load_json_file(golden_dir + "/macros_raw.json");
    in.specs = macro_specs(in.macros_raw);
    in.delayed = delayed_specs(in.macros_raw);
    for (const char* name : {"cold", "ready", "printing"})
        in.ctxs[name] = load_json_file(golden_dir + "/ctx_" + name + ".json").at("printer");
    return in;
}

std::vector<MacroSpec> macro_specs(const json& macros_raw) {
    std::vector<MacroSpec> out;
    for (const json& m : macros_raw.at("macros")) {
        MacroSpec s;
        s.section = m.at("section").get<std::string>();
        s.gcode = m.at("gcode").get<std::string>();
        for (const json& v : m.at("variables")) s.variables.emplace_back(v.at(0).get<std::string>(), v.at(1).get<std::string>());
        if (!m.at("rename_existing").is_null()) s.rename_existing = m.at("rename_existing").get<std::string>();
        s.description = m.at("description").get<std::string>();
        out.push_back(std::move(s));
    }
    return out;
}

std::vector<DelayedSpec> delayed_specs(const json& macros_raw) {
    std::vector<DelayedSpec> out;
    for (const json& d : macros_raw.at("delayed")) {
        DelayedSpec s;
        s.section = d.at("section").get<std::string>();
        s.gcode = d.at("gcode").get<std::string>();
        s.initial_duration = d.at("initial_duration").get<double>();
        out.push_back(std::move(s));
    }
    return out;
}

std::vector<std::string> raw_order(const json& macros_raw) {
    std::vector<std::string> out;
    if (macros_raw.contains("order"))
        for (const json& s : macros_raw.at("order")) out.push_back(s.get<std::string>());
    return out;
}

void load_in_order(MacroStore& store, const std::vector<MacroSpec>& specs, const std::vector<DelayedSpec>& delayed,
                   const std::vector<std::string>& order) {
    if (order.empty()) {  // the RatOS file has no order: every gcode_macro, then every delayed_gcode
        for (const MacroSpec& m : specs) store.load_macro(m);
        for (const DelayedSpec& d : delayed) store.load_delayed(d);
        return;
    }
    for (const std::string& section : order) {
        bool found = false;
        for (const MacroSpec& m : specs)
            if (m.section == section) { store.load_macro(m); found = true; break; }
        if (found) continue;
        for (const DelayedSpec& d : delayed)
            if (d.section == section) { store.load_delayed(d); found = true; break; }
        if (!found) throw std::runtime_error("macros_raw order names an unknown section: " + section);
    }
}

World World::from_json(const std::string& name, const json& spec) {
    World w;
    w.name = name;
    if (spec.contains("cfg") && !spec.at("cfg").is_null()) w.cfg = spec.at("cfg").get<std::string>();
    w.ctx = spec.at("ctx").get<std::string>();
    for (const json& r : spec.value("recorders", json::array())) w.recorders.push_back(r.get<std::string>());
    w.effects_extra = spec.value("effects_extra", json::object());
    w.skip_global = spec.value("skip_global", false);
    return w;
}

void set_scenarios_dir(const std::string& dir) {
    std::string d = dir;
    while (d.size() > 1 && d.back() == '/') d.pop_back();
    scen_dir_override() = d;
}

std::string scenarios_dir() {
    return scen_dir_override().empty() ? hostsrc_path("test/gcode_rt/scenarios") : scen_dir_override();
}

std::map<std::string, World> World::load_all() {
    std::map<std::string, World> out;
    json j = load_json_file(scen_path("worlds.json"));
    for (auto it = j.begin(); it != j.end(); ++it) out.emplace(it.key(), from_json(it.key(), it.value()));
    return out;
}

std::vector<std::string> recorder_names(const EffectsTable& base, const World& world,
                                        const std::set<std::string>& rename_targets,
                                        const std::vector<std::string>& natives) {
    EffectsTable t = base;
    if (world.skip_global) t.commands = json::object();
    t.add_extra(world.effects_extra);
    std::vector<std::string> names = t.names();
    for (const std::string& r : world.recorders) {
        bool have = false;
        for (const std::string& n : names) have = have || n == r;
        if (!have) names.push_back(r);
    }
    for (const std::string& n : natives) {
        bool have = false;
        for (const std::string& m : names) have = have || m == n;
        if (!have) names.push_back(n);
    }
    std::vector<std::string> out;
    for (const std::string& n : names) {
        bool native = false;
        for (const std::string& m : natives) native = native || m == n;
        if (native || !rename_targets.count(n)) out.push_back(n);
    }
    return out;
}

Harness::Harness(const json& scenario, const World& world, const ChaosConfig& chaos, const HarnessOptions& opts)
    : scenario_(scenario) {
    const EffectsTable& base = base_effects();
    effects_ = base;
    if (world.skip_global) effects_.commands = json::object();
    effects_.add_extra(world.effects_extra);
    if (opts.effects_off)
        for (auto it = effects_.commands.begin(); it != effects_.commands.end(); ++it) it.value() = json::array();
    json ctx = opts.ratos ? opts.ratos->ctxs.at(scenario.at("ctx").get<std::string>()) : ctx_file(world.ctx).at("printer");
    if (scenario.contains("ctx_patch"))
        for (auto it = scenario.at("ctx_patch").begin(); it != scenario.at("ctx_patch").end(); ++it)
            set_path(ctx, it.key(), it.value());
    state_ = EffectsState::from_ctx(ctx);
    initial_status_ = state_.status;
    if (scenario.contains("injections")) injections_ = scenario.at("injections");

    host_ = std::make_unique<RecordingHost>(effects_.constants, chaos);
    host_->clock = scenario.value("start", 1000.0);
    rt_ = std::make_unique<GCodeRuntime>(*host_, host_.get());

    // the world's cfg, as the oracle exported it
    std::vector<MacroSpec> specs;
    std::vector<DelayedSpec> delayed;
    std::set<std::string> rename_targets;
    std::vector<std::string> section_order;
    if (opts.ratos) {
        specs = opts.ratos->specs;
        delayed = opts.ratos->delayed;
    } else if (world.cfg) {
        json raw = load_json_file(scen_path("expected/" + world.name + ".macros_raw.json"));
        specs = macro_specs(raw);
        delayed = delayed_specs(raw);
        section_order = raw_order(raw);
    }
    if (opts.ratos || world.cfg) {
        for (const MacroSpec& m : specs)
            if (m.rename_existing) rename_targets.insert(*m.rename_existing);
    }
    // recorders first, then the macros (the oracle registers them in this order), then connect
    for (const std::string& name : recorder_names(base, world, rename_targets))
        rt_->registry().register_command(name, [this](GCodeCommand& g) { return recorder(g); });
    if (opts.ratos || world.cfg) {
        macros_ = std::make_unique<MacroStore>(*rt_, status_, &scenario_template_cache());
        macros_->set_render_stats(opts.render_stats);
        // printer.gcode: GCodeDispatch.get_status (gcode.py:165-174), {"commands": {name: {"help": text}}} over the
        // active command table in registration order, a help only for a command that was registered with one. Read live:
        // Klipper rebuilds status_commands at every registration, take and ready/shutdown change, so this is the same
        status_.add("gcode", [this](double) -> jinja::value {
            json commands = json::object();
            const CommandRegistry& reg = rt_->registry();
            for (const std::string& name : reg.names_in_order()) {
                json entry = json::object();
                const Entry* e = reg.find(name);
                if (e && e->help) entry["help"] = *e->help;
                commands[name] = std::move(entry);
            }
            return json_to_value(json{{"commands", std::move(commands)}});
        });
        // every ctx object that a macro does not own: printer.<name> is the ctx tree as it is when the render reads it
        // (the recorders change it). `gcode_macro` is an object of Klipper's that has no status. An object named
        // "gcode_macro X" for which the config set has no macro X is served from the tree, as the oracle does
        // (runtime_oracle.py: printer.objects[name] = StatusObject for every ctx name not already an object); a real
        // macro's own object is registered by the macro store and answers first.
        status_.add_prefix("", [this](const std::string& name, double) -> jinja::value {
            if (name == "gcode" || name == "gcode_macro") return jinja::value();  // gcode: served above
            if (!state_.status.is_object() || !state_.status.contains(name)) return jinja::value();
            return json_to_value(state_.status.at(name));
        });
        load_in_order(*macros_, specs, delayed, section_order);
        if (scenario.contains("overrides") && !scenario.at("overrides").empty()) {
            std::map<std::string, std::map<std::string, std::string>> by_section;
            for (auto sec = scenario.at("overrides").begin(); sec != scenario.at("overrides").end(); ++sec)
                for (auto v = sec.value().begin(); v != sec.value().end(); ++v)
                    by_section[sec.key()][v.key()] = v.value().get<std::string>();
            macros_->apply_overrides(by_section);
        }
    }
    rt_->connect();
    if (scenario.value("ready", true)) rt_->set_ready();
}

Harness::~Harness() = default;

const std::vector<json>& Harness::events() const { return host_->events; }

Step Harness::recorder(GCodeCommand& g) {
    const std::string name = g.command();
    counts_[name]++;
    counts_["*"]++;
    for (size_t i = 0; i < injections_.size(); i++) {
        if (fired_.count(i)) continue;
        const json& inj = injections_[i];
        const std::string target = inj.at("cmd").get<std::string>();
        int n = counts_[target == "*" ? "*" : name];
        if ((target == "*" || target == name) && n == inj.at("nth").get<int>()) {
            fired_.insert(i);
            host_->emit(json{{"e", "inject"}, {"cmd", name}, {"nth", inj.at("nth")}});
            if (inj.value("kind", std::string("command")) == "internal")
                throw std::logic_error(inj.value("message", std::string("injected internal error")));
            if (host_->chaos().wait_fail_injections) {
                // the same failure, delivered by a wait that fails instead of a throw
                host_->arm_wait_failure(inj.at("message").get<std::string>());
                Wait w;
                w.kind = Wait::Until;
                return Step::wait_for(w);
            }
            throw CommandError(inj.at("message").get<std::string>());
        }
    }
    EffectResult r = apply_effects(effects_, state_, g);
    json params = json::array();
    for (const auto& kv : g.params().items()) params.push_back(json::array({kv.first, kv.second}));
    host_->emit(json{{"e", "cmd"},
                     {"cmd", name},
                     {"line", g.commandline()},
                     {"raw", g.rawparams()},
                     {"params", params},
                     {"depth", host_->macro_depth},
                     {"fx", r.fx}});
    if (r.script) {
        FrameOpts o;
        if (r.script_catch) {
            o.catch_errors = true;
            RecordingHost* h = host_.get();
            o.on_caught = [h](const std::string& err) { h->emit(json{{"e", "caught"}, {"error", err}}); };
        }
        return Step::push(*r.script, o);
    }
    if (r.wait) {
        Wait w;
        w.kind = *r.wait;
        return Step::wait_for(w);
    }
    return Step::done();
}

bool Harness::is_timer_job(const json& job) {
    const std::string kind = job.at("kind").get<std::string>();
    return kind == "advance" || kind == "fire";
}

void Harness::advance_timers(double to) {
    if (busy()) throw std::runtime_error("advance with a busy runner");
    TimerList& timers = rt_->timers();
    const double orig_clock = host_->clock;
    // A timer that keeps re-arming within `to` is the oracle's 'a timer keeps re-arming' failure
    for (int rounds = 0;; rounds++) {
        if (rounds >= 100000) throw std::runtime_error("advance: a timer keeps re-arming");
        std::optional<double> wake = timers.next_due(to);
        if (!wake) break;
        host_->clock = *wake;
        if (!timers.start_due(to)) break;
        long guard = 0;
        while (busy() || timers.any_running()) {
            tick();
            if (++guard > 2000000) throw std::runtime_error("advance: a timer script did not finish");
        }
    }
    host_->clock = std::max(orig_clock, to);
}

void Harness::fire_timer(const std::string& section) {
    if (busy()) throw std::runtime_error("fire with a busy runner");
    TimerList& timers = rt_->timers();
    const int handle = timers.find(section);
    if (handle < 0) throw std::runtime_error("fire: no timer '" + section + "'");
    timers.fire(handle, host_->clock);
    long guard = 0;
    while (busy() || timers.any_running()) {
        tick();
        if (++guard > 2000000) throw std::runtime_error("fire: the timer script did not finish");
    }
}

void Harness::submit_job(const json& job) {
    const std::string kind = job.at("kind").get<std::string>();
    if (kind == "advance") {
        advance_timers(job.at("to").get<double>());
        return;
    }
    if (kind == "fire") {
        fire_timer(job.at("timer").get<std::string>());
        return;
    }
    const std::string text = job.at("text").get<std::string>();
    RecordingHost* h = host_.get();
    JobDone done = [h, kind](const JobResult& r) {
        h->emit(json{{"e", "job"}, {"kind", kind}, {"ok", r.ok}, {"error", r.ok ? json(nullptr) : json(r.error)}});
    };
    if (kind == "console")
        rt_->runner().submit_console(text, done);
    else if (kind == "script")
        rt_->runner().submit_script(text, done);
    else
        throw std::runtime_error("job kind '" + kind + "' is not supported");
}

void Harness::tick() {
    tick_time_ += 0.001;
    rt_->runner().tick(tick_time_, host_->draw_budget());
}

int Harness::max_macro_depth() const { return host_->max_macro_depth; }

bool Harness::busy() const { return rt_->runner().busy(); }

void Harness::finish() {
    // vars: per macro section (sorted), the variables whose repr differs from the state at the start, sorted by name
    json vars = json::object();
    json in_script = json::array();
    if (macros_) {
        std::vector<std::string> secs = macros_->sections();
        std::sort(secs.begin(), secs.end());
        for (const std::string& sec : secs) {
            std::map<std::string, std::string> init;
            for (const auto& kv : macros_->default_reprs(sec)) init[kv.first] = kv.second;
            std::map<std::string, std::string> cur;
            for (const auto& kv : macros_->variable_reprs(sec)) cur[kv.first] = kv.second;
            json diff = json::object();
            for (const auto& kv : cur) {
                auto it = init.find(kv.first);
                if (it == init.end() || it->second != kv.second) diff[kv.first] = kv.second;
            }
            if (!diff.empty()) vars[sec] = diff;
            if (macros_->find(sec)->in_script) in_script.push_back(sec);
        }
    }
    host_->emit(json{{"e", "final"},
                     {"vars", vars},
                     {"status", status_diff(initial_status_, state_.status)},
                     {"idle", json{{"mutex_held", host_->mutex_held}, {"in_script", in_script}}}});
}

ScenarioRun run_scenario(const json& scenario, const World& world, ChaosConfig chaos, const HarnessOptions& opts) {
    Harness h(scenario, world, chaos, opts);
    const json& jobs = scenario.at("jobs");
    size_t next = 0;
    int delay = h.host().draw_submit_delay();
    bool done = false;
    for (long guard = 0; guard < 2000000 && !done; guard++) {
        if (next < jobs.size()) {
            if (delay <= 0) {
                // a timer job runs to the end in the middle of the job list: everything before it must be done first
                if (!Harness::is_timer_job(jobs[next]) || !h.busy()) {
                    h.submit_job(jobs[next++]);
                    delay = h.host().draw_submit_delay();
                }
            } else {
                delay--;
            }
        }
        h.tick();
        done = next >= jobs.size() && !h.busy();
    }
    if (!done) throw std::runtime_error("scenario " + scenario.value("id", std::string("?")) + " did not finish");
    ScenarioRun r;
    r.depth_after = h.runtime().runner().depth();
    r.busy_after = h.busy();
    r.max_frames = h.runtime().runner().max_depth_seen();
    r.max_macro_depth = h.max_macro_depth();
    if (MacroStore* ms = h.macros())
        for (const std::string& sec : ms->sections()) {
            r.vars_after[sec] = ms->variable_reprs(sec);
            if (ms->find(sec)->in_script) r.in_script_after.push_back(sec);
        }
    h.finish();
    r.events = h.events();
    return r;
}

StreamDiff check_scenario(const std::string& id, ChaosConfig chaos) {
    static const json scenarios = load_json_file(scen_path("scenarios.json"));
    static const std::map<std::string, World> worlds = World::load_all();
    for (const json& sc : scenarios) {
        if (sc.at("id").get<std::string>() != id) continue;
        ScenarioRun run = run_scenario(sc, worlds.at(sc.at("world").get<std::string>()), chaos);
        StreamDiff d = compare_streams(read_jsonl(scen_path("expected/" + id + ".jsonl")), run.events);
        if (d.same && (run.depth_after != 0 || run.busy_after))
            return StreamDiff{false, "runner not idle after the scenario: depth " + std::to_string(run.depth_after) +
                                         (run.busy_after ? ", busy" : "")};
        if (d.same && !run.in_script_after.empty())
            return StreamDiff{false, "macro still in_script after the scenario: " + run.in_script_after.front()};
        return d;
    }
    return StreamDiff{false, "no scenario " + id};
}

ConfigCaseResult run_config_case(const json& macros_raw, const std::vector<std::string>& natives) {
    const EffectsTable& base = base_effects();
    const World bare = World::load_all().at("bare");
    RecordingHost host(base.constants, ChaosConfig{});
    GCodeRuntime rt(host, &host);
    std::vector<MacroSpec> specs = macro_specs(macros_raw);
    std::vector<DelayedSpec> delayed = delayed_specs(macros_raw);
    std::set<std::string> rename_targets;
    for (const MacroSpec& m : specs)
        if (m.rename_existing) rename_targets.insert(*m.rename_existing);
    for (const std::string& name : recorder_names(base, bare, rename_targets, natives))
        rt.registry().register_command(name, [](GCodeCommand&) { return Step::done(); });
    StatusRegistry status;
    MacroStore store(rt, status);
    ConfigCaseResult r;
    try {
        load_in_order(store, specs, delayed, raw_order(macros_raw));
    } catch (const ConfigError& e) {
        r.stage = "load";
        r.error = e.what();
        return r;
    }
    try {
        rt.connect();
    } catch (const ConfigError& e) {
        r.stage = "connect";
        r.error = e.what();
    }
    return r;
}

std::string check_config_case(const json& c) {
    const std::string id = c.at("id").get<std::string>();
    std::vector<std::string> natives;
    for (const json& n : c.value("natives", json::array())) natives.push_back(n.get<std::string>());
    ConfigCaseResult r = run_config_case(c.at("raw"), natives);
    const std::string want_stage = c.at("stage").get<std::string>();
    const std::string want = c.at("error").get<std::string>();
    if (r.stage != want_stage) return id + ": stage '" + r.stage + "', want '" + want_stage + "'";
    const bool cut = want.size() >= 2 && want.compare(want.size() - 2, 2, ": ") == 0;
    // the duplicate-mux text holds a dict of Python function objects (gcode.py:158-161, an address): the expected text
    // is cut after " already registered (" (Decision 6d), ours has to start with it
    const std::string mark = " already registered (";
    const bool cut_dict = want.size() >= mark.size() && want.compare(want.size() - mark.size(), mark.size(), mark) == 0;
    if (cut_dict) {
        if (r.error.compare(0, want.size(), want) != 0) return id + ": error '" + r.error + "', want '" + want + "...'";
    } else if (cut) {
        if (r.error.compare(0, want.size(), want) != 0 || r.error.size() <= want.size())
            return id + ": error '" + r.error + "', want '" + want + "' and a reason after it";
    } else if (r.error != want) {
        return id + ": error '" + r.error + "', want '" + want + "'";
    }
    return "";
}

}  // namespace ph::gc::testkit
