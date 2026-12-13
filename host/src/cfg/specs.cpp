// SPDX-License-Identifier: GPL-3.0-only
#include "ph/cfg/specs.h"

#include "ph/cfg/modules.h"

#include <string>

namespace ph::cfg {

namespace {

constexpr std::string_view kVariablePrefix = "variable_";

gc::MacroSpec read_macro(ConfigWrapper& w, const std::string& section, size_t words) {
    if (words > 2) throw ConfigError("Name of section '" + section + "' contains illegal whitespace");
    gc::MacroSpec m;
    m.section = section;
    m.gcode = w.get("gcode").s;
    PyVal rename = w.get("rename_existing", PyVal::none());
    if (rename.kind == PyVal::Kind::Str) m.rename_existing = rename.s;
    m.description = w.get("description", PyVal::str("G-Code macro")).s;
    for (const std::string& option : w.get_prefix_options(kVariablePrefix))
        m.variables.emplace_back(option.substr(kVariablePrefix.size()), w.get(option).s);
    return m;
}

gc::DelayedSpec read_delayed(ConfigWrapper& w, const std::string& section) {
    gc::DelayedSpec d;
    d.section = section;
    d.gcode = w.get("gcode").s;
    d.initial_duration = w.getfloat("initial_duration", PyVal::real(0.0), PyNum::real(0.0)).f;
    return d;
}

}  // namespace

void macro_specs(const Loaded& loaded, AccessTracker& tracker, std::vector<gc::MacroSpec>& macros, std::vector<gc::DelayedSpec>& delayed,
                 LoadReport& report) {
    const ConfigStore& store = *loaded.config;
    ModuleRunner runner{report};
    for (const SectionRec& rec : store.sections()) {
        const std::string name(store.name_of(rec));
        std::optional<std::string> module = section_module(name, report);
        if (!module) continue;
        const std::vector<std::string> words = py_split_words(name);
        if (words.size() < 2) continue;  // `[gcode_macro]` runs the template factory (no reads), `[delayed_gcode]` has no load_config
        if (*module == "gcode_macro") {
            runner.run(name, [&] {
                ConfigWrapper w(store, tracker, name);
                macros.push_back(read_macro(w, name, words.size()));
            });
        } else if (*module == "delayed_gcode") {
            runner.run(name, [&] {
                ConfigWrapper w(store, tracker, name);
                delayed.push_back(read_delayed(w, name));
            });
        }
    }
}

gc::MacroSpec read_macro_spec(ConfigWrapper& w, const std::string& section, size_t words) { return read_macro(w, section, words); }

gc::DelayedSpec read_delayed_spec(ConfigWrapper& w, const std::string& section) { return read_delayed(w, section); }

}  // namespace ph::cfg
