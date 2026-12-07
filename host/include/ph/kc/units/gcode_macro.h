// SPDX-License-Identifier: GPL-3.0-only
// units/gcode_macro.h (owner R): registry name "gcode_macro", kLabel "PrinterGCodeMacro"; contract 4.17.
#pragma once
#include <optional>
#include <string>
#include <ph/kc/config.h>
#include <ph/kc/module.h>
namespace ph::kc {
class PrinterGCodeMacro : public Module {
public:
    static constexpr const char* kLabel = "PrinterGCodeMacro";
    // gcode_macro.py:90-96: config.get(option, default_text) through Config, then the template is compiled; ConfigError("Error loading template '<section>:<option>': <what>")
    virtual std::string load_template(Config& config, const std::string& option, const std::optional<std::string>& default_text = std::nullopt) = 0;
};
}  // namespace ph::kc
