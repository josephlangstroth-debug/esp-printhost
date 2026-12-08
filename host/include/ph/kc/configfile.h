// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <memory>
#include <optional>
#include <string>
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
private:                                                    // private members only: the interface above is frozen
    Printer& printer_;
    std::shared_ptr<const ph::cfg::Loaded> loaded_;
    ph::cfg::AccessTracker tracker_;
    ph::cfg::DeprecationLog deprecations_;
    std::vector<SettingLine> settings_;                     // check_unused_options fills it (C.10)
};
}
