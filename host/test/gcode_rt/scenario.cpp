// SPDX-License-Identifier: GPL-3.0-only
#include "scenario.h"

#include "recording_host.h"

#include <fstream>
#include <stdexcept>

namespace ph::gc::testkit {

namespace {

std::string scen_path(const std::string& rel) { return hostsrc_path("test/gcode_rt/scenarios/" + rel); }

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

std::map<std::string, World> World::load_all() {
    std::map<std::string, World> out;
    json j = load_json_file(scen_path("worlds.json"));
    for (auto it = j.begin(); it != j.end(); ++it) out.emplace(it.key(), from_json(it.key(), it.value()));
    return out;
}

std::vector<std::string> recorder_names(const EffectsTable& base, const World& world,
                                        const std::set<std::string>& rename_targets) {
    EffectsTable t = base;
    if (world.skip_global) t.commands = json::object();
    t.add_extra(world.effects_extra);
    std::vector<std::string> names = t.names();
    for (const std::string& r : world.recorders) {
        bool have = false;
        for (const std::string& n : names) have = have || n == r;
        if (!have) names.push_back(r);
    }
    std::vector<std::string> out;
    for (const std::string& n : names)
        if (!rename_targets.count(n)) out.push_back(n);
    return out;
}

Harness::Harness(const json& scenario, const World& world, const ChaosConfig& chaos) : scenario_(scenario) {
    if (world.cfg) throw std::runtime_error("a world with a cfg needs the macro store (Task 16)");
    const EffectsTable& base = base_effects();
    effects_ = base;
    if (world.skip_global) effects_.commands = json::object();
    effects_.add_extra(world.effects_extra);
    json ctx = ctx_file(world.ctx).at("printer");
    if (scenario.contains("ctx_patch"))
        for (auto it = scenario.at("ctx_patch").begin(); it != scenario.at("ctx_patch").end(); ++it)
            set_path(ctx, it.key(), it.value());
    state_ = EffectsState::from_ctx(ctx);
    initial_status_ = state_.status;
    if (scenario.contains("injections")) injections_ = scenario.at("injections");

    host_ = std::make_unique<RecordingHost>(effects_.constants, chaos);
    host_->clock = scenario.value("start", 1000.0);
    rt_ = std::make_unique<GCodeRuntime>(*host_, host_.get());
    for (const std::string& name : recorder_names(base, world, {}))
        rt_->registry().register_command(name, [this](GCodeCommand& g) { return recorder(g); });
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

void Harness::submit_job(const json& job) {
    const std::string kind = job.at("kind").get<std::string>();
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
        throw std::runtime_error("job kind '" + kind + "' is not supported yet");
}

void Harness::tick() {
    host_->clock += 0.001;
    rt_->runner().tick(host_->clock, host_->draw_budget());
}

bool Harness::busy() const { return rt_->runner().busy(); }

void Harness::finish() {
    host_->emit(json{{"e", "final"},
                     {"vars", json::object()},
                     {"status", status_diff(initial_status_, state_.status)},
                     {"idle", json{{"mutex_held", host_->mutex_held}, {"in_script", json::array()}}}});
}

ScenarioRun run_scenario(const json& scenario, const World& world, ChaosConfig chaos) {
    Harness h(scenario, world, chaos);
    const json& jobs = scenario.at("jobs");
    size_t next = 0;
    int delay = h.host().draw_submit_delay();
    bool done = false;
    for (long guard = 0; guard < 2000000 && !done; guard++) {
        if (next < jobs.size()) {
            if (delay <= 0) {
                h.submit_job(jobs[next++]);
                delay = h.host().draw_submit_delay();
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
        return d;
    }
    return StreamDiff{false, "no scenario " + id};
}

}  // namespace ph::gc::testkit
