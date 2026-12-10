// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "ph/cfg/loader.h"
#include "ph/cfg/validate.h"
#include <ph/kc/config.h>
#include <ph/kc/module.h>
namespace ph::kc {
struct SettingLine { std::string section, option; PyVal value; size_t access_index; bool in_file; };   // one line of settings.jsonl (contract 5.2)

class ConfigFileObject : public Module {                    // PrinterConfig + ConfigAutoSave + ConfigValidate of configfile.py; registry name "configfile"
public:
    static constexpr const char* kLabel = "PrinterConfig";
    // PrinterConfig.__init__ (configfile.py:466-474) and ConfigAutoSave.__init__: registers SAVE_CONFIG through printer.gcode() with owner
    // "ConfigAutoSave.cmd_SAVE_CONFIG" and help "Overwrite config file and restart" (E row). The command body is a shell (NotPortedError, plan 4).
    ConfigFileObject(Printer& printer, std::shared_ptr<const ph::cfg::Loaded> loaded);
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    // read_main_config (configfile.py:482-489): the root wrapper named "printer" over loaded->config, sharing tracker() and deprecations().
    Config read_main_config();
    // klippy.py:127 (check_unused_options): throws ConfigError with Klipper's FIRST problem (Diag::klipper_first of ph::cfg::check_unused; text with the
    // section lower-cased, "Section '<s>' is not a valid config section" / "Option '<o>' is not valid in section '<s>'"). `objects` = Printer's registry names
    // exactly as registered (C17). On success: copies tracker().items() (the flat access order) BEFORE the call, builds settings() from the grouped output of
    // ph::cfg::check_unused (grouped order, first-access index = position in the flat copy, in_file = contract 5.2 rule, read from loaded().config: a section of
    // ConfigStore::sections() whose ascii-lower-cased name is `sec` and for which ConfigStore::has_option(name, opt) holds), then calls tracker().clear() as Klipper does.
    void check_unused_options(Config& root);
    ph::cfg::AccessTracker& tracker();
    ph::cfg::DeprecationLog& deprecations();
    const ph::cfg::Loaded& loaded() const;
    const std::vector<SettingLine>& settings() const;       // empty until check_unused_options succeeded
    void runtime_warning(std::string msg);                  // configfile.py:499-503
    void deprecate(std::string section, std::string option, std::optional<std::string> value, std::string msg);   // :504-519
    // ---- plan 3 (contract 4.9, D12; wrt) ----
    // configfile.py:525-536 key order: config, warnings, save_config_pending, save_config_pending_items, settings.
    //   config   = Dict {section: Dict {option: Str}} of the MERGED config (regular text, includes, autosave block), sections and options in the stored order, each value the raw text
    //              section.get(option, note_valid=False) returns (:521-526), built once at read_main_config;
    //   warnings = List of Dicts in runtime_warning/deprecate order (:499-519), key order as the Python builds them: {type, message} for a runtime warning, {type, message, section, option}
    //              for a deprecated option, {type, value, message, section, option} for a deprecated value (`value` is set first: :507-514);
    //   save_config_pending = Bool; save_config_pending_items = Dict {section: Dict {option: Str} or None};
    //   settings = Dict {section: Dict {option: typed value}} from settings() (a PyVal Tuple is a List).
    StatusVal get_status(double eventtime) override;
    // :317-330: ensures the section, svalue = str(value) (Int: decimal; Float: ph::gc::py_float_repr; Str as is; Bool "True"/"False"; None "None"), copy-on-write pending[section][option] = svalue
    // (a pending None for that section becomes a new Dict), save_config_pending = true
    void set(const std::string& section, const std::string& option, const PyVal& value);
    void remove_section(const std::string& section);          // :331-343: acts on the AUTOSAVE BLOCK alone (ConfigAutoSave.fileconfig, built at :310), never on the merged config or the regular text (Changes 26): a section of the autosave block or set this session becomes None in the pending items; a pending-only section is dropped
    bool save_config_pending() const;
private:                                                    // private members only: the interface above is frozen
    Printer& printer_;
    std::shared_ptr<const ph::cfg::Loaded> loaded_;
    ph::cfg::AccessTracker tracker_;
    ph::cfg::DeprecationLog deprecations_;
    std::vector<SettingLine> settings_;                     // check_unused_options fills it (C.10)
    StatusVal config_status_ = StatusVal::dict();           // status_raw_config (configfile.py:473): an empty Dict until read_main_config builds it (:488, :521-526)
    // ConfigAutoSave state (configfile.py:247-249, 317-343): the section names of fileconfig (the autosave block alone; options are not mirrored, SAVE_CONFIG is plan 4's),
    // status_save_pending in insertion order (a nullopt value is Python None) and save_config_pending
    std::vector<std::string> save_sections_;
    std::vector<std::pair<std::string, std::optional<std::vector<std::pair<std::string, std::string>>>>> pending_;
    bool save_pending_ = false;
};
}
