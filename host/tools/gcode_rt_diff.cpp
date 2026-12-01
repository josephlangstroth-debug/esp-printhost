// SPDX-License-Identifier: GPL-3.0-only
// gcode_rt_diff: the differential tool and scoreboard of the macro runtime (docs/dev/macro-runtime-scoreboard.md).
// It replays scenarios against ph_gcode_rt and compares the event streams with the ones Klipper's own GCodeDispatch
// and GCodeMacro produced under CPython (host/tools/ratos_oracle/runtime_oracle.py).
//
//   gcode_rt_diff <golden-dir> [--id ID] [--macro NAME] [--family case|fault|perturb] [--effects-off] [--show N]
//                 [--chaos SEEDS [--chaos-all]] [--summary-json FILE]
//   gcode_rt_diff --synthetic [--chaos SEEDS [--chaos-all]]     the committed scenarios of test/gcode_rt/scenarios
//   gcode_rt_diff ... --progress                                 print "running ID" to stderr before each scenario
//                 (a crash, which no handler catches, then names the scenario that caused it; --id ID isolates it)
//   gcode_rt_diff --synthetic --dir DIR [...]                   probe mode: the same loader and comparison on a
//                 scratch directory laid out like test/gcode_rt/scenarios, goldens written by
//                 `runtime_oracle.py --probe DIR` (host/tools/ratos_oracle/README.md, "Probe mode"). Per mismatching
//                 scenario it prints the index and kind of the first differing event and both events. A directory with
//                 expected/config_errors.json also has its config-error cases compared (stage and message).
//
// <golden-dir> is host/test/ratos/golden (scenarios.json, macros_raw.json, ctx_*.json, streams*.jsonl; generated,
// RatOS-derived, never committed). --effects-off runs the runtime with every effect op disabled and compares with
// streams_noeffects.jsonl. After each scenario the state of design section 9 is checked: runner depth 0 and idle, no
// macro still in_script, and no leak (the live bytes of tools/alloc_count.h after the scenario's runtime and macro
// store are destroyed equal those before they were built). --chaos S replays seeds 1..S over a sample (scenario
// index modulo 10 equals seed modulo 10); --chaos-all replays every scenario at every seed.
// Output on the terminal contains macro names, counts and event text of mismatches: never paste it into a
// committed file. Exit status 0 only when there are no mismatches, no state violations, no leaks and chaos agrees.
#include "alloc_count.h"
#include "scenario.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace ph::gc;
using namespace ph::gc::testkit;

namespace {

struct Scn {
    json sc;
    std::string id, family, macro;
    const World* world = nullptr;
};

struct Outcome {
    bool same = false;
    bool violation = false;
    std::string violation_text;
    size_t index = 0;
    std::string description;
    std::string cause;
    ScenarioRun run;
};

json load_json(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot open " + path);
    return json::parse(f);
}

// the macro a scenario is about, from its id: "NAME|ctx|label", "fault:NAME:ctx:n", "perturb:NAME:ctx:seed"
std::string macro_of(const std::string& id, const std::string& family) {
    if (family == "case") return id.substr(0, id.find('|'));
    if (family == "fault" || family == "perturb") {
        size_t a = id.find(':');
        if (a == std::string::npos) return id;
        size_t b = id.find(':', a + 1);
        return id.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1);
    }
    return id;
}

// digits collapsed and cut, so that causes group
std::string squash(std::string t, size_t n = 70) {
    for (char& c : t)
        if (c >= '0' && c <= '9') c = '#';
    for (char& c : t)
        if (c == '\n') c = ' ';
    if (t.size() > n) t = t.substr(0, n) + "...";
    return t;
}

std::string kind_of(const json* ev) {
    if (!ev) return "<missing>";
    if (ev->is_object() && ev->contains("e") && (*ev)["e"].is_string()) return (*ev)["e"].get<std::string>();
    return "?";
}

// kind of the first differing event plus what differs in it
std::string cause_of(const std::vector<json>& golden, const std::vector<json>& got, size_t i) {
    const json* g = i < golden.size() ? &golden[i] : nullptr;
    const json* h = i < got.size() ? &got[i] : nullptr;
    std::string c = kind_of(g);
    if (kind_of(g) != kind_of(h)) return c + " vs " + kind_of(h);
    if (!g) return c;
    auto norm = [](const json& v) { return v.is_string() ? json(normalize_message(v.get<std::string>())) : v; };
    std::string what;
    for (auto it = g->begin(); it != g->end(); ++it) {
        if (h->contains(it.key()) && strict_equal(norm(it.value()), norm((*h)[it.key()]))) continue;
        what += (what.empty() ? "" : ",") + it.key();
        if (it.key() == "text" || it.key() == "error" || it.key() == "line")
            what += "{" + squash(it.value().is_string() ? it.value().get<std::string>() : it.value().dump()) + "}";
    }
    for (auto it = h->begin(); it != h->end(); ++it)
        if (!g->contains(it.key())) what += (what.empty() ? "" : ",") + std::string("+") + it.key();
    return c + " [" + what + "]";
}

