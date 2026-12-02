// SPDX-License-Identifier: GPL-3.0-only
// The fuzz machinery of the test kit (plan Task 18): edit descriptors, canonical JSON, and the check of one fuzz case line against
// the loader. The same code serves `cfg_diff fuzz` and the committed slices in cfg_tests.
#pragma once
#include "compare.h"

#include <nlohmann/json.hpp>

#include <string>

namespace cfgt {

// The six edit operations of gen_fuzz.py (ins, del, dup, rep, trunc, swap), applied in order with clamping: pos = min(pos, size),
// len = min(len, size - pos), `at` = min(at, size), swap lines i and j taken modulo the line count of the '\n'-split text. An unknown
// op is ignored.
std::string apply_edits(std::string text, const nlohmann::json& edits);

// Canonical JSON as gen_fuzz.py writes it: compact, ensure_ascii with lower-case \uXXXX and surrogate pairs, object keys sorted
// (nlohmann::json keeps them sorted), arrays in order. Invalid UTF-8 in a string is replaced (never thrown).
std::string canon_json(const nlohmann::json& j);
// SHA-256 (hex) of canon_json(j).
std::string canon_sha(const nlohmann::json& j);

struct FuzzEnv {
    std::string seeds_dir;   // host/test/cfg/fuzz-seeds (small.cfg, blocks.cfg, support.json)
    std::string chains_dir;  // host/test/cfg/ref/chains (the oracle root is <chains_dir>/../oracle-root)
};

struct FuzzResult {
    Verdict verdict = Verdict::Exact;
    std::string what;  // for a Mismatch: ids, texts and summaries of both sides (at most a few hundred bytes)
};

// Replays one case line of host/test/cfg/fuzz/<kind>-*.jsonl or vectors/fuzz-slice/<kind>.jsonl (kind: reader, getter, glob, pins, save).
// Classes (design 15.2): Exact, Inexact (both fail with the same class, the Klipper text carries a non-ASCII repr: class and files
// compared), HostRefused (the host's first Error is host-only; compared on the first Klipper-class diagnostic when Klipper failed),
// Mismatch (anything else).
FuzzResult fuzz_check(const std::string& kind, const nlohmann::json& line, const FuzzEnv& env);

// The host's full result for a line, for `cfg_diff explain` (reader: result_json of the load; getter, pins: the result; glob: the matches;
// save: the whole save result, or {ok, error, set_results, text} for a real chain), to diff against `gen_fuzz.py --explain`.
nlohmann::json fuzz_host_result(const std::string& kind, const nlohmann::json& line, const FuzzEnv& env);

}  // namespace cfgt
