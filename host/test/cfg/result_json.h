// SPDX-License-Identifier: GPL-3.0-only
// Test kit: the loader's state in the JSON shape of the oracle results (vectors/reader), and the single-buffer parser replay.
#pragma once
#include "ph/cfg/diag.h"
#include "ph/cfg/loader.h"
#include "ph/cfg/pyval.h"
#include "ph/cfg/save.h"
#include "ph/cfg/snapshot.h"
#include "ph/cfg/store.h"
#include "ph/cfg/wrapper.h"
#include "ph/gcode_rt/macro.h"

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


// raw_config as Klipper builds it (configfile.py:521-526): every section in order, its options() order (own, then [DEFAULT] keys).
nlohmann::json store_raw_config_json(const ph::cfg::ConfigStore& st);
// The Task 2 result of a case over the loader: files go into a MemBackend mounted at /v (a key ending in '/' is an empty directory,
// {"hex"} is raw bytes), load_main_config(main). Fields: ok (no Error at all), error (the first Klipper-class Error, else the first
// host Error: {"class", "text", "inexact", "klipper"}) or null, host (codes of host-only Errors), files, sections, defaults,
// host_first (the first Error in report order is host-only: a Klipper error at that point may have been replaced by it), autosave {found, sections,
// defaults} (the block alone), warnings (the autosave corruption strings), raw_config; on ok=false the lists
// other than `files` are [] and autosave.found is false.
// With via_pack the files below /v are packed (pack_build, normalize = false, so every byte reaches the reader unchanged) into one RPK1
// image and served by a PackBackend mounted at /v; a directory key (a pack holds no empty directories) is served by a MemBackend
// overlay that the pack backend shadows for everything it has. The result must equal the direct run.
nlohmann::json run_reader_case(const nlohmann::json& c, bool via_pack = false);
// The same fields for a loader result.
nlohmann::json result_json(const ph::cfg::Loaded& loaded);

// A save case ({"files", "main", "ops", "after_load"?}): load_main_config over a MemBackend mounted at /v, AutoSave from Loaded::autosave,
// the ops (set: PyVal::to_str of the tagged value; remove_section), then `after_load` ({path: text | null}: rewritten or deleted
// between the load and SAVE_CONFIG), plan with FixedClock("-20260101_120000"), apply, and the load of the main file afterwards.
// Result in the shape of oracle_save.run_case: {"ok", "error" (text or null), "set_results" ([0 | -1] per op), "pending" {"pending",
// "items"}, "files" ({path: text} of every file below /v), "restart", "reload" (result_json of the second load)}.
nlohmann::json run_save_case(const nlohmann::json& c);
// The pending status as {"pending", "items": [[section, [[k, v]...] | null]]}.
nlohmann::json pending_json(const ph::cfg::PendingStatus& p);

// Tagged JSON of getter values (plan decision 9): {"none": true}, {"bool": true}, {"int": "-12"}, {"float": "0.0"} (the repr text, so 0 and
// 0.0 differ and nan and inf survive), {"str": ".."}, {"tuple": [..]}. PyNum is {"int": "0"} or {"float": "0.0"}; null is "no bound".
nlohmann::json pyval_to_json(const ph::cfg::PyVal& v);
ph::cfg::PyVal pyval_from_json(const nlohmann::json& j);
ph::cfg::PyNum pynum_from_json(const nlohmann::json& j);

// load_pin_objects over a loaded configuration, in the shape of oracle_pins.chain_result: {"chips" (registration order), "objects"
// (sorted), "state" ({chip: {"aliases", "reserved"}}), "error" (the first Klipper-class Error text or null), "tracker"
// ([[section, option, tagged value], ...] in access order)}.
nlohmann::json pins_chain_json(const ph::cfg::Loaded& loaded);

// The access tracker as [[section, option, tagged value], ...] in access order.
nlohmann::json tracker_json(const ph::cfg::AccessTracker& tr);

// macro_specs output in the shape of macros_raw.json: {"macros": [{"section", "gcode", "variables": [[name, text]], "rename_existing"
// (text or null), "description"}], "delayed": [{"section", "gcode", "initial_duration" (always a JSON float)}]}.
nlohmann::json specs_json(const std::vector<ph::gc::MacroSpec>& macros, const std::vector<ph::gc::DelayedSpec>& delayed);

// {"config": {section: {option: text}} (options() order inside each object is not kept: JSON objects compare unordered; the section
// and option NAMES and values are exact), "settings": [[section, option, tagged value]], "warnings": [{"type", "message", "section",
// "option", "value" (text or null)}]}.
nlohmann::json snapshot_json(const ph::cfg::ConfigSnapshot& snapshot);

}  // namespace cfgt
