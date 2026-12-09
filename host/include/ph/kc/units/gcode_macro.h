// SPDX-License-Identifier: GPL-3.0-only
// units/gcode_macro.h (owner R): registry name "gcode_macro", kLabel "PrinterGCodeMacro"; contract 4.17.
// Plan 3 (contract 4.11, sta; Changes 107): the template handle. GCodeTemplate is new (pure); TextTemplate and the working default of load_template_handle are
// inline here (T0.7), so that plan 2's FakeMacro, which overrides only load_template, keeps every plan 2 test that loads [probe] green.
#pragma once
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <ph/kc/config.h>
#include <ph/kc/errors.h>
#include <ph/kc/module.h>
namespace ph::kc {
class GCodeTemplate {                                       // gcode_macro.py:62-85 TemplateWrapper
public:
    virtual ~GCodeTemplate() = default;
    virtual const std::string& text() const = 0;
    // render, then gcode.run_script_from_command(text). Plan 3: the empty template renders to "" and runs ONE counted empty line (F3 0.5); any other text is
    // NotPortedError("GCodeTemplate.run_gcode_from_command", 4) (plan 4's macro store)
    virtual void run_gcode_from_command() = 0;
};
// Changes 107: defined inline in this header (T0.7). run_gcode_from_command: NotPortedError("GCodeTemplate.run_gcode_from_command", 4) for a non-empty text,
// nothing for an empty one (the counted empty line is sta's real object)
class TextTemplate : public GCodeTemplate {
public:
    explicit TextTemplate(std::string text) : text_(std::move(text)) {}
    const std::string& text() const override { return text_; }
    void run_gcode_from_command() override {
        if (!text_.empty()) throw NotPortedError("GCodeTemplate.run_gcode_from_command", 4);
    }
private:
    std::string text_;
};
class PrinterGCodeMacro : public Module {
public:
    static constexpr const char* kLabel = "PrinterGCodeMacro";
    // gcode_macro.py:90-96: config.get(option, default_text) through Config, then the template is compiled; ConfigError("Error loading template '<section>:<option>': <what>")
    virtual std::string load_template(Config& config, const std::string& option, const std::optional<std::string>& default_text = std::nullopt) = 0;
    // :90-96, the same reads and rows as load_template; working default (Changes 107): wraps load_template(...) in a TextTemplate; sta's PrinterGCodeMacroObj overrides both
    // functions (its load_template calls its own load_template_handle, so there is no loop)
    virtual std::shared_ptr<GCodeTemplate> load_template_handle(Config& config, const std::string& option, const std::optional<std::string>& default_text = std::nullopt) {
        return std::make_shared<TextTemplate>(load_template(config, option, default_text));
    }
};
}  // namespace ph::kc
