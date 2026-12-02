// SPDX-License-Identifier: GPL-3.0-only
#include "tests.h"

#include "ph/gcode_rt/registry.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <type_traits>
#include <vector>

using ph::gc::CommandError;
using ph::gc::CommandRegistry;
using ph::gc::ConfigError;
using ph::gc::Entry;
using ph::gc::FrameOpts;
using ph::gc::GCodeCommand;
using ph::gc::ParamMap;
using ph::gc::Step;
using ph::gc::Wait;
using json = nlohmann::json;

namespace gcrt {
namespace {

bool load_registry(json& j) {
    std::string path = std::string(vector_dir()) + "/registry.json";
    std::ifstream f(path);
    if (!f) {
        printf("cannot open %s: restore it from git or run gen_vectors.py --update\n", path.c_str());
        CHECK(false);
        return false;
    }
    j = json::parse(f);
    return true;
}

// Replays the ops of a vector case against a CommandRegistry, as the generator drove the real GCodeDispatch.
struct Replay {
    CommandRegistry reg;
    std::vector<std::string> log;
    std::map<std::string, std::string> name_tag;  // the tag of the entry each name holds
    std::map<std::string, Entry> held;            // entries taken, by tag
    std::map<std::string, bool> muxed;

    ph::gc::Handler tagged(const std::string& tag) {
        return [this, tag](GCodeCommand&) {
            log.push_back(tag);
            return Step::done();
        };
    }

    struct Result {
        std::optional<std::string> error, took, handled_by;
    };

