// SPDX-License-Identifier: GPL-3.0-only
// PrinterStepperEnable, EnableTracking and StepperEnablePin (contract 4.17, N.3): extras/stepper_enable.py:11-135. The constructors, setup_enable_pin,
// register_stepper, lookup_enable and get_steppers run in the config phase and are real; motor_enable and motor_disable (plan 3, MD.2), motor_off, the
// gcode:request_restart handler and get_status (plan 3, MD.3), motor_debug_enable and the commands M18, M84 and SET_STEPPER_ENABLE (plan 3, MD.8) are
// real. Private to host/src/kc/motion; tests reach it through this header, so every accessor a test names is public here.
#pragma once
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "ph/gcode_rt/command.h"
#include <ph/kc/chips.h>
#include <ph/kc/config.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/status.h>
#include <ph/kc/units/stepper_enable.h>
#include "stepper_impl.h"

namespace ph::kc {

// K/extras/stepper_enable.py:11-24: one enable line, shared by every stepper that names the same pin (the record of the pin keeps it in `user`)
struct StepperEnablePin {
    StepperEnablePin(std::shared_ptr<McuDigitalOut> mcu_enable, int count) : mcu_enable(std::move(mcu_enable)), enable_count(count) {}
    virtual ~StepperEnablePin() = default;
    void set_enable(double print_time);    // :16-19: writes 1 when the count was 0, then counts up
    void set_disable(double print_time);   // :20-23: counts down, then writes 0 when the count reaches 0
    // the one seam (contract Changes 41): mcu_enable->set_digital(print_time, value); a test double records the write instead
    virtual void send_digital(double print_time, int value);
    std::shared_ptr<McuDigitalOut> mcu_enable;   // null for a stepper with no enable pin (its count 9999 never reaches 0, so send_digital is never called)
    int enable_count;
    bool is_dedicated = true;
};

// K/extras/stepper_enable.py:26-44; a null pin is Python's None
std::shared_ptr<StepperEnablePin> setup_enable_pin(Printer& printer, const std::string* pin);

// K/extras/stepper_enable.py:47-74
class EnableTrackingImpl : public EnableTracking {
public:
    // registers motor_enable as an active callback of the stepper (stepper_enable.py:53)
    EnableTrackingImpl(McuStepperImpl& stepper, std::shared_ptr<StepperEnablePin> enable);
    ~EnableTrackingImpl() override;
    EnableTrackingImpl(const EnableTrackingImpl&) = delete;              // the active callback holds `this`
    EnableTrackingImpl& operator=(const EnableTrackingImpl&) = delete;
    bool is_motor_enabled() const override;
    bool has_dedicated_enable() const override;
    void register_state_callback(std::function<void(double print_time, bool is_enable)> cb) override;
    void motor_enable(double print_time) override;    // stepper_enable.py:54-59
    void motor_disable(double print_time) override;   // :60-67 (arms the active callback again)
private:
    void arm();   // stepper_enable.py:51, 67: registers motor_enable as an active callback of the stepper, guarded by alive_
    McuStepperImpl& stepper_;
    std::shared_ptr<StepperEnablePin> enable_;
    std::vector<std::function<void(double, bool)>> callbacks_;
    bool is_enabled_ = false;
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);   // the stepper's active callback outlives this object when the stepper does: it checks this first
};

// K/extras/stepper_enable.py:77-135
class StepperEnableImpl : public PrinterStepperEnable {
public:
    // gcode:request_restart handler, then M18, M84, SET_STEPPER_ENABLE (stepper_enable.py:79-90)
    explicit StepperEnableImpl(Printer& printer);
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    void register_stepper(Config& config, McuStepperImpl& mcu_stepper);   // stepper_enable.py:91-94
    void motor_off() override;                                            // stepper_enable.py:91-98: walks order_, never the std::map (F2 0.6)
    void motor_debug_enable(const std::string& stepper, bool enable) override;   // stepper_enable.py:99-110
    StatusVal get_status(double eventtime) override;                      // :111-114: {"steppers": {name: Bool}} in registration order
    EnableTracking& lookup_enable(const std::string& name) override;
    std::vector<std::string> get_steppers() const override;
private:
    void cmd_SET_STEPPER_ENABLE(ph::gc::GCodeCommand& gcmd);              // stepper_enable.py:121-128
    Printer& printer_;
    std::map<std::string, std::unique_ptr<EnableTrackingImpl>> enable_lines_;
    std::vector<std::string> order_;                                      // registration order (a Python dict keeps it; a name registered again keeps its first place)
};

// the table row's load_config (K/extras/stepper_enable.py:136-137)
ModulePtr stepper_enable_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
