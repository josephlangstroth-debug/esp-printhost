// SPDX-License-Identifier: GPL-3.0-only
// Test-side helpers for cfg_tests (header-only; nlohmann/json is test code only).
#pragma once
#include "../check.h"

#include <nlohmann/json.hpp>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace cfgt {

// $CFGT_VECTORS if set, else the compiled-in source directory test/cfg/vectors.
inline const char* vector_dir() {
    const char* e = std::getenv("CFGT_VECTORS");
    return e && *e ? e : CFGT_VECTOR_DIR;
}

// JSON lines; lines starting with '#' and empty lines are skipped. A missing file is a failed check that prints the path.
inline std::vector<nlohmann::json> read_jsonl(const std::string& path) {
    std::vector<nlohmann::json> out;
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        std::printf("missing vector file: %s\n", path.c_str());
        CHECK(false);
        return out;
    }
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        out.push_back(nlohmann::json::parse(line));
    }
    return out;
}

inline std::string hex_decode(const std::string& h) {
    std::string r;
    auto v = [](char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; };
    for (size_t i = 0; i + 1 < h.size(); i += 2) r += static_cast<char>(v(h[i]) * 16 + v(h[i + 1]));
    return r;
}

}  // namespace cfgt
