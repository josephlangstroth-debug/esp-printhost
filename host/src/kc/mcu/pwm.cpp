// SPDX-License-Identifier: GPL-3.0-only
// McuPwm (contract 4.12): mcu.MCU_pwm (mcu.py:398-483). The config callback runs inside klippy:connect; set_pwm runs after the cut and is a shell
// (contract D2).
#include <ph/kc/errors.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/pynum.h>
#include <cstdint>
#include <string>
#include <utility>

namespace ph::kc {

McuPwm::McuPwm(McuModel& mcu, KcPinParams& params)
    : mcu_(mcu), pin_(params.p.pin), invert_(params.p.invert), start_value_(static_cast<double>(params.p.invert)),
      shutdown_value_(static_cast<double>(params.p.invert)) {
    mcu_.register_config_callback([this] { build_config(); });
}

McuModel& McuPwm::get_mcu() { return mcu_; }

void McuPwm::setup_max_duration(double max_duration) { max_duration_ = max_duration; }

void McuPwm::setup_cycle_time(double cycle_time, bool hardware_pwm) {
    cycle_time_ = cycle_time;
    hardware_pwm_ = hardware_pwm;
}

// an inverted pin takes 1. - v, then both values are clamped to [0, 1]: max(0., min(1., v))
void McuPwm::setup_start_value(double start_value, double shutdown_value) {
    if (invert_) {
        start_value = 1. - start_value;
        shutdown_value = 1. - shutdown_value;
    }
    start_value_ = pynum::py_max(0., pynum::py_min(1., start_value));
    shutdown_value_ = pynum::py_max(0., pynum::py_min(1., shutdown_value));
}

void McuPwm::build_config() {
    if (max_duration_ != 0. && start_value_ != shutdown_value_) throw PinError("Pin with max duration must have start value equal to shutdown value");
    const uint32_t cmd_queue = mcu_.alloc_command_queue();
    // mcu.py:436-438: estimated_print_time(reactor.monotonic()) + 0.200. In file mode the estimate is 0.0 whatever the event time is (the reactor clock read has
    // no effect), and McuModel gives no access to the printer, so the event time is not read.
    last_clock_ = mcu_.print_time_to_clock(mcu_.estimated_print_time(0.) + 0.200);
    const int64_t cycle_ticks = mcu_.seconds_to_clock(cycle_time_);
    const int64_t mdur_ticks = mcu_.seconds_to_clock(max_duration_);
    if (mdur_ticks >= (int64_t{1} << 31)) throw PinError("PWM pin max duration too large");
    if (hardware_pwm_) {
        pwm_max_ = mcu_.get_constant_float("PWM_MAX");
        mcu_.request_move_queue_slot();
        oid_ = mcu_.create_oid();
        // the %d of a real number truncates
        mcu_.add_config_cmd("config_pwm_out oid=" + std::to_string(oid_) + " pin=" + pin_ + " cycle_ticks=" + std::to_string(cycle_ticks) +
                            " value=" + std::to_string(pynum::py_int(start_value_ * pwm_max_)) +
                            " default_value=" + std::to_string(pynum::py_int(shutdown_value_ * pwm_max_)) + " max_duration=" + std::to_string(mdur_ticks));
        const int64_t svalue = pynum::py_int(start_value_ * pwm_max_ + 0.5);
        mcu_.add_config_cmd("queue_pwm_out oid=" + std::to_string(oid_) + " clock=" + std::to_string(last_clock_) + " value=" + std::to_string(svalue), false, true);
        set_cmd_ = mcu_.lookup_command("queue_pwm_out oid=%c clock=%u value=%hu", cmd_queue);
        return;
    }
    // software PWM
    if (shutdown_value_ != 0. && shutdown_value_ != 1.) throw PinError("shutdown value must be 0.0 or 1.0 on soft pwm");
    if (cycle_ticks >= (int64_t{1} << 31)) throw PinError("PWM pin cycle time too large");
    mcu_.request_move_queue_slot();
    oid_ = mcu_.create_oid();
    mcu_.add_config_cmd("config_digital_out oid=" + std::to_string(oid_) + " pin=" + pin_ + " value=" + std::to_string(start_value_ >= 1.0 ? 1 : 0) +
                        " default_value=" + std::to_string(shutdown_value_ >= 0.5 ? 1 : 0) + " max_duration=" + std::to_string(mdur_ticks));
    mcu_.add_config_cmd("set_digital_out_pwm_cycle oid=" + std::to_string(oid_) + " cycle_ticks=" + std::to_string(cycle_ticks));
    pwm_max_ = static_cast<double>(cycle_ticks);
    const int64_t svalue = pynum::py_int(start_value_ * static_cast<double>(cycle_ticks) + 0.5);
    mcu_.add_config_cmd("queue_digital_out oid=" + std::to_string(oid_) + " clock=" + std::to_string(last_clock_) + " on_ticks=" + std::to_string(svalue), true);
    set_cmd_ = mcu_.lookup_command("queue_digital_out oid=%c clock=%u on_ticks=%u", cmd_queue);
}

void McuPwm::set_pwm(double, double) { throw NotPortedError("MCU_pwm.set_pwm", 4); }

}  // namespace ph::kc
