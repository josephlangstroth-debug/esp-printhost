// SPDX-License-Identifier: GPL-3.0-only
// PrinterHoming (contract 4.17, N.4): extras/homing.py:238-243 and the guard of cmd_G28 (:280-287, H.11). See homing_impl.h.
#include "homing_impl.h"
#include "motion_shell.h"
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/units/stepper_enable.h>
#include <memory>

namespace ph::kc {

// K/extras/homing.py:238-243
PrinterHoming::PrinterHoming(Printer& printer) : printer_(printer) {
    printer.gcode().register_command("G28", lbl::PrinterHomingCmdG28, motion_shell_handler(lbl::PrinterHomingCmdG28, 3));
}

// K/extras/homing.py:280-287
void PrinterHoming::run_guarded(const std::function<void()>& fn) {
    try {
        fn();
    } catch (const std::exception&) {   // except self.printer.command_error (D9: both types, one body)
        const std::optional<std::string> t = command_error_text(std::current_exception());
        if (!t) throw;
        if (printer_.is_shutdown()) throw CommandError("Homing failed due to printer shutdown");
        printer_.lookup_as<PrinterStepperEnable>("stepper_enable")->motor_off();
        throw CommandError(*t);
    }
}

// K/extras/homing.py:255-268: H.14 gives it its body
std::vector<double> PrinterHoming::probing_move(EndstopObject&, const std::vector<double>&, double) { throw NotPortedError("PrinterHoming.probing_move", 3); }

ModulePtr homing_load_config(Printer& printer, Config&) { return std::make_shared<PrinterHoming>(printer); }

}  // namespace ph::kc
