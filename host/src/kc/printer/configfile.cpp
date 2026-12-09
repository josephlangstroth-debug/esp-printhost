// SPDX-License-Identifier: GPL-3.0-only
// ConfigFileObject (contract 4.8, configfile.py:466-519): the registry object "configfile". The constructor registers SAVE_CONFIG; the object owns the access
// tracker and the deprecation log that every Config of the root shares. check_unused_options (klippy.py:127) builds the settings list the writer of chan_cfg.cpp
// serializes.
#include <ph/kc/configfile.h>
#include "ph/cfg/diag.h"
#include "ph/cfg/pyrules.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/printer.h>
#include <map>
#include <utility>
#include <vector>

namespace ph::kc {

ConfigFileObject::ConfigFileObject(Printer& printer, std::shared_ptr<const ph::cfg::Loaded> loaded) : printer_(printer), loaded_(std::move(loaded)) {
    // ConfigAutoSave.__init__ (configfile.py:252): the command is registered for the ready table only; its body is a shell (plan 4)
    printer.gcode().register_command("SAVE_CONFIG", lbl::ConfigAutoSaveCmdSAVECONFIG,
                                     [](ph::gc::GCodeCommand&) -> ph::gc::Step { throw NotPortedError("ConfigAutoSave.cmd_SAVE_CONFIG", 4); },
                                     false, std::string("Overwrite config file and restart"));
}

Config ConfigFileObject::read_main_config() {
    return Config(printer_, ph::cfg::ConfigWrapper(*loaded_->config, tracker_, "printer", &deprecations_));
}

void ConfigFileObject::check_unused_options(Config&) {
    const auto flat = tracker_.items();   // the flat access order, copied before the check as hooks.py does (contract 5.2 step 1)
    ph::cfg::LoadReport report;
    std::vector<ph::cfg::SettingEntry> entries;
    ph::cfg::check_unused(*loaded_->config, tracker_, *loaded_->autosave, printer_.registry().names(), report, entries);
    if (const ph::cfg::Diag* first = report.klipper_first()) throw ConfigError(first->klipper_text);   // nothing cleared, settings_ stays empty
    std::map<std::pair<std::string, std::string>, size_t> position;
    for (size_t i = 0; i < flat.size(); i++) position.emplace(flat[i].first, i);
    const auto& sections = loaded_->config->sections();
    std::vector<SettingLine> lines;
    lines.reserve(entries.size());
    for (ph::cfg::SettingEntry& e : entries) {
        bool in_file = false;   // some section of the merged config, [DEFAULT] through has_option, holds the option
        for (const auto& s : sections) {
            const std::string_view name = loaded_->config->name_of(s);
            if (ph::cfg::ascii_lower(name) == e.section && loaded_->config->has_option(name, e.option)) { in_file = true; break; }
        }
        lines.push_back(SettingLine{e.section, e.option, std::move(e.value), position.at({e.section, e.option}), in_file});
    }
    settings_ = std::move(lines);
    tracker_.clear();
}

ph::cfg::AccessTracker& ConfigFileObject::tracker() { return tracker_; }
ph::cfg::DeprecationLog& ConfigFileObject::deprecations() { return deprecations_; }
const ph::cfg::Loaded& ConfigFileObject::loaded() const { return *loaded_; }
const std::vector<SettingLine>& ConfigFileObject::settings() const { return settings_; }
void ConfigFileObject::runtime_warning(std::string msg) { deprecations_.runtime_warning(std::move(msg)); }
void ConfigFileObject::deprecate(std::string section, std::string option, std::optional<std::string> value, std::string msg) {
    deprecations_.deprecate(std::move(section), std::move(option), std::move(value), std::move(msg));
}

// ---- plan 3 (contract 4.9, D12; wrt): NotPortedError stubs of T0.7 ----

// configfile.py:525-536
StatusVal ConfigFileObject::get_status(double) { throw NotPortedError("ConfigFileObject.get_status", 3); }

// configfile.py:317-330
void ConfigFileObject::set(const std::string&, const std::string&, const PyVal&) { throw NotPortedError("ConfigFileObject.set", 3); }

// configfile.py:331-343
void ConfigFileObject::remove_section(const std::string&) { throw NotPortedError("ConfigFileObject.remove_section", 3); }

// the attribute ConfigAutoSave.save_config_pending (configfile.py:250, 329, 337)
bool ConfigFileObject::save_config_pending() const { throw NotPortedError("ConfigFileObject.save_config_pending", 3); }

}  // namespace ph::kc
