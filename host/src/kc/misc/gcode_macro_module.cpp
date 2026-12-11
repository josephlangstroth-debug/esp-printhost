// SPDX-License-Identifier: GPL-3.0-only
// PrinterGCodeMacro and its template handle (K/extras/gcode_macro.py:62-96; F2c 3.5; contract 4.11).
#include "gcode_macro_obj.h"
#include <ph/kc/config.h>
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/printer.h>
#include <memory>
#include <stdexcept>
#include <utility>

namespace ph::kc {

// TemplateWrapper.run_gcode_from_command (gcode_macro.py:62-85): the empty template renders to "" and runs ONE counted empty line through the dispatcher
// (contract 4.4, 4.11; F3 0.5); rendering and running any other text is plan 4's macro store (D10)
void GCodeTemplateObj::run_gcode_from_command() {
    if (text_.empty()) { printer_.gcode().run_script_from_command(std::string()); return; }
    throw NotPortedError("GCodeTemplate.run_gcode_from_command", 4);
}

PrinterGCodeMacroObj::PrinterGCodeMacroObj(Printer& printer)
    : printer_(printer), store_(printer.gcode().runtime(), printer.gcode().status(), &cache_) {}

std::shared_ptr<GCodeTemplate> PrinterGCodeMacroObj::load_template_handle(Config& config, const std::string& option, const std::optional<std::string>& default_text) {
    // gcode_macro.py:92-95: `if default is None: config.get(option)`, else `config.get(option, default)`
    const Dflt dflt = default_text ? Dflt(PyVal::str(*default_text)) : Dflt();
    std::string text = as_str(config.get(option, dflt));
    try {
        cache_.get(config.get_name() + ":" + option, text);
    } catch (const std::runtime_error& e) {
        throw ConfigError("Error loading template '" + config.get_name() + ":" + option + "': " + e.what());
    }
    return std::make_shared<GCodeTemplateObj>(printer_, std::move(text));
}

std::string PrinterGCodeMacroObj::load_template(Config& config, const std::string& option, const std::optional<std::string>& default_text) {
    return load_template_handle(config, option, default_text)->text();
}

ModulePtr make_gcode_macro_module(Printer& printer, Config&) {
    return std::make_shared<PrinterGCodeMacroObj>(printer);
}

}  // namespace ph::kc
