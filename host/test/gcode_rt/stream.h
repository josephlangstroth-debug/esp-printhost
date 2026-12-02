// SPDX-License-Identifier: GPL-3.0-only
// Test kit: reading and comparing the event streams of the runtime oracle (scenarios/expected/*.jsonl).
#pragma once
#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace ph::gc::testkit {

using json = nlohmann::ordered_json;

// Like ==, but a number of one kind never equals another (5 vs 5.0), a bool never equals a number, and objects
// compare key by key IN ORDER (the streams are exact, including the first-write order of fx).
bool strict_equal(const json& a, const json& b);

// The only text relaxations of the stream comparison (Decision 6 (a) and (b)); applied to the text of a say and
// to the error of a job or timer event. A leading "// " or "!! " is kept.
//   [prefix]Error evaluating '<name>': <rest>, rest not starting "gcode.CommandError: " (nor being "gcode.CommandError"
//   alone, the text of an empty message, which is kept as it is)
//       -> [prefix]Error evaluating '<name>': <engine error>   (the whole rest, also later lines, is dropped)
//   [prefix]Unable to parse '<value>' as a literal: <reason>  -> cut after "as a literal: "
std::string normalize_message(const std::string& text);

struct StreamDiff {
    bool same;
    std::string description;  // empty when same
    size_t index = 0;         // of the first differing event (0 when same)
};
// Event by event: strict_equal after normalize_message. The description names the first differing index, both
// events (or "<missing>") and the 3 events before it.
StreamDiff compare_streams(const std::vector<json>& golden, const std::vector<json>& got);

// One JSON document per non-empty line. Throws std::runtime_error when the file cannot be read.
std::vector<json> read_jsonl(const std::string& path);

// Path of rel under host/, found from this source file's own path (the __FILE__ trick of repo_file in
// test_toolhead.cpp), so tests run from any build directory.
std::string hostsrc_path(const std::string& rel);

}  // namespace ph::gc::testkit
