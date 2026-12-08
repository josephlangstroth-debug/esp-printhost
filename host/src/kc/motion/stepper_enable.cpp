// SPDX-License-Identifier: GPL-3.0-only
// PrinterStepperEnable (contract 4.17, N.3): extras/stepper_enable.py:11-135. See stepper_enable_impl.h.
#include "stepper_enable_impl.h"
#include "motion_shell.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <memory>
#include <string>
#include <utility>

namespace ph::kc {

namespace {

constexpr const char* kSetStepperEnableHelp = "Enable/disable individual stepper by name";   // K/extras/stepper_enable.py:117

}  // namespace

// K/extras/stepper_enable.py:26-44
std::shared_ptr<StepperEnablePin> setup_enable_pin(Printer& printer, const std::string* pin) {
    if (pin == nullptr) {
        // no enable line (stepper always enabled)
        auto enable = std::make_shared<StepperEnablePin>(nullptr, 9999);
        enable->is_dedicated = false;
        return enable;
    }
    KcPinParams& params = printer.pins().lookup_pin(*pin, true, false, std::string("stepper_enable"));
    if (params.user) {
        // shared enable line
        auto enable = std::static_pointer_cast<StepperEnablePin>(params.user);
        enable->is_dedicated = false;
        return enable;
    }
    if (params.chip == nullptr) throw KcError("stepper_enable: the chip of pin '" + *pin + "' has no object");
    std::shared_ptr<McuDigitalOut> mcu_enable = std::dynamic_pointer_cast<McuDigitalOut>(params.chip->setup_pin("digital_out", params));
    if (!mcu_enable) throw KcError("stepper_enable: the chip of pin '" + *pin + "' has no digital_out");
    mcu_enable->setup_max_duration(0.);
    auto enable = std::make_shared<StepperEnablePin>(mcu_enable, 0);
    params.user = enable;
    return enable;
}

EnableTrackingImpl::EnableTrackingImpl(McuStepperImpl& stepper, std::shared_ptr<StepperEnablePin> enable) : stepper_(stepper), enable_(std::move(enable)) {
    std::weak_ptr<bool> alive = alive_;
    stepper_.add_active_callback([this, alive](double print_time) {
        if (alive.lock()) motor_enable(print_time);
    });
}

EnableTrackingImpl::~EnableTrackingImpl() = default;

bool EnableTrackingImpl::is_motor_enabled() const { return is_enabled_; }

bool EnableTrackingImpl::has_dedicated_enable() const { return enable_->is_dedicated; }

void EnableTrackingImpl::register_state_callback(std::function<void(double, bool)> cb) { callbacks_.push_back(std::move(cb)); }

void EnableTrackingImpl::motor_enable(double) { throw NotPortedError("EnableTracking.motor_enable", 3); }

void EnableTrackingImpl::motor_disable(double) { throw NotPortedError("EnableTracking.motor_disable", 3); }

// K/extras/stepper_enable.py:79-90
StepperEnableImpl::StepperEnableImpl(Printer& printer) : printer_(printer) {
    printer_.register_event_handler("gcode:request_restart", lbl::PrinterStepperEnableHandleRequestRestart,
                                    motion_shell_event(lbl::PrinterStepperEnableHandleRequestRestart, 3));
    GCodeDispatch& gcode = printer_.gcode();
    gcode.register_command("M18", lbl::PrinterStepperEnableCmdM18, motion_shell_handler(lbl::PrinterStepperEnableCmdM18, 3));
    gcode.register_command("M84", lbl::PrinterStepperEnableCmdM18, motion_shell_handler(lbl::PrinterStepperEnableCmdM18, 3));
    gcode.register_command("SET_STEPPER_ENABLE", lbl::PrinterStepperEnableCmdSETSTEPPERENABLE,
                           motion_shell_handler(lbl::PrinterStepperEnableCmdSETSTEPPERENABLE, 3), false, std::string(kSetStepperEnableHelp));
}

// K/extras/stepper_enable.py:91-94
void StepperEnableImpl::register_stepper(Config& config, McuStepperImpl& mcu_stepper) {
    const std::string name = mcu_stepper.get_name();
    const PyVal pin = config.get("enable_pin", PyVal::none());
    std::string pin_text;
    if (!is_none(pin)) pin_text = as_str(pin);
    std::shared_ptr<StepperEnablePin> enable = setup_enable_pin(printer_, is_none(pin) ? nullptr : &pin_text);
    if (enable_lines_.find(name) == enable_lines_.end()) order_.push_back(name);
    enable_lines_[name] = std::make_unique<EnableTrackingImpl>(mcu_stepper, std::move(enable));
}

// K/extras/stepper_enable.py:91-98: runs after the cut (kinematics _motor_off, the idle timeout), a shell of plan 3
void StepperEnableImpl::motor_off() { throw NotPortedError("PrinterStepperEnable.motor_off", 3); }

// K/extras/stepper_enable.py:128-132
EnableTracking& StepperEnableImpl::lookup_enable(const std::string& name) {
    auto it = enable_lines_.find(name);
    if (it == enable_lines_.end()) throw ConfigError("Unknown stepper '" + name + "'");
    return *it->second;
}

// K/extras/stepper_enable.py:133-134
std::vector<std::string> StepperEnableImpl::get_steppers() const { return order_; }

// K/extras/stepper_enable.py:136-137
ModulePtr stepper_enable_load_config(Printer& printer, Config&) { return std::make_shared<StepperEnableImpl>(printer); }

}  // namespace ph::kc
