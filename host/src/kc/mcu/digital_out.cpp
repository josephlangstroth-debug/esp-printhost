// SPDX-License-Identifier: GPL-3.0-only
// McuDigitalOut (contract 4.12): mcu.MCU_digital_out (mcu.py:355-396). The config callback runs inside klippy:connect; set_digital runs after the
// cut (mcu.py:392-396, plan 3 U.3).
#include <ph/kc/cmdenc.h>
#include <ph/kc/errors.h>
#include <ph/kc/mcu_model.h>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

McuDigitalOut::McuDigitalOut(McuModel& mcu, KcPinParams& params)
    : mcu_(mcu), pin_(params.p.pin), invert_(params.p.invert), start_value_(params.p.invert), shutdown_value_(params.p.invert) {
    mcu_.register_config_callback([this] { build_config(); });
}

McuModel& McuDigitalOut::get_mcu() { return mcu_; }

void McuDigitalOut::setup_max_duration(double max_duration) { max_duration_ = max_duration; }

// (not not start_value) ^ invert
void McuDigitalOut::setup_start_value(double start_value, double shutdown_value) {
    start_value_ = (start_value != 0.) ^ (invert_ != 0);
    shutdown_value_ = (shutdown_value != 0.) ^ (invert_ != 0);
}

void McuDigitalOut::build_config() {
    if (max_duration_ != 0. && start_value_ != shutdown_value_) throw PinError("Pin with max duration must have start value equal to shutdown value");
    const int64_t mdur_ticks = mcu_.seconds_to_clock(max_duration_);
    if (mdur_ticks >= (int64_t{1} << 31)) throw PinError("Digital pin max duration too large");
    mcu_.request_move_queue_slot();
    oid_ = mcu_.create_oid();
    mcu_.add_config_cmd("config_digital_out oid=" + std::to_string(oid_) + " pin=" + pin_ + " value=" + std::to_string(start_value_) +
                        " default_value=" + std::to_string(shutdown_value_) + " max_duration=" + std::to_string(mdur_ticks));
    mcu_.add_config_cmd("update_digital_out oid=" + std::to_string(oid_) + " value=" + std::to_string(start_value_), false, true);
    const uint32_t cmd_queue = mcu_.alloc_command_queue();
    set_cmd_ = mcu_.lookup_command("queue_digital_out oid=%c clock=%u on_ticks=%u", cmd_queue);
}

// clock = print_time_to_clock(print_time); send [oid, clock, (not not value) ^ invert] with minclock = _last_clock, reqclock = clock; _last_clock = clock
void McuDigitalOut::set_digital(double print_time, int value) {
    const int64_t clock = mcu_.print_time_to_clock(print_time);
    set_cmd_->send({CmdValue::Int(oid_), CmdValue::Int(clock), CmdValue::Int((value != 0) ^ (invert_ != 0))}, static_cast<uint64_t>(last_clock_),
                   static_cast<uint64_t>(clock));
    last_clock_ = clock;
}

}  // namespace ph::kc
