// SPDX-License-Identifier: GPL-3.0-only
// The macro and delayed_gcode sections of a loaded configuration as the specs of the macro runtime (ph_cfg_gcrt: links ph_gcode_rt for
// the spec types). Reads exactly what GCodeMacro.__init__ (gcode_macro.py:130-168) and DelayedGcode.__init__ (delayed_gcode.py:11-17)
// read, in the same order, through ConfigWrapper, so the access tracker records the same (section, option, value) entries.
#pragma once
#include "ph/cfg/diag.h"
#include "ph/cfg/loader.h"
#include "ph/cfg/wrapper.h"
#include "ph/gcode_rt/macro.h"

#include <vector>

namespace ph::cfg {

// Every section of loaded.config in sections() order (klippy.py:_read_config visits them as get_prefix_sections('')):
//  - section_module() of the name (a whitespace-only name is the Error section.no-module-name and is skipped);
//  - first word `gcode_macro` with two or more words: the reads of GCodeMacro, in order: more than two words is
//    "Name of section '<section>' contains illegal whitespace"; get('gcode') (required, raw); get('rename_existing', None);
//    get('description', 'G-Code macro'); then get(option) for each of get_prefix_options('variable_') in options() order, kept as
//    (option without the prefix, raw text);
//  - first word `delayed_gcode` with two or more words: get('gcode'), getfloat('initial_duration', 0.0, minval=0.0); the name is the
//    second word and extra words are not checked (design 9.1 amendment);
//  - a bare `[gcode_macro]` (template factory, no reads) and a bare `[delayed_gcode]` (no load_config) are skipped.
// Errors go to `report` through a ModuleRunner (module.error, klipper_text = Klipper's text), collect-all; a section with an Error
// produces no spec. The `rename of different types` and `is not a valid literal` checks stay in MacroStore::load_macro (design 9.1).
void macro_specs(const Loaded& loaded, AccessTracker& tracker, std::vector<gc::MacroSpec>& macros, std::vector<gc::DelayedSpec>& delayed,
                 LoadReport& report);

// The reads of ONE section, for a caller that meets the sections one at a time (the same reads as macro_specs, same order, same tracker entries).
// `words` is the number of words of `section` (more than two is the illegal-whitespace ConfigError). Errors are thrown, not collected.
gc::MacroSpec read_macro_spec(ConfigWrapper& w, const std::string& section, size_t words);
gc::DelayedSpec read_delayed_spec(ConfigWrapper& w, const std::string& section);

}  // namespace ph::cfg
