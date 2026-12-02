// SPDX-License-Identifier: GPL-3.0-only
// The C++ effects interpreter against the committed effects_matrix golden of the Python oracle, plus the
// stream comparison helpers.
#include "tests.h"

#include "effects.h"
#include "ph/gcode_rt/registry.h"
#include "stream.h"

#include <fstream>
#include <string>
#include <vector>

using namespace ph::gc;
using namespace ph::gc::testkit;

namespace gcrt {
namespace {

std::string scen_path(const std::string& rel) { return hostsrc_path("test/gcode_rt/scenarios/" + rel); }

bool load_json_file(const std::string& path, json& out) {
    std::ifstream f(path);
    if (!f) {
        printf("cannot open %s\n", path.c_str());
        CHECK(false);
        return false;
    }
    out = json::parse(f);
    return true;
}

// Rebuilds a command the way the dispatcher hands it to a handler (parse_line, extended re-parse when the name
// is not a traditional G-code).
GCodeCommand make_cmd(const std::string& line) {
    ParsedLine pl = parse_line(line);
    GCodeCommand g(pl.cmd, pl.origline, pl.params, false, GCodeCommand::RespondFn());
    if (!CommandRegistry::is_traditional(pl.cmd)) g.reparse_extended();
    return g;
}

struct Rig {
    EffectsTable table;
    EffectsState state;
    Rig() {
        table = EffectsTable::load(hostsrc_path("tools/ratos_oracle/effects.json"));
        json ctx;
        load_json_file(scen_path("ctx_small.json"), ctx);
        state = EffectsState::from_ctx(ctx["printer"]);
    }
    EffectResult run(const std::string& line) {
        GCodeCommand g = make_cmd(line);
        return apply_effects(table, state, g);
    }
};

std::vector<std::string> split_lines(const std::string& text) {
    std::vector<std::string> out;
    size_t pos = 0;
    while (true) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) {
            out.push_back(text.substr(pos));
            break;
        }
        out.push_back(text.substr(pos, nl - pos));
        pos = nl + 1;
    }
    return out;
}

}  // namespace

void test_effects_replay_golden_matrix() {
    Rig rig;
    json initial = rig.state.status;
    json scen;
    if (!load_json_file(scen_path("scenarios.json"), scen)) return;
    std::string text;
    for (const auto& s : scen)
        if (s["id"] == "effects_matrix") text = s["jobs"][0]["text"].get<std::string>();
    CHECK(!text.empty());
    std::vector<json> golden = read_jsonl(scen_path("expected/effects_matrix.jsonl"));

    // the outcomes of the lines, in order: a cmd event (the line applied) or a "!! " say (the line failed)
    std::vector<const json*> outcomes;
    const json* final_ev = nullptr;
    for (const json& e : golden) {
        const std::string kind = e.value("e", "");
        if (kind == "cmd") outcomes.push_back(&e);
        else if (kind == "say" && e["text"].get<std::string>().rfind("!! ", 0) == 0) outcomes.push_back(&e);
        else if (kind == "final") final_ev = &e;
    }
    CHECK(final_ev != nullptr);

    size_t next = 0, applied = 0, failed = 0;
    for (const std::string& line : split_lines(text)) {
        if (next >= outcomes.size()) {
            CHECK(false);
            break;
        }
        const json& want = *outcomes[next++];
        GCodeCommand g = make_cmd(line);
        try {
            EffectResult r = apply_effects(rig.table, rig.state, g);
            applied++;
            CHECK(want["e"] == "cmd");
            if (want["e"] != "cmd") continue;
            CHECK(want["line"] == line);
            CHECK(want["cmd"] == g.command());
            CHECK(want["raw"] == g.rawparams());
            json params = json::array();
            for (const auto& kv : g.params().items()) params.push_back(json::array({kv.first, kv.second}));
            CHECK(strict_equal(params, want["params"]));
            bool same = strict_equal(r.fx, want["fx"]);
            if (!same)
                printf("effects mismatch for '%s'\n  got:  %s\n  want: %s\n", line.c_str(), r.fx.dump().c_str(),
                       want["fx"].dump().c_str());
            CHECK(same);
        } catch (const CommandError& e) {
            failed++;
            CHECK(want["e"] == "say");
            if (want["e"] != "say") continue;
            CHECK(normalize_message("!! " + std::string(e.what())) ==
                  normalize_message(want["text"].get<std::string>()));
            if (normalize_message("!! " + std::string(e.what())) != normalize_message(want["text"].get<std::string>()))
                printf("error text for '%s': got '%s' want '%s'\n", line.c_str(), e.what(),
                       want["text"].get<std::string>().c_str());
        }
    }
    CHECK(next == outcomes.size());
    CHECK(failed == 2);
    CHECK(applied > 40);
    if (final_ev) {
        json diff = status_diff(initial, rig.state.status);
        bool same = strict_equal(diff, (*final_ev)["status"]);
        if (!same)
            printf("final status mismatch\n  got:  %s\n  want: %s\n", diff.dump().c_str(),
                   (*final_ev)["status"].dump().c_str());
        CHECK(same);
    }
}

