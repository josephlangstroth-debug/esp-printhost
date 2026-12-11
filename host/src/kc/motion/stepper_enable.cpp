// SPDX-License-Identifier: GPL-3.0-only
// PrinterStepperEnable (contract 4.17, N.3): extras/stepper_enable.py:11-135. See stepper_enable_impl.h.
#include "stepper_enable_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/reactor.h>
#include <ph/kc/status.h>
#include <ph/kc/units/toolhead.h>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace ph::kc {

namespace {

constexpr double kDisableStallTime = 0.100;   // K/extras/stepper_enable.py:8 (DISABLE_STALL_TIME)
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

// K/extras/stepper_enable.py:16-19
void StepperEnablePin::set_enable(double print_time) {
    if (enable_count == 0) send_digital(print_time, 1);
    enable_count += 1;
}

// K/extras/stepper_enable.py:20-23
void StepperEnablePin::set_disable(double print_time) {
    enable_count -= 1;
    if (enable_count == 0) send_digital(print_time, 0);
}

void StepperEnablePin::send_digital(double print_time, int value) { mcu_enable->set_digital(print_time, value); }

// K/extras/stepper_enable.py:46-51
EnableTrackingImpl::EnableTrackingImpl(McuStepperImpl& stepper, std::shared_ptr<StepperEnablePin> enable) : stepper_(stepper), enable_(std::move(enable)) {
    arm();
}

void EnableTrackingImpl::arm() {
    std::weak_ptr<bool> alive = alive_;
    stepper_.add_active_callback([this, alive](double print_time) {
        if (alive.lock()) motor_enable(print_time);
    });
}

EnableTrackingImpl::~EnableTrackingImpl() = default;

bool EnableTrackingImpl::is_motor_enabled() const { return is_enabled_; }

bool EnableTrackingImpl::has_dedicated_enable() const { return enable_->is_dedicated; }

void EnableTrackingImpl::register_state_callback(std::function<void(double, bool)> cb) { callbacks_.push_back(std::move(cb)); }

// K/extras/stepper_enable.py:54-59
void EnableTrackingImpl::motor_enable(double print_time) {
    if (!is_enabled_) {
        for (const auto& cb : callbacks_) cb(print_time, true);
        enable_->set_enable(print_time);
        is_enabled_ = true;
    }
}

// K/extras/stepper_enable.py:60-67
void EnableTrackingImpl::motor_disable(double print_time) {
    if (is_enabled_) {
        // enable the stepper on future stepper movement
        for (const auto& cb : callbacks_) cb(print_time, false);
        enable_->set_disable(print_time);
        is_enabled_ = false;
        arm();
    }
}

// K/extras/stepper_enable.py:79-90
StepperEnableImpl::StepperEnableImpl(Printer& printer) : printer_(printer) {
    // :115-116: _handle_request_restart ignores its print_time and turns the motors off
    printer_.register_event_handler("gcode:request_restart", lbl::PrinterStepperEnableHandleRequestRestart, [this](const EventArgs&) { motor_off(); });
    GCodeDispatch& gcode = printer_.gcode();
    // :117-119: cmd_M18 is registered under both names (D21: the handler returns Step::done())
    auto cmd_m18 = [this](ph::gc::GCodeCommand&) -> ph::gc::Step {
        motor_off();
        return ph::gc::Step::done();
    };
    gcode.register_command("M18", lbl::PrinterStepperEnableCmdM18, cmd_m18);
    gcode.register_command("M84", lbl::PrinterStepperEnableCmdM18, cmd_m18);
    gcode.register_command("SET_STEPPER_ENABLE", lbl::PrinterStepperEnableCmdSETSTEPPERENABLE,
                           [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
                               cmd_SET_STEPPER_ENABLE(gcmd);
                               return ph::gc::Step::done();
                           },
                           false, std::string(kSetStepperEnableHelp));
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

// K/extras/stepper_enable.py:91-98: the enable lines in insertion order (order_), never the sorted std::map (F2 0.6)
void StepperEnableImpl::motor_off() {
    std::shared_ptr<ToolHead> toolhead = printer_.lookup_as<ToolHead>("toolhead");
    toolhead->dwell(kDisableStallTime);
    const double print_time = toolhead->get_last_move_time();
    for (const std::string& name : order_) enable_lines_.at(name)->motor_disable(print_time);
    EventArgs args;
    args.values = {Value(print_time)};
    printer_.send_event("stepper_enable:motor_off", args);
    toolhead->dwell(kDisableStallTime);
}

// K/extras/stepper_enable.py:99-110 (the logging.info lines write no recorded channel); the caller has checked the name (:123), so the line exists
void StepperEnableImpl::motor_debug_enable(const std::string& stepper, bool enable) {
    std::shared_ptr<ToolHead> toolhead = printer_.lookup_as<ToolHead>("toolhead");
    toolhead->dwell(kDisableStallTime);
    const double print_time = toolhead->get_last_move_time();
    EnableTrackingImpl& el = *enable_lines_.at(stepper);
    if (enable)
        el.motor_enable(print_time);
    else
        el.motor_disable(print_time);
    toolhead->dwell(kDisableStallTime);
}

// K/extras/stepper_enable.py:121-128: an absent STEPPER is Python's None, which no enable line has; then ENABLE (default 1, any non-zero enables)
void StepperEnableImpl::cmd_SET_STEPPER_ENABLE(ph::gc::GCodeCommand& gcmd) {
    const std::optional<std::string> stepper_name = gcmd.get_opt("STEPPER");
    if (!stepper_name || enable_lines_.find(*stepper_name) == enable_lines_.end()) {
        gcmd.respond_info("SET_STEPPER_ENABLE: Invalid stepper \"" + stepper_name.value_or("None") + "\"");
        return;
    }
    const int64_t stepper_enable = gcmd.get_int_or("ENABLE", 1);
    motor_debug_enable(*stepper_name, stepper_enable != 0);
}

// K/extras/stepper_enable.py:111-114: {'steppers': {name: is_motor_enabled()}} in the dict's (insertion) order
StatusVal StepperEnableImpl::get_status(double) {
    StatusVal steppers = StatusVal::dict();
    for (const std::string& name : order_) steppers.set(name, StatusVal::boolean(enable_lines_.at(name)->is_motor_enabled()));
    StatusVal status = StatusVal::dict();
    status.set("steppers", std::move(steppers));
    return status;
}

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
