// SPDX-License-Identifier: GPL-3.0-only
// ConfigValidate.check_unused (klippy/configfile.py:416-460 at the pin): sections and options nobody read are errors.
#pragma once
#include "ph/cfg/diag.h"
#include "ph/cfg/pyval.h"
#include "ph/cfg/store.h"
#include "ph/cfg/wrapper.h"

#include <set>
#include <string>
#include <vector>

namespace ph::cfg {

struct SettingEntry {  // phase 2 replaces the strings by indexes
    std::string section, option;
    PyVal value;
};

// `objects`: names of the registered printer objects exactly as registered (NOT lower-cased: Klipper tests `section.lower() in
// valid_sections`, so an object registered with capitals never matches). Klipper raises at the first problem; this collects all,
// the first one flagged klipper_first. Texts: "Section '%s' is not a valid config section" (name lower-cased) and
// "Option '%s' is not valid in section '%s'" (both lower-cased); codes config.section-unknown and config.option-unknown.
// The sections of an unknown section are not checked (Klipper never gets there). `settings` (_build_status_settings: the tracker's
// own items, grouped by section in first-appearance order, options in tracker order) is filled only when this call added no Error.
// The autosave exemption iterates autosave.sections() and options(section) of the AUTOSAVE store only, so a [DEFAULT] key of the
// block is exempt for every section the block names, and for none when it names no other section.
void check_unused(const ConfigStore& config, const AccessTracker& tracker, const ConfigStore& autosave, const std::set<std::string>& objects,
                  LoadReport& report, std::vector<SettingEntry>& settings);

}  // namespace ph::cfg
