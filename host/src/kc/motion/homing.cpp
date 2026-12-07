// SPDX-License-Identifier: GPL-3.0-only
// PrinterHoming (contract 4.17, N.4): extras/homing.py:238-243. See homing_impl.h.
#include "homing_impl.h"
#include "motion_shell.h"
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <memory>

namespace ph::kc {

// K/extras/homing.py:238-243
PrinterHoming::PrinterHoming(Printer& printer) {
    printer.gcode().register_command("G28", lbl::PrinterHomingCmdG28, motion_shell_handler(lbl::PrinterHomingCmdG28, 3));
}

ModulePtr homing_load_config(Printer& printer, Config&) { return std::make_shared<PrinterHoming>(printer); }

}  // namespace ph::kc