void test_effects_ops_by_hand() {
    Rig rig;
    EffectResult r = rig.run("G28 X Y");
    json want = json::object();
    want["toolhead/homed_axes"] = "xy";
    want["toolhead/position/x"] = 0.0;
    want["gcode_move/gcode_position/x"] = 0.0;
    want["toolhead/position/y"] = 0.0;
    want["gcode_move/gcode_position/y"] = 0.0;
    CHECK(strict_equal(r.fx, want));
    CHECK(r.wait.has_value() && *r.wait == Wait::Homing);
    CHECK(!r.script.has_value());

    rig.run("G91");
    r = rig.run("G1 X5");
    CHECK(rig.state.status["toolhead"]["position"]["x"] == 5.0);
    CHECK(rig.state.status["toolhead"]["position"]["x"].is_number_float());
    rig.run("G1 X5");
    CHECK(rig.state.status["toolhead"]["position"]["x"] == 10.0);

    // a bare M106 takes the default (255 / 255); the interpreter keeps floats floats
    r = rig.run("M106");
    CHECK(strict_equal(r.fx, json::parse(R"({"fan/speed": 1.0})")));
    // {HEATER} is the parameter as written; absent -> the op is skipped
    r = rig.run("SET_HEATER_TEMPERATURE HEATER=heater_bed TARGET=55");
    CHECK(strict_equal(r.fx, json::parse(R"({"heater_bed/target": 55.0})")));
    r = rig.run("SET_HEATER_TEMPERATURE TARGET=55");
    CHECK(r.fx.empty());
    // wait ops yield their kind and change nothing
    r = rig.run("M400");
    CHECK(r.wait.has_value() && *r.wait == Wait::MovesIdle);
    CHECK(r.fx.empty());
    // a command with no entry applies nothing
    r = rig.run("NO_SUCH_THING A=1");
    CHECK(r.fx.empty() && !r.wait.has_value());
    // fail and unknown state throw CommandError
    bool threw = false;
    try {
        rig.run("RESTORE_GCODE_STATE NAME=zz");
    } catch (const CommandError& e) {
        threw = std::string(e.what()) == "Unknown g-code state: zz";
    }
    CHECK(threw);
    // extra commands: a script op with catch, and fail
    rig.table.add_extra(json::parse(R"({"X_RUN": [{"op":"script","text":"P_A\nP_B","catch":true}],
                                         "X_FAIL": [{"op":"fail","message":"nope"}]})"));
    CHECK(rig.table.has("X_RUN") && rig.table.has("X_FAIL") && !rig.table.has("X_NONE"));
    r = rig.run("X_RUN");
    CHECK(r.script.has_value() && *r.script == "P_A\nP_B" && r.script_catch);
    threw = false;
    try {
        rig.run("X_FAIL");
    } catch (const CommandError& e) {
        threw = std::string(e.what()) == "nope";
    }
    CHECK(threw);
    CHECK(rig.table.ops("G28") != nullptr && rig.table.ops("X_NONE") == nullptr);
    std::vector<std::string> names = rig.table.names();
    CHECK(!names.empty());
    CHECK(rig.table.constants["home_position"]["x"] == 0.0);
}

