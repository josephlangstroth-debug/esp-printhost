// SPDX-License-Identifier: GPL-3.0-only
// McuDigitalOut (contract 4.12): mcu.MCU_digital_out (mcu.py:355-396). The config callback runs inside klippy:connect; set_digital runs after the
// cut and is a shell (contract D2).
#include <ph/kc/errors.h>
#include <ph/kc/mcu_model.h>
#include <cstdint>
#include <string>
#include <utility>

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

void McuDigitalOut::set_digital(double, int) { throw NotPortedError("MCU_digital_out.set_digital", 4); }

}  // namespace ph::kc
