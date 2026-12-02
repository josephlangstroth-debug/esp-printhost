// SPDX-License-Identifier: GPL-3.0-only
// The autosave block of Klipper's ConfigAutoSave (klippy/configfile.py:236-313 at the pin): find the block, comment out the
// options the regular configuration already defines, merge. Result codes, no exceptions.
#pragma once
#include "ph/cfg/store.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace ph::cfg {

constexpr std::string_view kAutosaveHeader =
    "\n#*# <---------------------- SAVE_CONFIG ---------------------->\n#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.\n#*#\n";  // configfile.py:239-243

// Origin::file of options merged from the block into the regular store (source '*AUTOSAVE*'): it is no entry of files().
constexpr uint16_t kAutosaveFile = 0xFFFF;

struct AutosaveSplit {
    std::string regular;   // regular_data
    std::string autosave;  // "" means falsy: corrupt. No header and no corruption gives "\n\n".
    int warning = 0;       // 0 none; 1 "... - autosave state corrupted"; 2 "... - modifications after header"
};

AutosaveSplit find_autosave_data(std::string_view data);                              // configfile.py:254-276
// The same, consuming `data`: `regular` is the moved text cut in place (no second copy of a large file); `data` is left empty.
AutosaveSplit find_autosave_data_inplace(std::string&& data);
std::string strip_duplicates(std::string_view data, const ConfigStore& fileconfig);   // configfile.py:277-300, its own tokenizer
extern const char* const kAutosaveWarningText[3];                                     // [0] is "", [1] and [2] as in configfile.py:261-262, 270-271

}  // namespace ph::cfg
