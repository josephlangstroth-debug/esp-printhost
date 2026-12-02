// SPDX-License-Identifier: GPL-3.0-only
// [save_variables]: BasicInterpolation, the strict parser profile and VariablesFile against the real Python
// (vectors unit/interp.jsonl and unit/vars.jsonl, made by oracle_vars.py) plus hand tests of the plan's named cases.
#include "tests.h"
#include "testkit.h"

#include "ph/cfg/interp.h"
#include "ph/cfg/limits.h"
#include "ph/cfg/reader.h"
#include "ph/cfg/savevars.h"
#include "ph/cfg/store.h"
#include "ph/gcode_rt/py_literal.h"

#include <kjinja/kjinja_rt.h>

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace cfgt {

using namespace ph::cfg;
using nlohmann::json;

namespace {

std::string text_of(const json& t) { return t.is_object() ? hex_decode(t["hex"].get<std::string>()) : t.get<std::string>(); }

json vars_json(const std::vector<VarEntry>& v) {
    json a = json::array();
    for (const VarEntry& e : v) a.push_back(json::array({e.name, kj_repr(e.value)}));
    return a;
}

VarEntry entry(const std::string& name, const std::string& literal) {
    ph::gc::LiteralResult r = ph::gc::py_literal_eval(literal);
    CHECK(r.ok);
    return VarEntry{name, r.value};
}

std::vector<VarEntry> entries(const json& current) {
    std::vector<VarEntry> v;
    for (const json& c : current) v.push_back(entry(c[0].get<std::string>(), c[1].get<std::string>()));
    return v;
}

std::string code_name(SaveVarCode c) {
    switch (c) {
        case SaveVarCode::Ok: return "ok";
        case SaveVarCode::LiteralRejected: return "literal";
        case SaveVarCode::SetValueError: return "set_value";
        case SaveVarCode::ReloadFailed: return "reload";
        case SaveVarCode::HostRefusedName: return "host_refused";
    }
    return "?";
}

int g_bad = 0;
void report(const json& c, const char* what, const json& exp, const json& got) {
    if (++g_bad <= 10)
        std::printf("  case %s, %s\n    expected %s\n    got      %s\n", c["id"].get<std::string>().c_str(), what, exp.dump().c_str(), got.dump().c_str());
}

}  // namespace

void test_interp_vectors() {
    auto cases = read_jsonl(std::string(vector_dir()) + "/unit/interp.jsonl");
    CHECK(cases.size() >= 40);
    g_bad = 0;
    for (const json& c : cases) {
        const json& exp = c["expect"];
        if (c["op"] == "set") {
            bool got = interp_before_set_ok(c["value"].get<std::string>());
            CHECK(got == exp["ok"].get<bool>());
            if (got != exp["ok"].get<bool>()) report(c, "ok", exp["ok"], got);
            continue;
        }
        std::map<std::string, std::string> d;
        if (c.contains("defaults"))
            for (auto it = c["defaults"].begin(); it != c["defaults"].end(); ++it) d[it.key()] = it.value().get<std::string>();
        for (auto it = c["section"].begin(); it != c["section"].end(); ++it) d[it.key()] = it.value().get<std::string>();
        auto lookup = [&](std::string_view n) -> std::optional<std::string> {
            auto f = d.find(std::string(n));
            if (f == d.end()) return std::nullopt;
            return f->second;
        };
        std::string out;
        bool ok = interp_before_get(c["value"].get<std::string>(), lookup, out);
        CHECK(ok == exp["ok"].get<bool>());
        if (ok != exp["ok"].get<bool>()) report(c, "ok", exp["ok"], ok);
        if (ok && exp["ok"].get<bool>()) {
            CHECK(out == exp["value"].get<std::string>());
            if (out != exp["value"].get<std::string>()) report(c, "value", exp["value"], out);
        }
    }
}

void test_vars_vectors() {
    auto cases = read_jsonl(std::string(vector_dir()) + "/unit/vars.jsonl");
    CHECK(cases.size() >= 90);
    g_bad = 0;
    for (const json& c : cases) {
        const json& exp = c["expect"];
        if (c["op"] == "read") {
            VarsRead r = variables_read(text_of(c["text"]));
            CHECK(!r.host_refused);
            CHECK(r.ok == exp["ok"].get<bool>());
            if (r.ok != exp["ok"].get<bool>()) report(c, "ok", exp["ok"], r.ok);
            if (r.ok && exp["ok"].get<bool>()) {
                json got = vars_json(r.vars);
                CHECK(got == exp["vars"]);
                if (got != exp["vars"]) report(c, "vars", exp["vars"], got);
            }
            continue;
        }
        SaveVarResult r = variables_save(entries(c["current"]), c["name"].get<std::string>(), c["value"].get<std::string>());
        std::string code = code_name(r.code);
        CHECK(code == exp["code"].get<std::string>());
        if (code != exp["code"].get<std::string>()) {
            report(c, "code", exp["code"], code);
            continue;
        }
        if (code == "ok" || code == "reload") {
            CHECK(r.file_text == exp["file_text"].get<std::string>());
            if (r.file_text != exp["file_text"].get<std::string>()) report(c, "file_text", exp["file_text"], r.file_text);
        }
        if (code == "ok") {
            json got = vars_json(r.vars);
            CHECK(got == exp["vars"]);
            if (got != exp["vars"]) report(c, "vars", exp["vars"], got);
        }
    }
}

void test_vars_percent_in_repr_is_set_value_error() {
    SaveVarResult r = variables_save({}, "a", "'100%'");
    CHECK(r.code == SaveVarCode::SetValueError);
    CHECK(r.file_text.empty());  // nothing is written
    r = variables_save({entry("p", "'7%'")}, "a", "1");  // an old value with a lone '%' blocks every later save
    CHECK(r.code == SaveVarCode::SetValueError);
}

void test_vars_percent_percent_changes_on_reload() {
    SaveVarResult r = variables_save({}, "a", "'100%%'");
    CHECK(r.code == SaveVarCode::Ok);
    CHECK(r.file_text == "[Variables]\na = '100%%'\n\n");
    CHECK(vars_json(r.vars) == json::parse(R"([["a","'100%'"]])"));
}

void test_vars_missing_interpolation_reference_fails_reload() {
    SaveVarResult r = variables_save({}, "a", "'%(x)s'");
    CHECK(r.code == SaveVarCode::ReloadFailed);
    CHECK(r.file_text == "[Variables]\na = '%(x)s'\n\n");  // the file was written
    CHECK(r.message == "Unable to parse existing variable file");
    r = variables_save({entry("x", "5")}, "a", "'%(x)s'");  // with a target the reference resolves
    CHECK(r.code == SaveVarCode::Ok);
    CHECK(vars_json(r.vars) == json::parse(R"([["a","'5'"],["x","5"]])"));
}

void test_vars_uppercase_name_collides_with_old_lowercase() {
    SaveVarResult r = variables_save({entry("foo", "1")}, "Foo", "2");
    CHECK(r.code == SaveVarCode::Ok);
    CHECK(r.file_text == "[Variables]\nfoo = 1\n\n");  // sorted Foo before foo; the later pair, the OLD value, wins
    CHECK(vars_json(r.vars) == json::parse(R"([["foo","1"]])"));
}

void test_vars_names_lowercased_by_set() {
    SaveVarResult r = variables_save({}, "MixedName", "3");
    CHECK(r.code == SaveVarCode::Ok);
    CHECK(r.file_text == "[Variables]\nmixedname = 3\n\n");
}

void test_vars_read_duplicate_key_is_failure() {
    CHECK(!variables_read("[Variables]\na = 1\na = 2\n").ok);
    CHECK(!variables_read("[Variables]\na = 1\nA = 2\n").ok);  // optionxform runs before the duplicate test
    CHECK(variables_read("[Other]\na = 1\n[Variables]\na = 2\n").ok);
}

void test_vars_read_duplicate_section_is_failure() {
    CHECK(!variables_read("[Variables]\na = 1\n[Variables]\nb = 2\n").ok);
    CHECK(!variables_read("[Other]\nq = 1\n[Other]\nq = 2\n[Variables]\na = 1\n").ok);
    CHECK(variables_read("[DEFAULT]\nd = 1\n[Variables]\na = 2\n[DEFAULT]\ne = 3\n").ok);  // [DEFAULT] may come twice
}

void test_vars_read_missing_section_is_empty_ok() {
    for (const char* t : {"", "\n", "# only a comment\n", "[Other]\na = 1\n", "[DEFAULT]\nd = 9\n", "[variables]\na = 1\n"}) {
        VarsRead r = variables_read(t);
        CHECK(r.ok && r.vars.empty());
    }
}

void test_vars_read_inline_semicolon_stays_in_value() {
    CHECK(!variables_read("[Variables]\na = 1 ; x\n").ok);  // the value is '1 ; x', not a literal
    VarsRead h = variables_read("[Variables]\na = 1 # x\n");  // the value '1 # x' IS a literal: Python's own '#' comment
    CHECK(h.ok && vars_json(h.vars) == json::parse(R"([["a","1"]])"));
    VarsRead r = variables_read("[Variables]\na = 'x # y'\n");  // a full-line comment only starts a line
    CHECK(r.ok && vars_json(r.vars) == json::parse(R"([["a","'x # y'"]])"));
    CHECK(variables_read("[Variables]\n; note\n# note\na = 1\n").ok);
}

void test_vars_sorted_by_name_byte_order() {
    SaveVarResult r = variables_save({entry("B", "1"), entry("a", "2"), entry("_x", "3")}, "C", "4");
    CHECK(r.code == SaveVarCode::Ok);
    CHECK(r.file_text == "[Variables]\nb = 1\nc = 4\n_x = 3\na = 2\n\n");  // B C _x a, then lower-cased
}

void test_vars_write_format() {
    SaveVarResult r = variables_save({entry("l", "[1, 2]")}, "d", "{'k': (1,), 'j': None}");
    CHECK(r.code == SaveVarCode::Ok);
    CHECK(r.file_text == "[Variables]\nd = {'k': (1,), 'j': None}\nl = [1, 2]\n\n");
    CHECK(vars_json(r.vars) == json::parse(R"([["d","{'k': (1,), 'j': None}"],["l","[1, 2]"]])"));
}

void test_vars_literal_rejected_covers_value_and_syntax_errors() {
    SaveVarResult a = variables_save({}, "a", "abc");  // ValueError in Python
    SaveVarResult b = variables_save({}, "a", "1+");   // SyntaxError in Python (an internal error there)
    CHECK(a.code == SaveVarCode::LiteralRejected);
    CHECK(b.code == SaveVarCode::LiteralRejected);
    CHECK(a.message == "Unable to parse 'abc' as a literal");
    CHECK(b.message == "Unable to parse '1+' as a literal");
}

void test_vars_nonascii_name_is_host_refused() {
    SaveVarResult r = variables_save({}, "caf\xC3\xA9", "1");
    CHECK(r.code == SaveVarCode::HostRefusedName);
    r = variables_save({entry("na\xC3\xAFve", "1")}, "a", "2");  // an old name counts too: every name goes through lower()
    CHECK(r.code == SaveVarCode::HostRefusedName);
    VarsRead v = variables_read("[Variables]\nna\xC3\xAFve = 1\n");
    CHECK(v.host_refused);
    VarsRead w = variables_read("[Variables]\na = 'na\xC3\xAFve'\n");  // a non-ASCII VALUE is fine
    CHECK(w.ok && !w.host_refused);
}

void test_parser_strict_profile_duplicates() {
    auto run = [](const std::string& text, bool strict) {
        ConfigStore st;
        uint16_t f = st.add_file("x");
        ParserProfile p;
        p.inline_prefixes = false;
        p.strict = strict;
        ParserCore core(st, Limits{}, p);
        return core.read(text, "x", f, 1).code;
    };
    CHECK(run("[a]\nk: 1\nk: 2\n", true) == ReadStatus::DuplicateOption);
    CHECK(run("[a]\n[a]\n", true) == ReadStatus::DuplicateSection);
    CHECK(run("[a]\nk: 1\nk: 2\n", false) == ReadStatus::Ok);
    CHECK(run("[a]\n[a]\n", false) == ReadStatus::Ok);
    CHECK(run("[a]\nk: 1\n[b]\nk: 2\n", true) == ReadStatus::Ok);       // the same name in two sections
    CHECK(run("[DEFAULT]\nk: 1\n[DEFAULT]\nj: 2\n", true) == ReadStatus::Ok);  // [DEFAULT] twice
    CHECK(run("[DEFAULT]\nk: 1\n[DEFAULT]\nk: 2\n", true) == ReadStatus::DuplicateOption);
    CHECK(run("[a]\nK: 1\nk: 2\n", true) == ReadStatus::DuplicateOption);  // after optionxform
    // a pending parse error is dropped when a duplicate follows (Python raises the duplicate instead)
    CHECK(run("[a]\njunk\nk: 1\nk: 2\n", true) == ReadStatus::DuplicateOption);
    CHECK(run("[a]\nk: 1\nk: 2\njunk\n", true) == ReadStatus::DuplicateOption);
    CHECK(run("[a]\njunk\nk: 1\n", true) == ReadStatus::ParsingError);
    // inline prefixes are a separate switch: Klipper keeps them, ConfigParser() has none
    CHECK(run("[a]\nk: 1 ; c\nk: 2\n", true) == ReadStatus::DuplicateOption);
}

}  // namespace cfgt
