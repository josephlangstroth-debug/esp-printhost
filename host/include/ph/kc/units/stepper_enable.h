// SPDX-License-Identifier: GPL-3.0-only
// units/stepper_enable.h (owner N): registry name "stepper_enable", kLabel "PrinterStepperEnable"; contract 4.17.
// Plan 3 (contract 4.11, mod): motor_enable / motor_disable and motor_off / motor_debug_enable, non-pure with throwing defaults (both classes have plan 2
// test doubles: the declaration rule of 4.11).
#pragma once
#include <functional>
#include <string>
#include <vector>
#include <ph/kc/errors.h>
#include <ph/kc/module.h>
namespace ph::kc {
class EnableTracking {
public:
    virtual ~EnableTracking() = default;
    virtual bool is_motor_enabled() const = 0;
    virtual bool has_dedicated_enable() const = 0;
    virtual void register_state_callback(std::function<void(double print_time, bool is_enable)> cb) = 0;
    virtual void motor_enable(double) { throw NotPortedError("EnableTracking.motor_enable", 3); }     // stepper_enable.py:54-59
    virtual void motor_disable(double) { throw NotPortedError("EnableTracking.motor_disable", 3); }   // :60-67
};
class PrinterStepperEnable : public Module {
public:
    static constexpr const char* kLabel = "PrinterStepperEnable";
    virtual EnableTracking& lookup_enable(const std::string& name) = 0;              // ConfigError("Unknown stepper '<n>'") (stepper_enable.py:131)
    virtual std::vector<std::string> get_steppers() const = 0;
    virtual void motor_off() { throw NotPortedError("PrinterStepperEnable.motor_off", 3); }                                      // :91-98
    virtual void motor_debug_enable(const std::string&, bool) { throw NotPortedError("PrinterStepperEnable.motor_debug_enable", 3); }   // :99-110
};
}  // namespace ph::kc
