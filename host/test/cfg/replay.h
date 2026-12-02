// SPDX-License-Identifier: GPL-3.0-only
// Replay of the unit-vector and fuzz cases of the single-module oracles (getters, pins, glob, save_variables): shared by cfg_tests,
// cfg_diff fuzz and cfg_diff gate. Each function returns the host's result in the oracle's shape.
#pragma once
#include "ph/cfg/pins.h"

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace cfgt {

// A wrapper case {"cfg", "autosave", "objects", "calls"} (oracle_wrapper.run_case): {"results", "tracker", "warnings", "check"}, or
// {"load_failed": true} when the host cannot load the main file.
nlohmann::json run_wrapper_case(const nlohmann::json& c);
// A pins case {"chips", "ops"} (oracle_pins.run_pins_case): {"results", "state"}.
nlohmann::json run_pins_case(const nlohmann::json& c);
// {chip: {"aliases": {...}, "reserved": {...}}} of every registered chip, in the oracle's shape.
nlohmann::json pins_state_json(ph::cfg::PinSpace& ps);
// A glob case {"files", "pattern"} (a key ending in '/' is a directory; "dirs" lists more): the sorted matches below /v.
std::vector<std::string> run_glob_case(const nlohmann::json& c);
// A vars.jsonl case (op read | save) against its expectation: empty when equal, else what differs.
std::string vars_case_diff(const nlohmann::json& c);

}  // namespace cfgt
