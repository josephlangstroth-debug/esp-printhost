// SPDX-License-Identifier: GPL-3.0-only
// ForceMove (contract 4.17, N.3): extras/force_move.py:32-57. See force_move_impl.h.
#include "force_move_impl.h"
#include "motion_shell.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <memory>
#include <string>

namespace ph::kc {

namespace {

constexpr const char* kStepperBuzzHelp = "Oscillate a given stepper to help id it";                   // K/extras/force_move.py:101
constexpr const char* kForceMoveHelp = "Manually move a stepper; invalidates kinematics";              // :116
constexpr const char* kSetKinematicPositionHelp = "Force a low-level kinematic position";             // :126

}  // namespace

ForceMoveImpl::ForceMoveImpl(Printer& printer, Config& config)
    : printer_(printer), stepper_kinematics_(chelper::StepperKinematics::cartesian('x')) {
    GCodeDispatch& gcode = printer_.gcode();
    gcode.register_command("STEPPER_BUZZ", lbl::ForceMoveCmdSTEPPERBUZZ, motion_shell_handler(lbl::ForceMoveCmdSTEPPERBUZZ, 3), false,
                           std::string(kStepperBuzzHelp));
    if (as_bool(config.getboolean("enable_force_move", PyVal::boolean(false)))) {
        gcode.register_command("FORCE_MOVE", lbl::ForceMoveCmdFORCEMOVE, motion_shell_handler(lbl::ForceMoveCmdFORCEMOVE, 3), false,
                               std::string(kForceMoveHelp));
        gcode.register_command("SET_KINEMATIC_POSITION", lbl::ForceMoveCmdSETKINEMATICPOSITION,
                               motion_shell_handler(lbl::ForceMoveCmdSETKINEMATICPOSITION, 3), false, std::string(kSetKinematicPositionHelp));
    }
}

void ForceMoveImpl::register_stepper(Config&, McuStepperImpl& mcu_stepper) { steppers_[mcu_stepper.get_name()] = &mcu_stepper; }

McuStepper& ForceMoveImpl::lookup_stepper(const std::string& name) {
    auto it = steppers_.find(name);
    if (it == steppers_.end()) throw ConfigError("Unknown stepper " + name);
    return *it->second;
}

ModulePtr force_move_load_config(Printer& printer, Config& config) { return std::make_shared<ForceMoveImpl>(printer, config); }

}  // namespace ph::kc
