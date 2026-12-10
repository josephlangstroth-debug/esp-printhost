// SPDX-License-Identifier: GPL-3.0-only
// ForceMove (contract 4.17, N.3): extras/force_move.py:16-57, 127-135. See force_move_impl.h.
#include "force_move_impl.h"
#include "motion_shell.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/pynum.h>
#include <ph/kc/units/toolhead.h>
#include <memory>
#include <string>
#include <vector>

namespace ph::kc {

namespace {

constexpr const char* kStepperBuzzHelp = "Oscillate a given stepper to help id it";                   // K/extras/force_move.py:101
constexpr const char* kForceMoveHelp = "Manually move a stepper; invalidates kinematics";              // :116
constexpr const char* kSetKinematicPositionHelp = "Force a low-level kinematic position";             // :126

}  // namespace

// K/extras/force_move.py:16-29
MoveTime calc_move_time(double dist, double speed, double accel) {
    double axis_r = 1.;
    if (dist < 0.) {
        axis_r = -1.;
        dist = -dist;
    }
    if (accel == 0. || dist == 0.) return MoveTime{axis_r, 0., dist / speed, speed};   // `not accel or not dist`
    const double max_cruise_v2 = dist * accel;
    if (max_cruise_v2 < pynum::py_pow2(speed)) speed = pynum::py_sqrt(max_cruise_v2);
    const double accel_t = speed / accel;
    const double accel_decel_d = accel_t * speed;
    const double cruise_t = (dist - accel_decel_d) / speed;
    return MoveTime{axis_r, accel_t, cruise_t, speed};
}

ForceMoveImpl::ForceMoveImpl(Printer& printer, Config& config)
    : printer_(printer), stepper_kinematics_(chelper::StepperKinematics::cartesian('x')) {
    GCodeDispatch& gcode = printer_.gcode();
    gcode.register_command("STEPPER_BUZZ", lbl::ForceMoveCmdSTEPPERBUZZ, motion_shell_handler(lbl::ForceMoveCmdSTEPPERBUZZ, 3), false,
                           std::string(kStepperBuzzHelp));
    if (as_bool(config.getboolean("enable_force_move", PyVal::boolean(false)))) {
        gcode.register_command("FORCE_MOVE", lbl::ForceMoveCmdFORCEMOVE, motion_shell_handler(lbl::ForceMoveCmdFORCEMOVE, 3), false,
                               std::string(kForceMoveHelp));
        gcode.register_command("SET_KINEMATIC_POSITION", lbl::ForceMoveCmdSETKINEMATICPOSITION,
                               [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
                                   cmd_SET_KINEMATIC_POSITION(gcmd);
                                   return ph::gc::Step::done();
                               },
                               false, std::string(kSetKinematicPositionHelp));
    }
}

void ForceMoveImpl::register_stepper(Config&, McuStepperImpl& mcu_stepper) { steppers_[mcu_stepper.get_name()] = &mcu_stepper; }

McuStepper& ForceMoveImpl::lookup_stepper(const std::string& name) {
    auto it = steppers_.find(name);
    if (it == steppers_.end()) throw ConfigError("Unknown stepper " + name);
    return *it->second;
}

// K/extras/force_move.py:127-135 (the logging.info line writes no recorded channel)
void ForceMoveImpl::cmd_SET_KINEMATIC_POSITION(ph::gc::GCodeCommand& gcmd) {
    std::shared_ptr<ToolHead> toolhead = printer_.lookup_as<ToolHead>("toolhead");
    toolhead->get_last_move_time();
    const std::vector<double> curpos = toolhead->get_position();
    const double x = gcmd.get_float_or("X", curpos[0]);
    const double y = gcmd.get_float_or("Y", curpos[1]);
    const double z = gcmd.get_float_or("Z", curpos[2]);
    toolhead->set_position({x, y, z, curpos[3]}, {0, 1, 2});
}

ModulePtr force_move_load_config(Printer& printer, Config& config) { return std::make_shared<ForceMoveImpl>(printer, config); }

}  // namespace ph::kc
