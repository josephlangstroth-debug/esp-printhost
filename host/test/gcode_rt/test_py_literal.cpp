// SPDX-License-Identifier: GPL-3.0-only
// py_literal_eval against ast.literal_eval + json.dumps (vectors from gen_vectors.py, expected values from CPython).
#include "tests.h"

#include "ph/gcode_rt/py_literal.h"

#include <kjinja/kjinja_rt.h>
#include <nlohmann/json.hpp>

#include <fstream>
#include <string>

using ph::gc::py_literal_deviations;
using ph::gc::py_literal_eval;

namespace gcrt {

static nlohmann::json load_literal_vectors() {
    std::string path = std::string(vector_dir()) + "/py_literal.json";
    std::ifstream f(path);
    if (!f) {
        printf("cannot open %s: restore it from git or run gen_vectors.py --update\n", path.c_str());
        CHECK(false);
        return nlohmann::json::object();
    }
    return nlohmann::json::parse(f);
}

void test_py_literal_accept_reject_vectors() {
    auto j = load_literal_vectors();
    CHECK(j["accept"].size() > 90);
    CHECK(j["reject"].size() > 130);
    for (const auto& v : j["accept"]) {
        std::string text = v["text"];
        auto r = py_literal_eval(text);
        std::string want = v["repr"];
        std::string got = r.ok ? kj_repr(r.value) : "<rejected: " + r.error + ">";
        if (got != want) printf("accept %s: expected %s, got %s\n", v["text"].dump().c_str(), want.c_str(), got.c_str());
        CHECK(got == want);
    }
    for (const auto& v : j["reject"]) {
        std::string text = v["text"];
        auto r = py_literal_eval(text);
        if (r.ok) printf("reject %s: accepted as %s\n", v["text"].dump().c_str(), kj_repr(r.value).c_str());
        CHECK(!r.ok);
        CHECK(!r.error.empty());
    }
}

void test_py_literal_documented_deviations() {
    auto j = load_literal_vectors();
    CHECK(j["deviation"].size() == sizeof(py_literal_deviations) / sizeof(py_literal_deviations[0]));
    for (const auto& v : j["deviation"]) {
        std::string text = v["text"];
        CHECK(!v["python_repr"].get<std::string>().empty());  // Python accepts these
        CHECK(!py_literal_eval(text).ok);
    }
    for (const auto& d : py_literal_deviations) {
        CHECK(!py_literal_eval(d.text).ok);
        CHECK(d.why != nullptr && d.why[0] != '\0');
        bool listed = false;  // every header entry is in the vector file, with Python's own answer
        for (const auto& v : j["deviation"]) listed = listed || v["text"].get<std::string>() == d.text;
        CHECK(listed);
    }
    // the edges next to the deviations are accepted, as Python does
    CHECK(py_literal_eval("-9223372036854775808").ok);
    CHECK(py_literal_eval(std::string(100, '[') + std::string(100, ']')).ok);   // the guard is 100 levels
    CHECK(!py_literal_eval(std::string(101, '[') + std::string(101, ']')).ok);
}

void test_py_literal_fuzz_20000() {
    std::string path = std::string(vector_dir()) + "/fuzz/py_literal_fuzz.jsonl";
    std::ifstream f(path);
    if (!f) {
        printf("cannot open %s: restore it from git or run gen_vectors.py --update\n", path.c_str());
        CHECK(false);
        return;
    }
    std::string line;
    int n = 0, bad = 0, accepted = 0;
    while (std::getline(f, line)) {
        if (line.empty()) continue;
        n++;
        auto j = nlohmann::json::parse(line);
        std::string text = j["text"];
        bool want_ok = j["ok"];
        auto r = py_literal_eval(text);
        bool same = r.ok == want_ok;
        if (same && want_ok) same = kj_repr(r.value) == j["repr"].get<std::string>();
        if (want_ok) accepted++;
        if (!same) {
            bad++;
            if (bad <= 20) {
                printf("fuzz %s: Python %s %s, here %s %s\n", j["text"].dump().c_str(), want_ok ? "accepts" : "rejects",
                       want_ok ? j["repr"].get<std::string>().c_str() : "", r.ok ? "accepts" : "rejects",
                       r.ok ? kj_repr(r.value).c_str() : r.error.c_str());
            }
        }
    }
    CHECK(n == 20000);
    CHECK(accepted > 500);  // the fuzz must exercise the accepting paths too
    CHECK(bad == 0);
}

void test_py_literal_tuple_survives() {
    // RatOS stores colours as tuples; the template engine prints them whole
    auto r = py_literal_eval("(0.0, 1.0, 1.0)");
    CHECK(r.ok);
    CHECK(kj_repr(r.value) == "(0.0, 1.0, 1.0)");
    CHECK(r.value->kind == jinja::value_kind::TUPLE);
    auto one = py_literal_eval("(1)");
    CHECK(one.ok && one.value->kind == jinja::value_kind::INTEGER);
    auto two = py_literal_eval("1,2");
    CHECK(two.ok && two.value->kind == jinja::value_kind::TUPLE);
}

}  // namespace gcrt
