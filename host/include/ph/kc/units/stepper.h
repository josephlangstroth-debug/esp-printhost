// SPDX-License-Identifier: GPL-3.0-only
// units/stepper.h (owner N): MCU_stepper, the cross-track subset (stepper.py:20-234); contract 4.17.
// Plan 3 (contract 4.11, mvk): get_oid, non-pure with a throwing default (McuStepper has plan 2 test doubles: the declaration rule of 4.11).
#pragma once
#include <string>
#include <utility>
#include <ph/kc/errors.h>
#include <ph/kc/mcu_model.h>
namespace ph::kc {
class McuStepper {
public:
    virtual ~McuStepper() = default;
    virtual std::string get_name(bool short_name = false) const = 0;                 // the section name; short drops a "stepper_" prefix
    virtual McuModel& get_mcu() const = 0;
    virtual void setup_default_pulse_duration(double pulse_duration, bool step_both_edge) = 0;   // tmc.py:384: decides the both-edge rule at _build_config
    virtual std::pair<double, bool> get_pulse_duration() const = 0;                  // (pulse_duration, step_both_edge) as stepper.py
    virtual int get_oid() const { throw NotPortedError("MCU_stepper.get_oid", 3); }  // stepper.py:106-107; stepper_stop_on_trigger needs it (mcu.py:206)
};
}  // namespace ph::kc
