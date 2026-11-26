// SPDX-License-Identifier: GPL-3.0-only
// parse_line / ParamMap / GCodeCommand against vectors made by the real gcode.py (gen_vectors.py).
#include "tests.h"

#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/py_num.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <string>
#include <utility>
#include <vector>

using nlohmann::json;
using namespace ph::gc;

namespace gcrt {

namespace {

using Items = std::vector<std::pair<std::string, std::string>>;

Items items_of(const json& a) {
    Items r;
    for (const auto& kv : a) r.emplace_back(kv[0].get<std::string>(), kv[1].get<std::string>());
    return r;
}

ParamMap map_of(const Items& it) {
    ParamMap m;
    for (const auto& kv : it) m.set(kv.first, kv.second);
    return m;
}

// the registration rule of GCodeDispatch.register_command for a name that is not traditional
bool ext_legal(const std::string& cmd) {
    if (is_traditional_gcode(cmd)) return false;
    if (cmd.empty()) return false;
    for (char c : cmd) {
        bool ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok) return false;
    }
    if (cmd[0] >= '0' && cmd[0] <= '9') return false;
    if (cmd.size() > 1 && cmd[1] >= '0' && cmd[1] <= '9') return false;
    return true;
}

bool load(const std::string& rel, json& out) {
    std::string path = std::string(vector_dir()) + "/" + rel;
    std::ifstream f(path);
    if (!f) {
        printf("cannot open %s: restore it from git or run gen_vectors.py --update\n", path.c_str());
        CHECK(false);
        return false;
    }
    out = json::parse(f);
    return true;
}

// one parse vector; true when the port agrees with Python on cmd, params, orig, raw and ext
bool line_agrees(const json& c) {
    std::string line = c["line"];
    ParsedLine p = parse_line(line);
    bool ok = true;
    auto bad = [&](const char* what) {
        if (ok) printf("parse %s: %s differs\n", c["line"].dump().c_str(), what);
        ok = false;
    };
    if (p.cmd != c["cmd"].get<std::string>()) bad("cmd");
    if (p.origline != c["orig"].get<std::string>()) bad("orig");
    if (p.params.items() != items_of(c["params"])) bad("params");
    GCodeCommand g(p.cmd, p.origline, p.params, false, {});
    if (g.rawparams() != c["raw"].get<std::string>()) bad("raw");
    // the extended check applies exactly where Python decided the name is legal
    if (ext_legal(p.cmd) != !c["ext"].is_null()) {
        bad("ext legality");
    } else if (!c["ext"].is_null()) {
        const json& e = c["ext"];
        try {
            g.reparse_extended();
            if (e.contains("error") || g.params().items() != items_of(e["params"])) bad("ext params");
        } catch (const CommandError& ex) {
            if (!e.contains("error") || std::string(ex.what()) != e["error"].get<std::string>()) bad("ext error");
        }
    }
    return ok;
}

std::string encode_result_check(const json& row, const GCodeCommand& g) {
    // returns "" when the call agrees with Python, else a description
    const auto& call = row["call"];
    std::string fn = call[0], name = call[1];
    const json& kw = call[2];
    auto oi = [&](const char* k) -> std::optional<int64_t> {
        if (!kw.contains(k)) return std::nullopt;
        return kw[k].get<int64_t>();
    };
    auto of = [&](const char* k) -> std::optional<double> {
        if (!kw.contains(k)) return std::nullopt;
        // float bounds only: an int bound would print as an int in Python (see command.h)
        if (!kw[k].is_number_float()) return std::optional<double>(std::nan("bound-is-int"));
        return kw[k].get<double>();
    };
    json got;
    try {
        if (fn == "get") {
            got = {{"type", "str"}, {"v", g.get(name)}};
        } else if (fn == "get_opt") {
            auto v = g.get_opt(name);
            got = v ? json{{"type", "str"}, {"v", *v}} : json{{"type", "none"}};
        } else if (fn == "get_int") {
            int64_t v = kw.contains("default") ? g.get_int_or(name, kw["default"].get<int64_t>(), oi("minval"), oi("maxval"))
                                               : g.get_int(name, oi("minval"), oi("maxval"));
            got = {{"type", "int"}, {"v", py_int_repr(v)}};
        } else {
            for (const char* k : {"minval", "maxval", "above", "below"})
                if (kw.contains(k) && !kw[k].is_number_float()) return "vector has an int bound for get_float";
            double v = kw.contains("default")
                           ? g.get_float_or(name, kw["default"].get<double>(), of("minval"), of("maxval"), of("above"), of("below"))
                           : g.get_float(name, of("minval"), of("maxval"), of("above"), of("below"));
            got = {{"type", "float"}, {"v", py_float_repr(v)}};
        }
    } catch (const CommandError& e) {
        got = {{"error", std::string(e.what())}};
    }
    json want = row.contains("error") ? json{{"error", row["error"]}} : row["result"];
    if (got != want) return "got " + got.dump() + " want " + want.dump();
    return "";
}

}  // namespace

void test_parse_line_vectors() {
    json j;
    if (!load("parse.json", j)) return;
    CHECK(j["lines"].size() >= 50);
    for (const auto& c : j["lines"]) CHECK(line_agrees(c));
}

void test_parse_line_fuzz_6000() {
    std::string path = std::string(vector_dir()) + "/fuzz/parse_fuzz.jsonl";
    std::ifstream f(path);
    if (!f) {
        printf("cannot open %s: restore it from git or run gen_vectors.py --update\n", path.c_str());
        CHECK(false);
        return;
    }
    std::string line;
    int n = 0, bad = 0;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        n++;
        if (!line_agrees(json::parse(line))) bad++;
        if (bad > 20) break;
    }
    CHECK(n == 6000);
    CHECK(bad == 0);
}

