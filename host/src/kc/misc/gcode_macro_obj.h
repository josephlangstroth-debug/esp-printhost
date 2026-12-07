// SPDX-License-Identifier: GPL-3.0-only
// The concrete PrinterGCodeMacro (contract 4.17, 6.4 row gcode_macro; K/extras/gcode_macro.py:86-96; F2c 3.5): it owns the TemplateCache and the MacroStore that
// the [gcode_macro NAME] and [delayed_gcode NAME] units (R.6, R.7) load their macros into.
#pragma once
#include <optional>
#include <string>
#include "ph/gcode_rt/macro.h"
#include <ph/kc/reactor.h>
#include <ph/kc/units/gcode_macro.h>

namespace ph::kc {
class Printer;

class PrinterGCodeMacroObj : public PrinterGCodeMacro {
public:
    // PrinterGCodeMacro.__init__ reads nothing; the store sits on the runtime and status registry of the gcode object
    explicit PrinterGCodeMacroObj(Printer& printer);
    const char* class_label() const override { return kLabel; }
    std::string load_template(Config& config, const std::string& option, const std::optional<std::string>& default_text = std::nullopt) override;
    ph::gc::MacroStore& store() { return store_; }
    ph::gc::TemplateCache& cache() { return cache_; }
private:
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
