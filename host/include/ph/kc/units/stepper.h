// SPDX-License-Identifier: GPL-3.0-only
// units/stepper.h (owner N): MCU_stepper, the cross-track subset (stepper.py:20-234); contract 4.17.
#pragma once
#include <string>
#include <utility>
#include <ph/kc/mcu_model.h>
namespace ph::kc {
class McuStepper {
public:
    virtual ~McuStepper() = default;
    virtual std::string get_name(bool short_name = false) const = 0;                 // the section name; short drops a "stepper_" prefix
    virtual McuModel& get_mcu() const = 0;
    virtual void setup_default_pulse_duration(double pulse_duration, bool step_both_edge) = 0;   // tmc.py:384: decides the both-edge rule at _build_config
    virtual std::pair<double, bool> get_pulse_duration() const = 0;                  // (pulse_duration, step_both_edge) as stepper.py
};
}  // namespace ph::kc
