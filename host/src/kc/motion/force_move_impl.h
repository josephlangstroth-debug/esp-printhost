// SPDX-License-Identifier: GPL-3.0-only
// ForceMove (contract 4.17, N.3): extras/force_move.py:32-57. The constructor, register_stepper and lookup_stepper run in the config phase and are real; the
// three command bodies run after the cut and are shells (D2). Private to host/src/kc/motion; tests reach it through this header.
#pragma once
#include <map>
#include <string>
#include <ph/kc/chelper.h>
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/force_move.h>
#include "stepper_impl.h"

namespace ph::kc {

class ForceMoveImpl : public ForceMove {
public:
    // trapq_alloc and cartesian_stepper_alloc('x'), then STEPPER_BUZZ, then the option enable_force_move and the two further commands (force_move.py:32-52)
    ForceMoveImpl(Printer& printer, Config& config);
    const char* class_label() const override { return kLabel; }
    void register_stepper(Config& config, McuStepperImpl& mcu_stepper);   // force_move.py:53-54
    McuStepper& lookup_stepper(const std::string& name) override;         // force_move.py:55-58

private:
    Printer& printer_;
    chelper::Trapq trapq_;                                               // declared first: it outlives the kinematics
    chelper::StepperKinematics stepper_kinematics_;
    std::map<std::string, McuStepperImpl*> steppers_;
};

// the table row's load_config (K/extras/force_move.py:157-158)
ModulePtr force_move_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
