// SPDX-License-Identifier: GPL-3.0-only
// PrinterGCodeMacro (K/extras/gcode_macro.py:86-96; F2c 3.5).
#include "gcode_macro_obj.h"
#include <ph/kc/config.h>
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/printer.h>
#include <memory>
#include <stdexcept>

namespace ph::kc {

PrinterGCodeMacroObj::PrinterGCodeMacroObj(Printer& printer)
    : store_(printer.gcode().runtime(), printer.gcode().status(), &cache_) {}

std::string PrinterGCodeMacroObj::load_template(Config& config, const std::string& option, const std::optional<std::string>& default_text) {
    // gcode_macro.py:92-95: `if default is None: config.get(option)`, else `config.get(option, default)`
    const Dflt dflt = default_text ? Dflt(PyVal::str(*default_text)) : Dflt();
    const std::string text = as_str(config.get(option, dflt));
    try {
        cache_.get(config.get_name() + ":" + option, text);
    } catch (const std::runtime_error& e) {
        throw ConfigError("Error loading template '" + config.get_name() + ":" + option + "': " + e.what());
    }
    return text;
}

ModulePtr make_gcode_macro_module(Printer& printer, Config&) {
    return std::make_shared<PrinterGCodeMacroObj>(printer);
}

}  // namespace ph::kc