struct Context {
    bool synthetic = false;
    const RatosInputs* ratos = nullptr;
    bool effects_off = false;
    RenderStats* stats = nullptr;
    std::map<std::string, World> worlds;
};

Outcome run_one(const Context& cx, const Scn& s, const std::vector<json>& golden, ChaosConfig chaos) {
    Outcome o;
    HarnessOptions opts;
    opts.ratos = cx.ratos;
    opts.effects_off = cx.effects_off;
    opts.render_stats = cx.stats;
    o.run = run_scenario(s.sc, *s.world, chaos, opts);
    StreamDiff d = compare_streams(golden, o.run.events);
    o.same = d.same;
    o.index = d.index;
    o.description = d.description;
    if (!d.same) o.cause = cause_of(golden, o.run.events, d.index);
    if (o.run.depth_after != 0 || o.run.busy_after) {
        o.violation = true;
        o.violation_text = "runner not idle: depth " + std::to_string(o.run.depth_after) + (o.run.busy_after ? ", busy" : "");
    } else if (!o.run.in_script_after.empty()) {
        o.violation = true;
        o.violation_text = "still in_script: " + o.run.in_script_after.front();
    }
    return o;
}

// Bytes still allocated by one scenario run after its runtime, store and events are gone. Run it only after a run
// of the same scenario (that one fills the template cache and every lazy static).
long leaked_bytes(const Context& cx, const Scn& s) {
    HarnessOptions opts;
    opts.ratos = cx.ratos;
    opts.effects_off = cx.effects_off;
    const size_t before = ac_live();
    try {
        ScenarioRun r = run_scenario(s.sc, *s.world, ChaosConfig{}, opts);
        (void)r;
    } catch (const std::exception&) {
        return 0;  // already reported by the run before it
    }
    return static_cast<long>(ac_live()) - static_cast<long>(before);
}

ChaosConfig chaos_for(uint32_t seed) {
    ChaosConfig c;
    c.seed = seed;
    c.max_wait_ticks = 5;
    c.budget_min = 1;
    c.budget_max = 60;
    c.max_submit_delay = 5;
    c.wait_fail_injections = true;
    return c;
}

struct Cause {
    size_t count = 0;
    std::set<std::string> macros;
    std::vector<std::string> examples;  // descriptions of the first --show scenarios
    std::vector<std::string> ids;
};

struct Totals {
    size_t scenarios = 0, match = 0, mismatch = 0, violations = 0, leaks = 0;
};

// The self-test: a copy of a scenario's golden with one event corrupted must be reported as exactly one mismatch, at
// that event's index. The committed scenarios use bare_simple. A probe directory (scenarios its author just wrote, some
// of which may throw or differ, which is what a probe is for) uses the first scenario of `candidates` that runs without
// an exception, matches its golden and has at least two events; one that does not qualify is passed over. If none
// qualifies, the corrupted copy is made from the run's own stream of the first candidate that runs at all, which still
// proves that the comparison sees a corrupted event (the golden is then not what is under test).
bool self_test(const Context& cx, const std::vector<const Scn*>& candidates, const std::map<std::string, std::vector<json>>& goldens,
               const std::string& want) {
    auto check = [&](const Scn& s, std::vector<json> golden, const char* what) {
        const size_t idx = golden.size() / 2;
        golden[idx]["corrupted"] = true;
        Outcome bad = run_one(cx, s, golden, ChaosConfig{});
        size_t mismatches = bad.same ? 0 : 1;
        if (mismatches != 1 || bad.index != idx) {
            printf("self-test: FAILED, corrupted event %zu: mismatch %zu, reported index %zu\n", idx, mismatches, bad.index);
            return false;
        }
        printf("self-test: ok (%s %s, corrupted event %zu of %zu reported as mismatch 1 at index %zu)\n", what, s.id.c_str(),
               idx, golden.size(), bad.index);
        return true;
    };
    const Scn* own = nullptr;
    std::vector<json> own_events;
    for (const Scn* s : candidates) {
        if (!want.empty() && s->id != want) continue;
        Outcome clean;
        try {
            clean = run_one(cx, *s, goldens.at(s->id), ChaosConfig{});
        } catch (const std::exception&) {
            continue;  // a scenario that throws is a finding of the run below, not a reason to stop here
        }
        if (!own && clean.run.events.size() >= 2) {
            own = s;
            own_events = clean.run.events;
        }
        if (!clean.same) {
            if (!want.empty()) {
                printf("self-test: FAILED, the uncorrupted golden of %s does not match\n", want.c_str());
                return false;
            }
            continue;
        }
        if (goldens.at(s->id).size() < 2) continue;
        return check(*s, goldens.at(s->id), "golden of");
    }
    if (want.empty() && own) return check(*own, own_events, "own stream of");
    printf("self-test: FAILED, no scenario %s\n", want.empty() ? "that runs with two events" : want.c_str());
    return false;
}

}  // namespace

