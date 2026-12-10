// SPDX-License-Identifier: GPL-3.0-only
// ConfigFileObject (contract 4.8, 4.9, configfile.py:466-536): the registry object "configfile". The constructor registers SAVE_CONFIG; the object owns the access
// tracker and the deprecation log that every Config of the root shares. read_main_config builds the raw config of the status; check_unused_options
// (klippy.py:127) builds the settings list the writer of chan_cfg.cpp serializes; get_status assembles the status dict (contract 4.9).
#include <ph/kc/configfile.h>
#include "ph/cfg/diag.h"
#include "ph/cfg/pyrules.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/printer.h>
#include <map>
#include <string>
#include <string_view>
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
    // _build_status_config (configfile.py:521-526): every section of the merged config in stored order, each a Dict of options(section) (own options, then the
    // [DEFAULT] keys) with the raw text section.get(option, note_valid=False) returns (nothing is noted in the tracker)
    const ph::cfg::ConfigStore& store = *loaded_->config;
    StatusVal raw = StatusVal::dict();
    std::vector<std::string_view> opts;
    for (const ph::cfg::SectionRec& s : store.sections()) {
        const std::string_view name = store.name_of(s);
        StatusVal section = StatusVal::dict();
        store.options(name, opts);
        for (std::string_view o : opts) section.set(std::string(o), StatusVal::str(std::string(store.get_raw(name, o).value())));
        raw.set(std::string(name), std::move(section));
    }
    config_status_ = std::move(raw);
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

// ---- plan 3 (contract 4.9, D12; wrt) ----

namespace {
// a typed setting as the status holds it: None, Bool, Int, real, Str; a Tuple becomes a List (element by element)
StatusVal status_of(const PyVal& v) {
    switch (v.kind) {
    case PyVal::Kind::None: return StatusVal::none();
    case PyVal::Kind::Bool: return StatusVal::boolean(v.b);
    case PyVal::Kind::Int: return StatusVal::integer(v.i);
    case PyVal::Kind::Float: return StatusVal::real(v.f);
    case PyVal::Kind::Str: return StatusVal::str(v.s);
    case PyVal::Kind::Tuple: break;
    }
    StatusVal l = StatusVal::list();
    for (const PyVal& e : v.t) l.push(status_of(e));
    return l;
}
}  // namespace

// PrinterConfig.get_status (configfile.py:527-532): config and warnings, then ConfigAutoSave.get_status (:314-316), then ConfigValidate.get_status (:457-458)
StatusVal ConfigFileObject::get_status(double) {
    StatusVal warnings = StatusVal::list();   // runtime_warning / deprecate (:499-519): the keys in the order the Python dicts are built
    for (const ph::cfg::DeprecationLog::Warning& w : deprecations_.status_warnings()) {
        StatusVal d = StatusVal::dict();
        d.set("type", StatusVal::str(w.type));
        if (w.type == "deprecated_value") d.set("value", StatusVal::str(w.value.value_or(std::string())));
        d.set("message", StatusVal::str(w.message));
        if (w.type != "runtime_warning") {
            d.set("section", StatusVal::str(w.section));
            d.set("option", StatusVal::str(w.option));
        }
        warnings.push(std::move(d));
    }
    // _build_status_settings (:453-456): setdefault(section, {})[option] = value over the settings in list order
    std::vector<std::pair<std::string, StatusVal>> groups;
    std::map<std::string, size_t> group_of;
    for (const SettingLine& l : settings_) {
        auto it = group_of.find(l.section);
        if (it == group_of.end()) {
            it = group_of.emplace(l.section, groups.size()).first;
            groups.emplace_back(l.section, StatusVal::dict());
        }
        groups[it->second].second.set(l.option, status_of(l.value));
    }
    StatusVal settings = StatusVal::dict();
    for (auto& g : groups) settings.set(std::move(g.first), std::move(g.second));
    StatusVal st = StatusVal::dict();
    st.set("config", config_status_);
    st.set("warnings", std::move(warnings));
    st.set("save_config_pending", StatusVal::boolean(false));   // W.10 keeps the pending state
    st.set("save_config_pending_items", StatusVal::dict());
    st.set("settings", std::move(settings));
    return st;
}

// configfile.py:317-330
void ConfigFileObject::set(const std::string&, const std::string&, const PyVal&) { throw NotPortedError("ConfigFileObject.set", 3); }

// configfile.py:331-343
void ConfigFileObject::remove_section(const std::string&) { throw NotPortedError("ConfigFileObject.remove_section", 3); }

// the attribute ConfigAutoSave.save_config_pending (configfile.py:250, 329, 337)
bool ConfigFileObject::save_config_pending() const { throw NotPortedError("ConfigFileObject.save_config_pending", 3); }

}  // namespace ph::kc
