// SPDX-License-Identifier: GPL-3.0-only
#include "tests.h"

#include "ph/gcode_rt/shlex.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <string>
#include <vector>

using ph::gc::shlex_split;

namespace gcrt {

// one case: Python's token list, or null for ValueError. Returns true when the C++ port agrees.
static bool case_agrees(const nlohmann::json& c) {
    std::string text = c["text"];
    std::vector<std::string> got;
    bool ok = shlex_split(text, got);
    const auto& want = c["tokens"];
    bool same;
    if (want.is_null()) {
        same = !ok && got.empty();
    } else {
        same = ok && got.size() == want.size();
        for (size_t i = 0; same && i < got.size(); i++) same = got[i] == want[i].get<std::string>();
    }
    if (!same) printf("shlex %s: expected %s\n", c["text"].dump().c_str(), want.dump().c_str());
    return same;
}

void test_shlex_vectors() {
    std::string path = std::string(vector_dir()) + "/shlex.json";
    std::ifstream f(path);
    if (!f) {
        printf("cannot open %s: restore it from git or run gen_vectors.py --update\n", path.c_str());
        CHECK(false);
        return;
    }
    auto j = nlohmann::json::parse(f);
    CHECK(j["cases"].size() >= 30);
    for (const auto& c : j["cases"]) CHECK(case_agrees(c));
}

void test_shlex_fuzz_20000() {
    std::string path = std::string(vector_dir()) + "/fuzz/shlex_fuzz.jsonl";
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
        if (!case_agrees(nlohmann::json::parse(line))) bad++;
        if (bad > 20) break;  // enough output
    }
    CHECK(n == 20000);
    CHECK(bad == 0);
}

}  // namespace gcrt
