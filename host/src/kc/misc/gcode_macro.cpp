// SPDX-License-Identifier: GPL-3.0-only
// [gcode_macro NAME] sections (K/extras/gcode_macro.py:127-206; F2c 3.5, 7.1; contract 4.16 A1, A2, A7, 6.4 row gcode_macro).
#include "gcode_macro_obj.h"
#include "ph/cfg/modules.h"
#include "ph/cfg/specs.h"
#include <ph/kc/config.h>
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/labels_misc.h>
#include <ph/kc/printer.h>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace ph::kc {

ModulePtr make_gcode_macro(Printer& printer, Config& config) {
    // gcode_macro.py:138: printer.load_object(config, 'gcode_macro') (a hit after the first section)
    std::shared_ptr<PrinterGCodeMacro> pgm = printer.load_as<PrinterGCodeMacro>(config, "gcode_macro", lbl::GCodeMacroInit);
    PrinterGCodeMacroObj& owner = static_cast<PrinterGCodeMacroObj&>(*pgm);
    // A1: the reads of this one section, in Klipper's order
    const ph::gc::MacroSpec spec = translate_errors([&] {
        return ph::cfg::read_macro_spec(config.raw(), config.get_name(), ph::cfg::py_split_words(config.get_name()).size());
    });
    GCodeDispatch& gcode = printer.gcode();
    // A2: Klipper registers the connect handler of a rename macro BEFORE the SET_GCODE_VARIABLE mux, so the bus row comes first: a thunk that calls a
    // function filled in below
    auto body = std::make_shared<std::function<void()>>();
    if (spec.rename_existing)
        printer.register_event_handler("klippy:connect", lbl::GCodeMacroHandleConnect, [body](const EventArgs&) {
            translate_errors([&] { if (*body) (*body)(); });
        });
    {
        GCodeDispatch::OwnerScope scope(gcode, lbl::GCodeMacroCmd);
        gcode.set_name_label("SET_GCODE_VARIABLE", lbl::Anon);
        translate_errors([&] { owner.store().load_macro(spec); });
    }
    std::vector<std::function<void()>> taken = gcode.runtime().take_connect_handlers();
    const size_t want = spec.rename_existing ? 1 : 0;
    if (taken.size() != want)
        throw KcError("gcode_macro '" + config.get_name() + "': expected " + std::to_string(want) + " connect handler(s) from the macro store, got " + std::to_string(taken.size()));
    if (want) {
        *body = [&gcode, fn = std::move(taken[0])]() {
            GCodeDispatch::OwnerScope scope(gcode, lbl::GCodeMacroCmd);
            translate_errors([&] { fn(); });
        };
    }
    return std::make_shared<GCodeMacroObj>();
}

StatusVal GCodeMacroObj::get_status(double) {
    throw NotPortedError("GCodeMacro.get_status", 4);
}

}  // namespace ph::kc
