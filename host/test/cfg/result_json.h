// SPDX-License-Identifier: GPL-3.0-only
// Test kit: the loader's state in the JSON shape of the oracle results (vectors/reader), and the single-buffer parser replay.
#pragma once
#include "ph/cfg/store.h"

#include <nlohmann/json.hpp>

namespace cfgt {

// [{"name", "options": [[k, v], ...]}] in first-appearance order ([DEFAULT] not included).
nlohmann::json store_sections_json(const ph::cfg::ConfigStore& st);
// [[k, v], ...] of [DEFAULT].
nlohmann::json store_defaults_json(const ph::cfg::ConfigStore& st);
// One append_fileconfig of the case's `main` file text with source = main. Text-mode newline translation (CRLF and lone CR to LF)
// is applied first, as Klipper's open() does. Returns {"ok", "error": null | {"class", "text", "inexact"}, "host": [issue codes], "sections", "defaults"}
// or {"skip": "<reason>"} for inputs that belong to the file reader of Task 8 (no main file, a directory, invalid UTF-8).
nlohmann::json run_parser_case(const nlohmann::json& c);

}  // namespace cfgt
