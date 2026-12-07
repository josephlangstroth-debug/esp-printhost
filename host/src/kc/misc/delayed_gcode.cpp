// SPDX-License-Identifier: GPL-3.0-only
// [delayed_gcode NAME] sections (K/extras/delayed_gcode.py:10-24; F2c 3.5, 7.1, 7.3; contract 4.16 A1, A2, A7, 6.4 row delayed_gcode).
#include "gcode_macro_obj.h"
#include "shell.h"
#include <ph/cfg/specs.h>
#include <ph/kc/clock.h>
#include <ph/kc/config.h>
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/labels_misc.h>
#include <ph/kc/printer.h>
#include <functional>
#include <memory>
#include <vector>

namespace ph::kc {

ModulePtr make_delayed_gcode(Printer& printer, Config& config) {
    // delayed_gcode.py:15: printer.load_object(config, 'gcode_macro') (a hit after the first section)
    std::shared_ptr<PrinterGCodeMacro> pgm = printer.load_as<PrinterGCodeMacro>(config, "gcode_macro", lbl::DelayedGcodeInit);
    PrinterGCodeMacroObj& owner = static_cast<PrinterGCodeMacroObj&>(*pgm);
    // A1: the reads of this one section (gcode, then initial_duration), in Klipper's order
    const ph::gc::DelayedSpec spec = translate_errors([&] { return ph::cfg::read_delayed_spec(config.raw(), config.get_name()); });
    GCodeDispatch& gcode = printer.gcode();
    auto obj = std::make_shared<DelayedGcodeObj>();
    // A2: Klipper registers the ready handler BEFORE the UPDATE_DELAYED_GCODE mux, so the bus row comes first. The handler is the core's own: it needs only
    // initial_duration of the spec (delayed_gcode.py:25-29), the timer body is a shell (plan 4)
    const double duration = spec.initial_duration;
    printer.register_event_handler("klippy:ready", lbl::DelayedGcodeHandleReady, [&printer, obj, duration](const EventArgs&) {
        double waketime = kNever;
        if (duration != 0.0) waketime = printer.reactor().monotonic() + duration;
        obj->timer_handler = printer.register_timer(lbl::DelayedGcodeGcodeTimerEvent, shell_timer("DelayedGcode._gcode_timer_event", 4), waketime);
    });
    gcode.set_name_label("UPDATE_DELAYED_GCODE", lbl::Anon);
    translate_errors([&] { owner.store().load_delayed(spec); });
    // the library's ready lambda registers into its own TimerList, not the Reactor: it is taken only to be discarded
    std::vector<std::function<void()>> taken = gcode.runtime().take_ready_handlers();
    if (taken.size() != 1)
        throw KcError("delayed_gcode '" + config.get_name() + "': expected 1 ready handler from the macro store, got " + std::to_string(taken.size()));
    return obj;
}

}  // namespace ph::kc