void test_get_vectors() {
    json j;
    if (!load("parse.json", j)) return;
    CHECK(j["getters"].size() >= 500);
    int bad = 0;
    for (const auto& row : j["getters"]) {
        GCodeCommand g("G1", row["line"].get<std::string>(), map_of(items_of(row["params"])), false, {});
        std::string d = encode_result_check(row, g);
        if (!d.empty()) {
            if (bad++ < 20) printf("getter %s %s: %s\n", row["line"].dump().c_str(), row["call"].dump().c_str(), d.c_str());
        }
    }
    CHECK(bad == 0);
}

void test_params_duplicate_key_keeps_first_position() {
    Items a = {{"G", "1"}, {"X", "2"}, {"Y", "3"}};
    CHECK(parse_line("G1 X1 X2 Y3").params.items() == a);
    Items b = {{"G", "1"}, {"X", "5"}, {"Y", "3"}};
    CHECK(parse_line("G1 X2 Y3 X5").params.items() == b);
    ParamMap m;
    m.set("A", "1");
    m.set("B", "2");
    m.set("A", "3");
    CHECK((m.items() == Items{{"A", "3"}, {"B", "2"}}));
    CHECK(m.erase("A") && !m.erase("A") && m.size() == 1 && m.find("A") == nullptr);
}

void test_rawparams_keeps_case_and_comment() {
    auto mk = [](const char* line) {
        ParsedLine p = parse_line(line);
        return GCodeCommand(p.cmd, p.origline, p.params, false, {});
    };
    GCodeCommand a = mk("  g1 x1  ; c");
    CHECK(a.command() == "G1");
    CHECK(a.rawparams() == "x1  ; c");
    ParsedLine b = parse_line("N12 G1 X5*57");
    Items bw = {{"N", "12"}, {"G", "1"}, {"X", "5"}, {"*", "57"}};
    CHECK(b.params.items() == bw);
    CHECK(mk("N12 G1 X5*57").rawparams() == "X5");
    CHECK(mk("G1 X5 *57").rawparams() == "X5 *57");
}

void test_parse_first_token_truncation() {
    ParsedLine p = parse_line("FOO2_BAR A=1");
    CHECK(p.cmd == "FOO2");
    GCodeCommand g(p.cmd, p.origline, p.params, false, {});
    bool threw = false;
    try {
        g.reparse_extended();
    } catch (const CommandError& e) {
        threw = true;
        CHECK(std::string(e.what()) == "Malformed command 'FOO2_BAR A=1'");
    }
    CHECK(threw);
}

void test_parse_m117_space_redispatch() {
    ParsedLine p = parse_line("M117 3D PRINT");
    CHECK(p.cmd == "M117 3");
    Items w = {{"M", "117 3"}, {"D", ""}, {"PRINT", ""}};
    CHECK(p.params.items() == w);
    GCodeCommand g(p.cmd, p.origline, p.params, false, {});
    // Python (gcode.py:40-48): the command "M117 3" covers the '3', so the raw parameters start at 'D'
    CHECK(g.rawparams() == "D PRINT");
    // the re-dispatch of cmd_default sets the command to M117 and the raw parameters then include the '3'
    json j;
    if (!load("parse.json", j)) return;
    CHECK(j["set_command"].size() >= 5);
    for (const auto& c : j["set_command"]) {
        ParsedLine q = parse_line(c["line"].get<std::string>());
        GCodeCommand h(q.cmd, q.origline, q.params, false, {});
        h.set_command(c["new"].get<std::string>());
        CHECK(h.rawparams() == c["raw"].get<std::string>());
    }
}

void test_parse_nonascii_documented_deviation() {
    json j;
    if (!load("parse.json", j)) return;
    CHECK(j["deviations"].size() >= 3);
    for (const auto& d : j["deviations"]) {
        ParsedLine p = parse_line(d["line"].get<std::string>());
        GCodeCommand g(p.cmd, p.origline, p.params, false, {});
        const json& py = d["python"];
        bool same = p.cmd == py["cmd"].get<std::string>() && p.origline == py["orig"].get<std::string>() &&
                    p.params.items() == items_of(py["params"]) && g.rawparams() == py["raw"].get<std::string>();
        // ASCII-only upper() and strip(): the port differs from Python here; fixing it must remove the entry
        if (same) printf("deviation %s no longer differs from Python\n", d["line"].dump().c_str());
        CHECK(!same);
    }
}

void test_ack_and_respond() {
    std::vector<std::string> sent;
    auto fn = [&](const std::string& m) { sent.push_back(m); };
    GCodeCommand a("M105", "M105", ParamMap{}, true, fn);
    CHECK(a.need_ack());
    CHECK(a.ack());
    CHECK(!a.ack());
    CHECK(!a.need_ack());
    CHECK(sent.size() == 1 && sent[0] == "ok");
    sent.clear();
    GCodeCommand b("M105", "M105", ParamMap{}, true, fn);
    CHECK(b.ack("T:0"));
    CHECK(sent.size() == 1 && sent[0] == "ok T:0");
    sent.clear();
    GCodeCommand c("M105", "M105", ParamMap{}, false, fn);
    CHECK(!c.ack("x"));
    CHECK(sent.empty());
    c.respond_info("a\n b \n\n c ");
    CHECK(sent.size() == 1 && sent[0] == "// a\n// b\n// \n// c");
    GCodeCommand d("X", "X", ParamMap{}, false, {});
    d.respond_info("dropped without a sink");
    d.respond_raw("also dropped");
}

}  // namespace gcrt
