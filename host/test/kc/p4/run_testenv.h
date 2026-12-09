// SPDX-License-Identifier: GPL-3.0-only
// Test helpers of the run track (contract 3.3, Changes 16 and 29): header-only, every name prefixed ru_ or Ru, every function inline and every name in an
// anonymous namespace, because all plan 3 tests link into the one kc_p4_tests (contract 3.7). No test names.
#pragma once
#include <exception>
#include <functional>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/registry.h"

namespace {

// the what() of the std::exception that f throws, "" when none
inline std::string ru_what_of(const std::function<void()>& f) {
    try { f(); } catch (const std::exception& e) { return e.what(); }
    return std::string();
}

// each E line reduced to <ev>|<a>|<b>: a the first present of name event cmd op msg k, b the value of owner or by (empty when absent or null); a copy of
// evs of host/test/kc/p3/test_core_gcode.cpp
inline std::vector<std::string> ru_evs(const std::vector<std::string>& rows) {
    std::vector<std::string> out;
    for (const std::string& line : rows) {
        nlohmann::json j = nlohmann::json::parse(line);
        std::string a, b;
        for (const char* k : {"name", "event", "cmd", "op", "msg", "k"}) {
            if (!j.contains(k)) continue;
            a = j[k].is_string() ? j[k].get<std::string>() : j[k].dump();
            break;
        }
        for (const char* k : {"owner", "by"}) {
            if (!j.contains(k) || j[k].is_null()) continue;
            b = j[k].get<std::string>();
            break;
        }
        out.push_back(j["ev"].get<std::string>() + "|" + a + "|" + b);
    }
    return out;
}

// each K row {"i":<i>,"g":<g>,"text":"<t>"} (the form of chan_k.cpp) reduced to <g>|<t>, the JSON escapes of <t> kept as written (a newline is the two
// characters \n); a row of any other shape is kept whole, so that the check that reads it fails and shows it
inline std::vector<std::string> ru_k(const std::vector<std::string>& rows) {
    static const std::string kG = ",\"g\":";
    static const std::string kText = ",\"text\":\"";
    std::vector<std::string> out;
    for (const std::string& row : rows) {
        const size_t g = row.find(kG);
        const size_t t = g == std::string::npos ? std::string::npos : row.find(kText, g + kG.size());
        const size_t body = t == std::string::npos ? 0 : t + kText.size();
        if (row.rfind("{\"i\":", 0) != 0 || t == std::string::npos || row.size() < body + 2 || row.compare(row.size() - 2, 2, "\"}") != 0) {
            out.push_back(row);
            continue;
        }
        out.push_back(row.substr(g + kG.size(), t - g - kG.size()) + "|" + row.substr(body, row.size() - 2 - body));
    }
    return out;
}

// the GCodeCommand of one source line as the dispatcher builds it: parse_line, an empty respond callback, and reparse_extended() when the name is not a
// traditional G-code (gcode.py:191-208 and the register_command wrapper of gcode.py:134-140)
inline ph::gc::GCodeCommand ru_cmd(const std::string& line, bool need_ack = false) {
    ph::gc::ParsedLine p = ph::gc::parse_line(line);
    ph::gc::GCodeCommand g(p.cmd, p.origline, p.params, need_ack, {});
    if (!ph::gc::CommandRegistry::is_traditional(g.command())) g.reparse_extended();
    return g;
}

}  // namespace
