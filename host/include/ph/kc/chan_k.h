// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace ph::kc::chan {
class KLog {                 // channel K: {"i":n,"g":g,"text":"..."}; g = the G-code line counter - 1 (-1 before the first line: always -1 in plan 2)
public:
    void write(std::string_view text, int64_t g);
    size_t size() const;
    std::vector<std::string> lines() const;                   // the rows as write_jsonl writes them (without the line end)
    void write_jsonl(std::FILE* f) const;
private:
    std::vector<std::pair<int64_t, std::string>> rows_;       // (g, text) per row
};
}  // namespace ph::kc::chan
