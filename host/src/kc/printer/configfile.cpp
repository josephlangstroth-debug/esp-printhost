// SPDX-License-Identifier: GPL-3.0-only
// ConfigFileObject (contract 4.8, configfile.py:466-519): the registry object "configfile". The constructor registers SAVE_CONFIG; the object owns the access
// tracker and the deprecation log that every Config of the root shares. check_unused_options is defined with the settings writer (C.10).
#include <ph/kc/configfile.h>
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/printer.h>
#include <utility>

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

ph::cfg::AccessTracker& ConfigFileObject::tracker() { return tracker_; }
ph::cfg::DeprecationLog& ConfigFileObject::deprecations() { return deprecations_; }
const ph::cfg::Loaded& ConfigFileObject::loaded() const { return *loaded_; }
const std::vector<SettingLine>& ConfigFileObject::settings() const { return settings_; }
void ConfigFileObject::runtime_warning(std::string msg) { deprecations_.runtime_warning(std::move(msg)); }
void ConfigFileObject::deprecate(std::string section, std::string option, std::optional<std::string> value, std::string msg) {
    deprecations_.deprecate(std::move(section), std::move(option), std::move(value), std::move(msg));
}

}  // namespace ph::kc
