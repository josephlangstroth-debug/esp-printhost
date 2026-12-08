// SPDX-License-Identifier: GPL-3.0-only
// units/stepper_enable.h (owner N): registry name "stepper_enable", kLabel "PrinterStepperEnable"; contract 4.17.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include <ph/kc/module.h>
namespace ph::kc {
class EnableTracking {
public:
    virtual ~EnableTracking() = default;
    virtual bool is_motor_enabled() const = 0;
    virtual bool has_dedicated_enable() const = 0;
    virtual void register_state_callback(std::function<void(double print_time, bool is_enable)> cb) = 0;
};
class PrinterStepperEnable : public Module {
public:
    static constexpr const char* kLabel = "PrinterStepperEnable";
    virtual EnableTracking& lookup_enable(const std::string& name) = 0;              // ConfigError("Unknown stepper '<n>'") (stepper_enable.py:131)
    virtual std::vector<std::string> get_steppers() const = 0;
};
}  // namespace ph::kc