int main(int argc, char** argv) {
    std::string dir, probe_dir, only_id, only_macro, only_family, summary_json;
    bool synthetic = false, effects_off = false, chaos_all = false, progress = false;
    int show = 0, chaos_seeds = 0;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto need = [&]() -> std::string {
            if (i + 1 >= argc) {
                fprintf(stderr, "%s needs a value\n", a.c_str());
                exit(2);
            }
            return argv[++i];
        };
        if (a == "--synthetic") synthetic = true;
        else if (a == "--dir") probe_dir = need();
        else if (a == "--id") only_id = need();
        else if (a == "--macro") only_macro = need();
        else if (a == "--family") only_family = need();
        else if (a == "--effects-off") effects_off = true;
        else if (a == "--show") show = atoi(need().c_str());
        else if (a == "--chaos") chaos_seeds = atoi(need().c_str());
        else if (a == "--chaos-all") chaos_all = true;
        else if (a == "--progress") progress = true;
        else if (a == "--summary-json") summary_json = need();
        else if (!a.empty() && a[0] != '-' && dir.empty()) dir = a;
        else {
            fprintf(stderr,
                    "usage: gcode_rt_diff <golden-dir> [--id ID] [--macro NAME] [--family case|fault|perturb] "
                    "[--effects-off] [--show N] [--chaos SEEDS [--chaos-all]] [--summary-json FILE] [--progress]\n"
                    "       gcode_rt_diff --synthetic [--dir DIR] [--id ID] [--progress] [--chaos SEEDS [--chaos-all]]\n");
            return 2;
        }
    }
    if (!synthetic && dir.empty()) {
        fprintf(stderr, "gcode_rt_diff: give a golden dir or --synthetic\n");
        return 2;
    }
    if (!probe_dir.empty() && !synthetic) {
        fprintf(stderr, "--dir DIR goes with --synthetic\n");
        return 2;
    }
    if (synthetic && effects_off) {
        fprintf(stderr, "--effects-off needs the RatOS goldens (streams_noeffects.jsonl)\n");
        return 2;
    }

    Context cx;
    cx.synthetic = synthetic;
    cx.effects_off = effects_off;
    RenderStats stats;
    cx.stats = &stats;
    RatosInputs ratos;
    std::vector<Scn> scns;
    std::map<std::string, std::vector<json>> golden;  // id -> events
    std::map<std::string, std::string> bad_golden;    // id -> why the golden stream could not be read (synthetic)
    World ratos_world;
    try {
        if (synthetic) {
            if (!probe_dir.empty()) set_scenarios_dir(probe_dir);
            cx.worlds = World::load_all();
            json scs = load_json(scenarios_dir() + "/scenarios.json");
            for (const json& sc : scs) {
                Scn s;
                s.sc = sc;
                s.id = sc.at("id").get<std::string>();
                s.family = "synthetic";
                s.macro = s.id;
                auto wit = cx.worlds.find(sc.at("world").get<std::string>());
                if (wit == cx.worlds.end())
                    throw std::runtime_error("scenario " + s.id + ": unknown world " + sc.at("world").get<std::string>());
                s.world = &wit->second;
                // one unreadable golden is that scenario's mismatch, not the end of the whole directory
                try {
                    golden[s.id] = read_jsonl(scenarios_dir() + "/expected/" + s.id + ".jsonl");
                } catch (const std::exception& e) {
                    golden[s.id] = {};
                    bad_golden[s.id] = e.what();
                }
                scns.push_back(std::move(s));
            }
        } else {
            ratos = RatosInputs::load(dir);
            cx.ratos = &ratos;
            ratos_world.name = "ratos";
            json scs = load_json(dir + "/scenarios.json");
            for (const json& sc : scs) {
                Scn s;
                s.sc = sc;
                s.id = sc.at("id").get<std::string>();
                s.family = sc.at("family").get<std::string>();
                s.macro = macro_of(s.id, s.family);
                s.world = &ratos_world;
                scns.push_back(std::move(s));
            }
            for (const json& rec : read_jsonl(dir + (effects_off ? "/streams_noeffects.jsonl" : "/streams.jsonl"))) {
                std::vector<json> ev;
                for (const json& e : rec.at("events")) ev.push_back(e);
                golden[rec.at("id").get<std::string>()] = std::move(ev);
            }
        }
    } catch (const std::exception& e) {
        fprintf(stderr, "gcode_rt_diff: %s\n", e.what());
        return 2;
    }

    // the selection
    std::vector<size_t> sel;
    for (size_t i = 0; i < scns.size(); i++) {
        const Scn& s = scns[i];
        if (!only_id.empty() && s.id != only_id) continue;
        if (!only_macro.empty() && s.macro != only_macro) continue;
        if (!only_family.empty() && s.family != only_family) continue;
        sel.push_back(i);
    }
    if (sel.empty()) {
        fprintf(stderr, "gcode_rt_diff: no scenario selected\n");
        return 2;
    }

    if (synthetic) {
        // committed scenarios: bare_simple whatever is selected; a probe directory: the selected scenarios
        std::vector<const Scn*> cand;
        for (size_t i : sel) cand.push_back(&scns[i]);
        if (probe_dir.empty())
            for (const Scn& s : scns) cand.push_back(&s);
        if (!self_test(cx, cand, golden, probe_dir.empty() ? "bare_simple" : "")) return 1;
    }

    // ---- the main pass
    std::map<std::string, Totals> per_family;
    Totals total;
    std::map<std::string, Cause> causes;
    std::vector<std::string> violation_lines, leak_lines;
    std::vector<bool> main_match(sel.size(), false);  // by position in sel
    size_t max_frames = 0;
    int max_chain = 0;
    std::string frames_holder, chain_holder;
    const auto t0 = std::chrono::steady_clock::now();
    for (size_t k = 0; k < sel.size(); k++) {
        const Scn& s = scns[sel[k]];
        auto git = golden.find(s.id);
        if (git == golden.end()) {
            fprintf(stderr, "gcode_rt_diff: no golden stream for %s\n", s.id.c_str());
            return 2;
        }
        Outcome o;
        if (progress) {
            fprintf(stderr, "running %s\n", s.id.c_str());
            fflush(stderr);
        }
        try {
            auto bad = bad_golden.find(s.id);
            if (bad != bad_golden.end()) {
                o.same = false;
                o.cause = "golden stream unreadable";
                o.description = "golden stream unreadable: " + bad->second + "\n";
                printf("MISMATCH %s: golden stream unreadable: %s\n", s.id.c_str(), bad->second.c_str());
            } else {
                o = run_one(cx, s, git->second, ChaosConfig{});
            }
        } catch (const std::exception& e) {
            o.same = false;
            o.cause = std::string("exception: ") + squash(e.what());
            o.description = std::string("exception while running: ") + e.what() + "\n";
            if (!probe_dir.empty()) printf("MISMATCH %s: exception while running: %s\n", s.id.c_str(), e.what());
        }
        Totals& ft = per_family[s.family];
        ft.scenarios++;
        total.scenarios++;
        main_match[k] = o.same;
        if (o.same) {
            ft.match++;
            total.match++;
        } else {
            ft.mismatch++;
            total.mismatch++;
            Cause& c = causes[o.cause];
            c.count++;
            c.macros.insert(s.macro);
            c.ids.push_back(s.id);
            if (!probe_dir.empty()) {
                // probe mode: the first differing event, both sides (terminal only)
                const std::vector<json>& g = git->second;
                printf("MISMATCH %s: first difference at event %zu, kind %s\n", s.id.c_str(), o.index, o.cause.c_str());
                printf("  expected: %s\n", o.index < g.size() ? g[o.index].dump().c_str() : "<stream ended>");
                printf("  got:      %s\n", o.index < o.run.events.size() ? o.run.events[o.index].dump().c_str() : "<stream ended>");
                // what the runtime did next: a failed render's error text is in these events, after the first difference
                for (size_t k2 = o.index + 1; k2 < o.run.events.size() && k2 <= o.index + 3; k2++)
                    printf("  got next [%zu]: %s\n", k2, o.run.events[k2].dump().substr(0, 600).c_str());
            }
            if (static_cast<int>(c.examples.size()) < show) {
                std::string ex = s.id + ": " + o.description;
                // what the runtime did next, for a cause that starts with its own error
                for (size_t k2 = o.index + 1; k2 < o.run.events.size() && k2 <= o.index + 3; k2++)
                    ex += "  got next [" + std::to_string(k2) + "] " + o.run.events[k2].dump().substr(0, 600) + "\n";
                c.examples.push_back(ex);
            }
        }
        if (o.violation) {
            ft.violations++;
            total.violations++;
            violation_lines.push_back(s.id + ": " + o.violation_text);
        }
        if (o.run.max_frames > max_frames) {
            max_frames = o.run.max_frames;
            frames_holder = s.macro;
        }
        if (o.run.max_macro_depth > max_chain) {
            max_chain = o.run.max_macro_depth;
            chain_holder = s.macro;
        }
        // the leak check follows a run of the same scenario
        long leak = leaked_bytes(cx, s);
        if (leak != 0) {
            ft.leaks++;
            total.leaks++;
            leak_lines.push_back(s.id + ": " + std::to_string(leak) + " bytes");
        }
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

    // ---- the config-error cases of the directory (synthetic worlds and probe directories): stage and message
    size_t config_cases = 0, config_mismatch = 0;
    if (synthetic) {
        std::ifstream cf(scenarios_dir() + "/expected/config_errors.json");
        if (cf) {
            try {
                for (const json& c : json::parse(cf)) {
                    config_cases++;
                    const std::string bad = check_config_case(c);
                    if (bad.empty()) continue;
                    config_mismatch++;
                    printf("CONFIG-ERROR MISMATCH %s\n", bad.c_str());
                }
            } catch (const std::exception& e) {
                config_mismatch++;
                printf("CONFIG-ERROR MISMATCH expected/config_errors.json: %s\n", e.what());
            }
        }
    }

    // ---- chaos
    std::string chaos_line;
    bool chaos_ok = true;
    double chaos_secs = 0;
    size_t chaos_runs = 0, chaos_skipped = 0;
    if (chaos_seeds > 0) {
        const auto c0 = std::chrono::steady_clock::now();
        for (int seed = 1; seed <= chaos_seeds && chaos_ok; seed++) {
            for (size_t k = 0; k < sel.size() && chaos_ok; k++) {
                if (!chaos_all && static_cast<int>(k % 10) != seed % 10) continue;
                // a scenario that already differs without chaos is not a chaos question (it is in the table above)
                if (!main_match[k]) {
                    chaos_skipped++;
                    continue;
                }
                const Scn& s = scns[sel[k]];
                chaos_runs++;
                Outcome o;
                try {
                    o = run_one(cx, s, golden.at(s.id), chaos_for(static_cast<uint32_t>(seed)));
                } catch (const std::exception& e) {
                    o.same = false;
                    o.description = std::string("exception: ") + e.what() + "\n";
                }
                if (!o.same || o.violation) {
                    chaos_ok = false;
                    chaos_line = "chaos seed " + std::to_string(seed) + ": " + s.id + " " +
                                 (o.same ? o.violation_text : o.description);
                }
            }
        }
        chaos_secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - c0).count();
        if (chaos_ok) chaos_line = "chaos seeds " + std::to_string(chaos_seeds) + ": all identical";
    }

    // ---- the report
    if (!synthetic) {
        for (const char* fam : {"case", "fault", "perturb"}) {
            auto it = per_family.find(fam);
            if (it == per_family.end()) continue;
            const Totals& t = it->second;
            printf("  %-8s scenarios %zu  match %zu  mismatch %zu  state-violations %zu  leaks %zu\n", fam, t.scenarios,
                   t.match, t.mismatch, t.violations, t.leaks);
        }
    }
    printf("scenarios %zu  match %zu  mismatch %zu  state-violations %zu  leaks %zu\n", total.scenarios, total.match,
           total.mismatch, total.violations, total.leaks);
    if (config_cases || config_mismatch)
        printf("config-error cases %zu  match %zu  mismatch %zu\n", config_cases, config_cases - config_mismatch, config_mismatch);
    printf("(%s%s, %.1f s)\n", synthetic ? "synthetic scenarios" : "RatOS goldens", effects_off ? ", effects off" : "", secs);

    std::vector<std::pair<std::string, Cause*>> ranked;
    for (auto& kv : causes) ranked.emplace_back(kv.first, &kv.second);
    std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) {
        if (a.second->count != b.second->count) return a.second->count > b.second->count;
        return a.first < b.first;
    });
    if (!ranked.empty()) printf("\nmismatches by cause (%zu causes):\n", ranked.size());
    for (const auto& rc : ranked) {
        const Cause& c = *rc.second;
        std::string names;
        size_t n = 0;
        for (const std::string& m : c.macros) {
            if (n++ >= 8) {
                names += ", ...";
                break;
            }
            names += (names.empty() ? "" : ", ") + m;
        }
        printf("  %5zu  %s\n         macros (%zu): %s\n", c.count, rc.first.c_str(), c.macros.size(), names.c_str());
        for (const std::string& ex : c.examples) printf("%s\n", ex.c_str());
    }
    for (size_t i = 0; i < violation_lines.size() && i < 20; i++) printf("state violation: %s\n", violation_lines[i].c_str());
    for (size_t i = 0; i < leak_lines.size() && i < 20; i++) printf("leak: %s\n", leak_lines[i].c_str());

    printf("\nmaxima over the run:\n");
    printf("  frame depth            %zu (limit %zu)%s\n", max_frames, ScriptRunner::kMaxFrames,
           frames_holder.empty() ? "" : ("  first in " + frames_holder).c_str());
    printf("  macro chain depth      %d%s\n", max_chain, chain_holder.empty() ? "" : ("  first in " + chain_holder).c_str());
    printf("  steps per render       %llu (limit %llu)%s\n", static_cast<unsigned long long>(stats.max_steps),
           static_cast<unsigned long long>(kRenderMaxSteps),
           stats.steps_section.empty() ? "" : ("  " + stats.steps_section).c_str());
    printf("  wrapper depth          %d (limit %d)%s\n", stats.max_depth, kRenderMaxDepth,
           stats.depth_section.empty() ? "" : ("  " + stats.depth_section).c_str());
    printf("  output bytes           %zu (limit %zu)%s\n", stats.max_output, kRenderMaxOutput,
           stats.output_section.empty() ? "" : ("  " + stats.output_section).c_str());
    if (chaos_seeds > 0) {
        printf("%s\n(%zu chaos runs, %.1f s%s", chaos_line.c_str(), chaos_runs, chaos_secs,
               chaos_all ? ", every scenario at every seed" : ", sample");
        if (chaos_skipped) printf("; %zu runs skipped because the scenario already differs without chaos", chaos_skipped);
        printf(")\n");
    }

    if (!summary_json.empty()) {
        json j;
        j["scenarios"] = total.scenarios;
        j["match"] = total.match;
        j["mismatch"] = total.mismatch;
        j["state_violations"] = total.violations;
        j["leaks"] = total.leaks;
        j["effects_off"] = effects_off;
        json fams = json::object();
        for (const auto& kv : per_family)
            fams[kv.first] = json{{"scenarios", kv.second.scenarios}, {"match", kv.second.match},
                                  {"mismatch", kv.second.mismatch}, {"state_violations", kv.second.violations},
                                  {"leaks", kv.second.leaks}};
        j["families"] = fams;
        json cj = json::array();
        for (const auto& rc : ranked)
            cj.push_back(json{{"cause", rc.first}, {"count", rc.second->count},
                              {"macros", std::vector<std::string>(rc.second->macros.begin(), rc.second->macros.end())}});
        j["causes"] = cj;
        j["maxima"] = json{{"frame_depth", max_frames},
                           {"macro_chain_depth", max_chain},
                           {"render_steps", stats.max_steps},
                           {"render_steps_in", stats.steps_section},
                           {"render_wrapper_depth", stats.max_depth},
                           {"render_wrapper_depth_in", stats.depth_section},
                           {"render_output_bytes", stats.max_output},
                           {"render_output_in", stats.output_section}};
        if (chaos_seeds > 0) j["chaos"] = json{{"seeds", chaos_seeds}, {"ok", chaos_ok}, {"runs", chaos_runs}, {"all", chaos_all}};
        std::ofstream f(summary_json);
        f << j.dump(1) << "\n";
    }

    const bool ok = config_mismatch == 0 && total.mismatch == 0 && total.violations == 0 && total.leaks == 0 && chaos_ok;
    return ok ? 0 : 1;
}
