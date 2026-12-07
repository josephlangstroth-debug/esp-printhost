// SPDX-License-Identifier: GPL-3.0-only
// FirmwareRetraction (contract 6.2, N.11): K/extras/firmware_retraction.py:7-74. See firmware_retraction_impl.h.
#include "firmware_retraction_impl.h"
#include "motion_shell.h"
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <memory>
#include <string>

namespace ph::kc {

namespace {

constexpr const char* kSetRetractionHelp = "Set firmware retraction parameters";       // K/extras/firmware_retraction.py:33
constexpr const char* kGetRetractionHelp = "Report firmware retraction paramters";     // :46 (Klipper's spelling)

}  // namespace

// K/extras/firmware_retraction.py:8-24
FirmwareRetraction::FirmwareRetraction(Config& config) {
    retract_length_ = as_real(config.getfloat("retract_length", Dflt(PyVal::real(0.)), PyNum::real(0.)));
    retract_speed_ = as_real(config.getfloat("retract_speed", Dflt(PyVal::real(20.)), PyNum::integer(1)));
    unretract_extra_length_ = as_real(config.getfloat("unretract_extra_length", Dflt(PyVal::real(0.)), PyNum::real(0.)));
    unretract_speed_ = as_real(config.getfloat("unretract_speed", Dflt(PyVal::real(10.)), PyNum::integer(1)));
    unretract_length_ = retract_length_ + unretract_extra_length_;
    is_retracted_ = false;
    GCodeDispatch& gcode = config.get_printer().gcode();
    gcode.register_command("SET_RETRACTION", lbl::FirmwareRetractionCmdSETRETRACTION, motion_shell_handler(lbl::FirmwareRetractionCmdSETRETRACTION, 4), false,
                           std::string(kSetRetractionHelp));
    gcode.register_command("GET_RETRACTION", lbl::FirmwareRetractionCmdGETRETRACTION, motion_shell_handler(lbl::FirmwareRetractionCmdGETRETRACTION, 4), false,
                           std::string(kGetRetractionHelp));
    gcode.register_command("G10", lbl::FirmwareRetractionCmdG10, motion_shell_handler(lbl::FirmwareRetractionCmdG10, 4));
    gcode.register_command("G11", lbl::FirmwareRetractionCmdG11, motion_shell_handler(lbl::FirmwareRetractionCmdG11, 4));
}

// K/extras/firmware_retraction.py:73-74
ModulePtr firmware_retraction_load_config(Printer&, Config& config) { return std::make_shared<FirmwareRetraction>(config); }

}  // namespace ph::kc
