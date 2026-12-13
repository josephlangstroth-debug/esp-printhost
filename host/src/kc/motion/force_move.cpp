// SPDX-License-Identifier: GPL-3.0-only
// ForceMove (contract 4.17, N.3): extras/force_move.py:9-135. See force_move_impl.h.
#include "force_move_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/pynum.h>
#include <ph/kc/units/stepper_enable.h>
#include <ph/kc/units/toolhead.h>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ph::kc {

namespace {

constexpr const char* kStepperBuzzHelp = "Oscillate a given stepper to help id it";                   // K/extras/force_move.py:101
constexpr const char* kForceMoveHelp = "Manually move a stepper; invalidates kinematics";              // :116
constexpr const char* kSetKinematicPositionHelp = "Force a low-level kinematic position";             // :126

constexpr double kBuzzDistance = 1.;                         // K/extras/force_move.py:9
constexpr double kBuzzVelocity = kBuzzDistance / .250;       // :10
constexpr double kStallTime = 0.100;                         // :13

// :11-12, the radian pair (math.radians at import in Python), computed on first use
struct BuzzRadians { double distance, velocity; };
const BuzzRadians& buzz_radians() {
    static const BuzzRadians pair = [] {
        const double distance = pynum::py_radians(1.);
        return BuzzRadians{distance, distance / .250};
    }();
    return pair;
}

}  // namespace

// K/extras/force_move.py:16-29. Every division goes through py_div (SPEC 5.7): a dist * accel that underflows to 0.0 makes speed sqrt(0.0) = 0.0, and
// the cruise_t line is then Python's ZeroDivisionError (an internal error in the dispatch loop), never an infinite time handed to generate_steps and dwell
MoveTime calc_move_time(double dist, double speed, double accel) {
    double axis_r = 1.;
    if (dist < 0.) {
        axis_r = -1.;
        dist = -dist;
    }
    if (accel == 0. || dist == 0.) return MoveTime{axis_r, 0., pynum::py_div(dist, speed), speed};   // `not accel or not dist`
    const double max_cruise_v2 = dist * accel;
    if (max_cruise_v2 < pynum::py_pow2(speed)) speed = pynum::py_sqrt(max_cruise_v2);
    const double accel_t = pynum::py_div(speed, accel);
    const double accel_decel_d = accel_t * speed;
    const double cruise_t = pynum::py_div(dist - accel_decel_d, speed);
    return MoveTime{axis_r, accel_t, cruise_t, speed};
}

