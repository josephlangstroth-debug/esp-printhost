// SPDX-License-Identifier: GPL-3.0-only
// McuEndstop (contract 4.12): mcu.MCU_endstop (mcu.py:287-353). The constructor and the config callback run in the config phase and are real; home_start,
// home_wait and query_endstop run after the cut and are shells (contract D2).
#include <ph/kc/errors.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/units/stepper.h>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ph::kc {

// create_oid FIRST, then the config callback, then the TriggerDispatch (its trsync takes the next oid and registers its own callback after this one)
McuEndstop::McuEndstop(McuModel& mcu, KcPinParams& params)
    : mcu_(mcu), pin_(params.p.pin), pullup_(params.p.pullup), oid_(mcu.create_oid()) {
    mcu_.register_config_callback([this] { build_config(); });
    dispatch_ = std::make_unique<TriggerDispatch>(mcu);
}

McuModel& McuEndstop::get_mcu() { return mcu_; }

void McuEndstop::add_stepper(McuStepper& stepper) { dispatch_->add_stepper(stepper); }

std::vector<McuStepper*> McuEndstop::get_steppers() const { return dispatch_->get_steppers(); }

// _build_config (mcu.py:306-322)
void McuEndstop::build_config() {
    const std::string oid = std::to_string(oid_);
    mcu_.add_config_cmd("config_endstop oid=" + oid + " pin=" + pin_ + " pull_up=" + std::to_string(pullup_));
    mcu_.add_config_cmd("endstop_home oid=" + oid + " clock=0 sample_ticks=0 sample_count=0 rest_ticks=0 pin_value=0 trsync_oid=0 trigger_reason=0", false, true);
    const uint32_t cmd_queue = dispatch_->get_command_queue();
    home_cmd_ = mcu_.lookup_command("endstop_home oid=%c clock=%u sample_ticks=%u sample_count=%c rest_ticks=%u pin_value=%c trsync_oid=%c trigger_reason=%c", cmd_queue);
    query_cmd_ = mcu_.lookup_query_command("endstop_query_state oid=%c", "endstop_state oid=%c homing=%c next_clock=%u pin_value=%c", oid_, cmd_queue);
}

std::shared_ptr<Completion> McuEndstop::home_start(double, double, int, double, bool) { throw NotPortedError("MCU_endstop.home_start", 3); }

double McuEndstop::home_wait(double) { throw NotPortedError("MCU_endstop.home_wait", 3); }

int McuEndstop::query_endstop(double) { throw NotPortedError("MCU_endstop.query_endstop", 3); }

}  // namespace ph::kc
