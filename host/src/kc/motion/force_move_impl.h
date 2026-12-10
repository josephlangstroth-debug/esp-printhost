// SPDX-License-Identifier: GPL-3.0-only
// ForceMove (contract 4.17, N.3): extras/force_move.py:32-57. The constructor, register_stepper and lookup_stepper run in the config phase and are real; the
// body of SET_KINEMATIC_POSITION is real (MD.6, :127-135); STEPPER_BUZZ and FORCE_MOVE are still shells (D2). calc_move_time (:16-29) is the free function
// of the module. Private to host/src/kc/motion; tests reach it through this header.
#pragma once
#include <map>
#include <string>
#include "ph/gcode_rt/command.h"
#include <ph/kc/chelper.h>
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/force_move.h>
#include "stepper_impl.h"

namespace ph::kc {

// the tuple (axis_r, accel_t, cruise_t, cruise_v) that calc_move_time returns (force_move.py:16-29)
struct MoveTime { double axis_r, accel_t, cruise_t, cruise_v; };
MoveTime calc_move_time(double dist, double speed, double accel);

class ForceMoveImpl : public ForceMove {
public:
    // a trapq and cartesian_stepper_alloc('x'), then STEPPER_BUZZ, then the option enable_force_move and the two further commands (force_move.py:32-52)
    ForceMoveImpl(Printer& printer, Config& config);
    const char* class_label() const override { return kLabel; }
    void register_stepper(Config& config, McuStepperImpl& mcu_stepper);   // force_move.py:53-54
    McuStepper& lookup_stepper(const std::string& name) override;         // force_move.py:55-58

private:
    void cmd_SET_KINEMATIC_POSITION(ph::gc::GCodeCommand& gcmd);         // force_move.py:127-135

    Printer& printer_;
    chelper::Trapq trapq_;                                               // declared first: it outlives the kinematics
    chelper::StepperKinematics stepper_kinematics_;
    std::map<std::string, McuStepperImpl*> steppers_;
};

// the table row's load_config (K/extras/force_move.py:157-158)
ModulePtr force_move_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
