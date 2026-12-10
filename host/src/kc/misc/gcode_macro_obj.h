// SPDX-License-Identifier: GPL-3.0-only
// The concrete PrinterGCodeMacro (contract 4.17, 6.4 row gcode_macro; K/extras/gcode_macro.py:86-96; F2c 3.5): it owns the TemplateCache and the MacroStore that
// the [gcode_macro NAME] and [delayed_gcode NAME] units (R.6, R.7) load their macros into.
#pragma once
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include "ph/gcode_rt/macro.h"
#include <ph/kc/reactor.h>
#include <ph/kc/units/gcode_macro.h>

namespace ph::kc {
class Printer;

// The template handle (gcode_macro.py:62-85 TemplateWrapper; contract 4.11, D10): the compiled text of one option. An empty text runs one counted empty line
// (run_script_from_command(""), F3 0.5); rendering and running a non-empty text is plan 4's macro store; the run reaches the dispatcher through printer_.gcode().
class GCodeTemplateObj : public GCodeTemplate {
public:
    GCodeTemplateObj(Printer& printer, std::string text) : printer_(printer), text_(std::move(text)) {}
    const std::string& text() const override { return text_; }
    void run_gcode_from_command() override;
private:
    Printer& printer_;
    std::string text_;
};

class PrinterGCodeMacroObj : public PrinterGCodeMacro {
public:
    // PrinterGCodeMacro.__init__ reads nothing; the store sits on the runtime and status registry of the gcode object
    explicit PrinterGCodeMacroObj(Printer& printer);
    const char* class_label() const override { return kLabel; }
    // the text of load_template_handle (both are overridden here, so the default of load_template_handle, which calls load_template, is never reached)
    std::string load_template(Config& config, const std::string& option, const std::optional<std::string>& default_text = std::nullopt) override;
    std::shared_ptr<GCodeTemplate> load_template_handle(Config& config, const std::string& option, const std::optional<std::string>& default_text = std::nullopt) override;
    ph::gc::MacroStore& store() { return store_; }
    ph::gc::TemplateCache& cache() { return cache_; }
private:
    Printer& printer_;
    ph::gc::TemplateCache cache_;      // declared before store_: the store keeps a pointer to it
    ph::gc::MacroStore store_;
};

// gcode_macro.load_config: the module object
ModulePtr make_gcode_macro_module(Printer& printer, Config& config);

// One [gcode_macro NAME] section (gcode_macro.py:127-206): the object holds nothing of its own, the macro lives in the MacroStore of PrinterGCodeMacroObj
class GCodeMacroObj : public Module {
public:
    static constexpr const char* kLabel = "GCodeMacro";
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    // GCodeMacro.get_status returns the macro variables, which live in plan 4's macro store: NotPortedError("GCodeMacro.get_status", 4)
    StatusVal get_status(double eventtime) override;
};

// gcode_macro.load_config_prefix (gcode_macro.cpp)
ModulePtr make_gcode_macro(Printer& printer, Config& config);

// One [delayed_gcode NAME] section (K/extras/delayed_gcode.py:10-24; F2c 3.5, 7.3): the template and the duration live in the MacroStore, the object
// keeps the Reactor timer that its ready handler registers.
class DelayedGcodeObj : public Module {
public:
    static constexpr const char* kLabel = "DelayedGcode";
    const char* class_label() const override { return kLabel; }
    TimerPtr timer_handler;   // set by the klippy:ready handler
};

// delayed_gcode.load_config_prefix (delayed_gcode.cpp)
ModulePtr make_delayed_gcode(Printer& printer, Config& config);
}  // namespace ph::kc