void test_normalize_message_rule() {
    CHECK(normalize_message("!! Error evaluating 'gcode_macro A:gcode': jinja2.exceptions.UndefinedError: 'x' is undefined") ==
          "!! Error evaluating 'gcode_macro A:gcode': <engine error>");
    CHECK(normalize_message("!! Error evaluating 'gcode_macro A:gcode': gcode.CommandError: boom") ==
          "!! Error evaluating 'gcode_macro A:gcode': gcode.CommandError: boom");
    CHECK(normalize_message("// Error evaluating 'gcode_macro A:gcode': gcode.CommandError: boom\n// second") ==
          "// Error evaluating 'gcode_macro A:gcode': gcode.CommandError: boom\n// second");
    // an empty message prints the class name alone and stays compared in full; a longer name does not count
    CHECK(normalize_message("!! Error evaluating 'gcode_macro A:gcode': gcode.CommandError\n") ==
          "!! Error evaluating 'gcode_macro A:gcode': gcode.CommandError\n");
    CHECK(normalize_message("Error evaluating 'gcode_macro A:gcode': gcode.CommandError") ==
          "Error evaluating 'gcode_macro A:gcode': gcode.CommandError");
    CHECK(normalize_message("Error evaluating 'gcode_macro A:gcode': gcode.CommandErrorX\n") ==
          "Error evaluating 'gcode_macro A:gcode': <engine error>");
    CHECK(normalize_message("// Error evaluating 'gcode_macro A:gcode': X: y\n// z") ==
          "// Error evaluating 'gcode_macro A:gcode': <engine error>");
    CHECK(normalize_message("!! Unable to parse '1+' as a literal: invalid syntax") ==
          "!! Unable to parse '1+' as a literal: ");
    CHECK(normalize_message("!! Macro SELF_CALL called recursively") == "!! Macro SELF_CALL called recursively");
    // job.error and timer.error carry no prefix
    CHECK(normalize_message("Error evaluating 'gcode_macro A:gcode': E: z") ==
          "Error evaluating 'gcode_macro A:gcode': <engine error>");
    CHECK(normalize_message("ok") == "ok");
    CHECK(normalize_message("") == "");
}

void test_strict_equal_and_diff() {
    CHECK(!strict_equal(json(5), json(5.0)));
    CHECK(strict_equal(json(5), json(5)));
    CHECK(strict_equal(json(5.0), json(5.0)));
    CHECK(!strict_equal(json(true), json(1)));
    CHECK(strict_equal(json(true), json(true)));
    CHECK(!strict_equal(json::parse("[1,2.0]"), json::parse("[1,2]")));
    CHECK(!strict_equal(json::parse(R"({"a":1,"b":true})"), json::parse(R"({"a":1,"b":1})")));
    CHECK(strict_equal(json::parse(R"({"a":[1,{"b":null}]})"), json::parse(R"({"a":[1,{"b":null}]})")));
    CHECK(!strict_equal(json::parse(R"({"a":1,"b":2})"), json::parse(R"({"b":2,"a":1})")));  // order is compared
    json d = status_diff(json::parse(R"({"a":{"b":1,"c":[1]}})"), json::parse(R"({"a":{"b":2,"c":[1,2]}})"));
    CHECK(strict_equal(d, json::parse(R"({"a/b": 2, "a/c": [1,2]})")));
    // unchanged leaves are not listed; new leaves are; an empty dict is a leaf
    d = status_diff(json::parse(R"({"a":1,"z":{}})"), json::parse(R"({"a":1,"z":{},"n":{"m":3}})"));
    CHECK(strict_equal(d, json::parse(R"({"n/m": 3})")));
}

void test_compare_streams_reports_first_difference() {
    std::vector<json> a, b;
    for (int i = 0; i < 5; i++) {
        a.push_back(json::parse(R"({"e":"say","text":"line )" + std::to_string(i) + R"("})"));
        b.push_back(a.back());
    }
    CHECK(compare_streams(a, b).same);
    b[2]["text"] = "other";
    StreamDiff d = compare_streams(a, b);
    CHECK(!d.same);
    CHECK(d.description.find("index 2") != std::string::npos);
    CHECK(d.description.find("line 2") != std::string::npos);
    CHECK(d.description.find("other") != std::string::npos);
    CHECK(d.description.find("line 0") != std::string::npos);  // the 3 events before
    // a shorter stream differs at the first missing event
    b = a;
    b.pop_back();
    d = compare_streams(a, b);
    CHECK(!d.same && d.description.find("index 4") != std::string::npos);
    // normalization is applied to say.text, job.error and timer.error
    std::vector<json> g = {json::parse(R"({"e":"say","text":"!! Error evaluating 'm:gcode': a: b"})"),
                           json::parse(R"({"e":"job","kind":"script","ok":false,"error":"Error evaluating 'm:gcode': a: b"})"),
                           json::parse(R"({"e":"timer","op":"fired","timer":"t","at":null,"error":"Unable to parse 'x' as a literal: r1"})")};
    std::vector<json> h = {json::parse(R"({"e":"say","text":"!! Error evaluating 'm:gcode': other"})"),
                           json::parse(R"({"e":"job","kind":"script","ok":false,"error":"Error evaluating 'm:gcode': c"})"),
                           json::parse(R"({"e":"timer","op":"fired","timer":"t","at":null,"error":"Unable to parse 'x' as a literal: r2"})")};
    CHECK(compare_streams(g, h).same);
    // but not other fields, and not 5 vs 5.0
    h[2]["at"] = 5;
    g[2]["at"] = 5.0;
    CHECK(!compare_streams(g, h).same);
}

}  // namespace gcrt