    Result run(const json& o) {
        Result r;
        std::string op = o["op"];
        try {
            if (op == "register") {
                reg.register_command(o["name"], tagged(o["tag"]), o["not_ready"], std::string(o["help"]));
                name_tag[o["name"]] = o["tag"];
            } else if (op == "take") {
                std::string name = o["name"];
                auto e = reg.take_command(name);
                if (e) {
                    std::string tag = name_tag.count(name) ? name_tag[name] : "?";
                    if (tag.rfind("mux:", 0) != 0) {
                        // identify the entry by running it: a tag handler logs its tag
                        log.clear();
                        GCodeCommand probe("X", "X", ParamMap{}, false, {});
                        e->fn(probe);
                        std::string probed = log.empty() ? "?" : log.back();
                        CHECK(probed == tag);
                    }
                    r.took = tag;
                    held.erase(tag);
                    held.emplace(tag, *e);
                    name_tag.erase(name);
                } else {
                    CHECK(!name_tag.count(name));
                }
                CHECK(reg.find(name) == nullptr);
                // erased from BOTH tables
                bool was = reg.ready();
                reg.set_ready(!was);
                CHECK(reg.find(name) == nullptr);
                reg.set_ready(was);
            } else if (op == "put") {
                std::string tag = o["tag"];
                auto it = held.find(tag);
                CHECK(it != held.end());
                if (it != held.end()) {
                    reg.put_command(o["name"], it->second);
                    name_tag[o["name"]] = tag;
                }
            } else if (op == "mux") {
                std::optional<std::string> value;
                if (!o["value"].is_null()) value = o["value"].get<std::string>();
                std::string cmd = o["cmd"];
                reg.register_mux_command(cmd, o["key"], value, tagged(o["tag"]));
                if (!muxed[cmd]) {
                    muxed[cmd] = true;
                    name_tag[cmd] = "mux:" + cmd;
                }
            } else if (op == "ready") {
                reg.set_ready(o["value"]);
            } else if (op == "dispatch") {
                log.clear();
                ph::gc::ParsedLine p = ph::gc::parse_line(o["line"].get<std::string>());
                const Entry* e = reg.find(p.cmd);
                if (!e) {
                    log.push_back("default");
                } else {
                    Entry copy = *e;
                    GCodeCommand g(p.cmd, p.origline, p.params, false, {});
                    try {
                        if (copy.extended) g.reparse_extended();
                        copy.fn(g);
                    } catch (const CommandError& ex) {
                        r.error = ex.what();
                    }
                }
                if (!log.empty()) r.handled_by = log.back();
            } else {
                CHECK(false);
            }
        } catch (const ConfigError& ex) {
            r.error = ex.what();
        }
        return r;
    }
};

std::string show(const std::optional<std::string>& v) { return v ? "'" + *v + "'" : "null"; }

bool same_opt(const std::optional<std::string>& got, const json& want) {
    if (want.is_null()) return !got;
    return got && *got == want.get<std::string>();
}

// the rule for the duplicate-mux text: compared up to " already registered (" (the rest is a Python dict repr)
bool same_error(const std::optional<std::string>& got, const json& want) {
    if (want.is_null()) return !got;
    if (!got) return false;
    std::string w = want.get<std::string>();
    static const std::string marker = " already registered (";
    if (w.size() >= marker.size() && w.compare(w.size() - marker.size(), marker.size(), marker) == 0 &&
        w.rfind("mux command", 0) == 0)
        return got->compare(0, w.size(), w) == 0;
    return *got == w;
}

}  // namespace

void test_registry_is_traditional_vectors() {
    json j;
    if (!load_registry(j)) return;
    CHECK(j["is_traditional"].size() >= 20);
    for (const auto& row : j["is_traditional"]) {
        std::string cmd = row[0];
        bool want = row[1];
        bool got = CommandRegistry::is_traditional(cmd);
        if (got != want) printf("is_traditional '%s': got %d want %d\n", cmd.c_str(), got, want);
        CHECK(got == want);
    }
}

void test_registry_cases_match_python() {
    json j;
    if (!load_registry(j)) return;
    CHECK(j["cases"].size() >= 8);
    for (const auto& c : j["cases"]) {
        Replay rp;
        const auto& ops = c["ops"];
        const auto& exp = c["expect"];
        CHECK(ops.size() == exp.size());
        for (size_t i = 0; i < ops.size() && i < exp.size(); i++) {
            auto r = rp.run(ops[i]);
            bool ok = same_error(r.error, exp[i]["error"]) && same_opt(r.took, exp[i]["took"]) &&
                      same_opt(r.handled_by, exp[i]["handled_by"]);
            if (!ok)
                printf("registry case %s op %zu %s: got error=%s took=%s handled_by=%s, want %s\n",
                       c["id"].get<std::string>().c_str(), i, ops[i].dump().c_str(), show(r.error).c_str(),
                       show(r.took).c_str(), show(r.handled_by).c_str(), exp[i].dump().c_str());
            CHECK(ok);
        }
    }
}

// Klipper's register_command(x, None) leaves gcode_help intact and a takeover re-registers the same
// when_not_ready flag: the taken entry carries its help, put does not make it a not-ready command.
void test_registry_take_put_keeps_help_and_flags() {
    static_assert(!std::is_copy_constructible<CommandRegistry>::value, "registry is non-copyable");
    CommandRegistry r;
    int hits = 0;
    r.register_command("M84", [&](GCodeCommand&) { hits++; return Step::done(); }, true, "Stop idle hold");
    r.register_command("SET_X", [&](GCodeCommand&) { hits += 10; return Step::done(); }, false, "set x");
    const Entry* e = r.find("M84");
    CHECK(e && e->help == "Stop idle hold" && !e->extended);
    e = r.find("SET_X");
    CHECK(e == nullptr);  // not ready yet: not in the base table
    r.set_ready(true);
    e = r.find("SET_X");
    CHECK(e && e->extended && e->help == "set x");
    auto taken = r.take_command("M84");
    CHECK(taken && taken->help == "Stop idle hold");
    CHECK(!r.take_command("M84"));
    r.put_command("M84.1", *taken);
    r.set_ready(false);
    CHECK(r.find("M84.1") == nullptr);  // put is never when_not_ready
    r.set_ready(true);
    GCodeCommand g("M84.1", "M84.1", ParamMap{}, false, {});
    r.find("M84.1")->fn(g);
    CHECK(hits == 1);
    CHECK(r.find("M84.1")->help == "Stop idle hold");
    auto n = r.names();
    CHECK((n == std::vector<std::string>{"M84.1", "SET_X"}));
}

void test_step_constructors() {
    Step d = Step::done();
    CHECK(d.kind == Step::Kind::Done);
    Wait w;
    w.kind = Wait::Heater;
    w.heater = 2;
    w.a = 1.5;
    Step s = Step::wait_for(w);
    CHECK(s.kind == Step::Kind::Wait && s.wait.kind == Wait::Heater && s.wait.heater == 2 && s.wait.a == 1.5);
    int popped = 0;
    FrameOpts o;
    o.catch_errors = true;
    o.on_pop = [&] { popped++; };
    Step p = Step::push("G1 X1\nG1 X2", o);
    CHECK(p.kind == Step::Kind::PushScript && p.script == "G1 X1\nG1 X2" && p.opts.catch_errors);
    p.opts.on_pop();
    CHECK(popped == 1);
    CHECK(Step::push("M105").opts.catch_errors == false);
}

}  // namespace gcrt
