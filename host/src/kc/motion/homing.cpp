// SPDX-License-Identifier: GPL-3.0-only
// PrinterHoming (contract 4.17, N.4): extras/homing.py:238-243, the guard of cmd_G28 (:280-287, H.11) and cmd_G28 (:269-279, H.13), probing_move (:255-268, H.14). See homing_impl.h.
#include "homing_impl.h"
#include "kinematics_impl.h"
#include "toolhead_impl.h"
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/units/stepper_enable.h>
#include "ph/gcode_rt/step.h"
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ph::kc {

// K/extras/homing.py:238-243
PrinterHoming::PrinterHoming(Printer& printer) : printer_(printer) {
    printer.gcode().register_command("G28", lbl::PrinterHomingCmdG28, [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        cmd_G28(gcmd);
        return ph::gc::Step::done();
    });
}

// K/extras/homing.py:269-287
void PrinterHoming::cmd_G28(ph::gc::GCodeCommand& gcmd) {
    // Move to origin
    std::vector<int> axes;
    const char* const names = "XYZ";
    for (int pos = 0; pos < 3; pos++)
        if (gcmd.get_opt(std::string(1, names[pos])).has_value()) axes.push_back(pos);   // gcmd.get(axis, None) is not None: presence, whatever the value
    if (axes.empty()) axes = {0, 1, 2};
    Homing homing_state(printer_);
    homing_state.set_axes(axes);
    CartKinematics& kin = printer_.lookup_as<ToolHeadImpl>("toolhead")->get_kinematics();
    run_guarded([&] { kin.home(homing_state); });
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

// K/extras/homing.py:255-268
std::vector<double> PrinterHoming::probing_move(EndstopObject& mcu_probe, const std::vector<double>& pos, double speed) {
    HomingMove hmove(printer_, {{&mcu_probe, "probe"}});
    std::vector<double> epos;
    try {
        epos = hmove.homing_move(pos, speed, true);
    } catch (const std::exception&) {   // except self.printer.command_error (D9: both types, one body)
        const std::optional<std::string> t = command_error_text(std::current_exception());
        if (!t) throw;
        if (printer_.is_shutdown()) throw CommandError("Probing failed due to printer shutdown");
        throw CommandError(*t);
    }
    if (hmove.check_no_movement().has_value()) throw CommandError("Probe triggered prior to movement");
    return epos;
}

ModulePtr homing_load_config(Printer& printer, Config&) { return std::make_shared<PrinterHoming>(printer); }

}  // namespace ph::kc
