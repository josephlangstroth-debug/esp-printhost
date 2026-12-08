// SPDX-License-Identifier: GPL-3.0-only
// JSON-lines reader for kc tests (needs <nlohmann/json.hpp>: kc_test_exe, kc_tool_exe and kc_testmain add third_party as a SYSTEM include).
#pragma once
#include "kctest.h"
#include <fstream>
#include <nlohmann/json.hpp>

namespace kct {
// One JSON value per line; empty (or blank) lines and lines starting with '#' are skipped. A missing file skips the running test with
// "missing data file: <path>". A line that is not JSON throws (the test fails).
inline std::vector<nlohmann::json> read_jsonl(const std::string& path) {
    std::ifstream f(path);
    if (!f) skip_now(("missing data file: " + path).c_str());
    std::vector<nlohmann::json> rows;
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t i = line.find_first_not_of(" \t");
        if (i == std::string::npos || line[i] == '#') continue;
        rows.push_back(nlohmann::json::parse(line));
    }
    return rows;
}
}  // namespace kct