ForceMoveImpl::ForceMoveImpl(Printer& printer, Config& config)
    : printer_(printer), stepper_kinematics_(chelper::StepperKinematics::cartesian('x')) {
    GCodeDispatch& gcode = printer_.gcode();
    gcode.register_command("STEPPER_BUZZ", lbl::ForceMoveCmdSTEPPERBUZZ,
                           [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
                               cmd_STEPPER_BUZZ(gcmd);
                               return ph::gc::Step::done();
                           },
                           false, std::string(kStepperBuzzHelp));
    if (as_bool(config.getboolean("enable_force_move", PyVal::boolean(false)))) {
        gcode.register_command("FORCE_MOVE", lbl::ForceMoveCmdFORCEMOVE,
                               [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
                                   cmd_FORCE_MOVE(gcmd);
                                   return ph::gc::Step::done();
                               },
                               false, std::string(kForceMoveHelp));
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

// K/extras/force_move.py:58-67
bool ForceMoveImpl::force_enable(McuStepperImpl& stepper) {
    std::shared_ptr<ToolHead> toolhead = printer_.lookup_as<ToolHead>("toolhead");
    const double print_time = toolhead->get_last_move_time();
    std::shared_ptr<PrinterStepperEnable> stepper_enable = printer_.lookup_as<PrinterStepperEnable>("stepper_enable");
    EnableTracking& enable = stepper_enable->lookup_enable(stepper.get_name());
    const bool was_enable = enable.is_motor_enabled();
    if (!was_enable) {
        enable.motor_enable(print_time);
        toolhead->dwell(kStallTime);
    }
    return was_enable;
}

// K/extras/force_move.py:68-76
void ForceMoveImpl::restore_enable(McuStepperImpl& stepper, bool was_enable) {
    if (was_enable) return;
    std::shared_ptr<ToolHead> toolhead = printer_.lookup_as<ToolHead>("toolhead");
    toolhead->dwell(kStallTime);
    const double print_time = toolhead->get_last_move_time();
    std::shared_ptr<PrinterStepperEnable> stepper_enable = printer_.lookup_as<PrinterStepperEnable>("stepper_enable");
    EnableTracking& enable = stepper_enable->lookup_enable(stepper.get_name());
    enable.motor_disable(print_time);
    toolhead->dwell(kStallTime);
}

// K/extras/force_move.py:77-95 (F2 0.10: the shared kinematics is installed borrowed, so the stepper never owns it, and the owned one comes back through
// set_stepper_kinematics(already_owned); sums in Python's left-to-right order)
void ForceMoveImpl::manual_move(McuStepperImpl& stepper, double dist, double speed, double accel) {
    std::shared_ptr<ToolHead> toolhead = printer_.lookup_as<ToolHead>("toolhead");
    toolhead->flush_step_generation();
    chelper::StepperKinematics* prev_sk = stepper.set_stepper_kinematics_borrowed(stepper_kinematics_);
    chelper::Trapq* prev_trapq = stepper.set_trapq(&trapq_);
    stepper.set_position({0., 0., 0.});
    const MoveTime mt = calc_move_time(dist, speed, accel);
    double print_time = toolhead->get_last_move_time();
    trapq_.append(print_time, mt.accel_t, mt.cruise_t, mt.accel_t, 0., 0., 0., mt.axis_r, 0., 0., 0., mt.cruise_v, accel);
    print_time = print_time + mt.accel_t + mt.cruise_t + mt.accel_t;
    stepper.generate_steps(print_time);
    trapq_.finalize_moves(print_time + 99999.9, print_time + 99999.9);
    stepper.set_trapq(prev_trapq);
    stepper.set_stepper_kinematics(prev_sk);
    toolhead->note_mcu_movequeue_activity(print_time);
    toolhead->dwell(mt.accel_t + mt.cruise_t + mt.accel_t);
    toolhead->flush_step_generation();
}

// K/extras/force_move.py:96-100: a command error, not lookup_stepper's ConfigError
McuStepperImpl& ForceMoveImpl::lookup_stepper_cmd(const ph::gc::GCodeCommand& gcmd) {
    const std::string name = gcmd.get("STEPPER");
    auto it = steppers_.find(name);
    if (it == steppers_.end()) throw CommandError("Unknown stepper " + name);
    return *it->second;
}

// K/extras/force_move.py:102-115 (the logging.info line writes no recorded channel)
void ForceMoveImpl::cmd_STEPPER_BUZZ(ph::gc::GCodeCommand& gcmd) {
    McuStepperImpl& stepper = lookup_stepper_cmd(gcmd);
    const bool was_enable = force_enable(stepper);
    std::shared_ptr<ToolHead> toolhead = printer_.lookup_as<ToolHead>("toolhead");
    double dist = kBuzzDistance, speed = kBuzzVelocity;
    if (stepper.units_in_radians()) {
        dist = buzz_radians().distance;
        speed = buzz_radians().velocity;
    }
    for (int i = 0; i < 10; i++) {
        manual_move(stepper, dist, speed);
        toolhead->dwell(.050);
        manual_move(stepper, -dist, speed);
        toolhead->dwell(.450);
    }
    restore_enable(stepper, was_enable);
}

// K/extras/force_move.py:117-125 (the logging.info line writes no recorded channel)
void ForceMoveImpl::cmd_FORCE_MOVE(ph::gc::GCodeCommand& gcmd) {
    McuStepperImpl& stepper = lookup_stepper_cmd(gcmd);
    const double distance = gcmd.get_float("DISTANCE");
    const double speed = gcmd.get_float("VELOCITY", std::nullopt, std::nullopt, 0.);
    const double accel = gcmd.get_float_or("ACCEL", 0., 0.);
    force_enable(stepper);
    manual_move(stepper, distance, speed, accel);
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
