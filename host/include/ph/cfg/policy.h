// SPDX-License-Identifier: GPL-3.0-only
// The default-deny section policy (design 11.2): what the host does with each kind of config section. A kind with no row blocks.
#pragma once
#include "ph/cfg/diag.h"
#include "ph/cfg/store.h"

#include <cstddef>
#include <map>
#include <string>
#include <string_view>

namespace ph::cfg {

enum class Impl { Implemented, SchemaOnly, Absent, Unimplementable, UnknownToKlipper };
enum class Risk { None, Ui, Print, Motion, Heater, Pin, Monitor };
enum class Disp { Note, Warn, BlockPrint, BlockAll };

struct OptInfo {
    std::string_view option;
    Disp disp;
    std::string_view reason;
};

struct KindInfo {
    std::string_view kind;
    bool prefix;  // sections of this kind carry a name after the module word ("gcode_macro NAME")
    Impl impl;
    Risk risk;
    Disp disp;
    bool reviewed;  // false until the owner approves decision O3
    const OptInfo* options;
    size_t n_options;
    std::string_view reason;
};

// module = section.split()[0] (klippy.py load_object); binary search over a table sorted by kind. nullptr when there is no row.
const KindInfo* find_kind(std::string_view section_name);
size_t kind_count();
const KindInfo& kind_at(size_t i);

// kind -> reason. Lives in the bindings file in phase 4; here only the type.
struct Overrides {
    std::map<std::string, std::string> waived;
};

// One Diag per KIND present, in first-appearance order of the kinds (section = the first section of that kind, text
// "[host] <kind> (<n> sections): <reason>"): Note -> Sev::Note, Warn -> Sev::Warn, BlockPrint and BlockAll -> Sev::Block with code
// "section.block"; a kind with no row -> Block "section.unlisted". Option rows: one Diag per present option ("option.block" or
// "option.warn", option set). A waived kind keeps its Diag with waived = true and gets a Note "override.used". Last, one Note
// "policy.unreviewed" with the number of table rows this configuration uses whose `reviewed` is false.
// skew_correction: Warn while no section named "skew_correction <name>" exists, Block when one does.
void classify(const ConfigStore& config, const Overrides& overrides, LoadReport& report);

}  // namespace ph::cfg
