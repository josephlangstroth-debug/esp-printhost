// SPDX-License-Identifier: GPL-3.0-only
// McuEndstop (contract 4.12): mcu.MCU_endstop (mcu.py:287-353). The constructor and the config callback run in the config phase; home_start, home_wait and
// query_endstop are the plan 3 bodies (U.10), whose live branches (is_fileoutput() false) are plan 5 shells (contract 7.1).
#include <ph/kc/errors.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/reactor.h>
#include <ph/kc/units/stepper.h>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace ph::kc {

// create_oid FIRST, then the config callback, then the TriggerDispatch (its trsync takes the next oid and registers its own callback after this one)
McuEndstop::McuEndstop(McuModel& mcu, KcPinParams& params)
    : mcu_(mcu), pin_(params.p.pin), pullup_(params.p.pullup), invert_(params.p.invert), oid_(mcu.create_oid()) {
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

// mcu.py:322-333: the dispatcher starts first (its three messages), then endstop_home on the trsync queue with reqclock = clock
std::shared_ptr<Completion> McuEndstop::home_start(double print_time, double sample_time, int sample_count, double rest_time, bool triggered) {
    const int64_t clock = mcu_.print_time_to_clock(print_time);
    const int64_t rest_ticks = mcu_.print_time_to_clock(print_time + rest_time) - clock;
    rest_ticks_ = rest_ticks;
    std::shared_ptr<Completion> trigger_completion = dispatch_->start(print_time);
    home_cmd_->send({CmdValue::Int(oid_), CmdValue::Int(clock), CmdValue::Int(mcu_.seconds_to_clock(sample_time)), CmdValue::Int(sample_count),
                     CmdValue::Int(rest_ticks), CmdValue::Int((triggered ? 1 : 0) ^ invert_), CmdValue::Int(dispatch_->get_oid()),
                     CmdValue::Int(McuTrsync::kReasonEndstopHit)},
                    0, static_cast<uint64_t>(clock));
    return trigger_completion;
}

// mcu.py:334-347: the all-zero endstop_home stops the MCU's homing; file mode returns home_end_time, the live branch (the query) is a plan 5 shell
double McuEndstop::home_wait(double home_end_time) {
    dispatch_->wait_end(home_end_time);
    home_cmd_->send({CmdValue::Int(oid_), CmdValue::Int(0), CmdValue::Int(0), CmdValue::Int(0), CmdValue::Int(0), CmdValue::Int(0), CmdValue::Int(0), CmdValue::Int(0)});
    const int res = dispatch_->stop();
    if (res >= McuTrsync::kReasonCommsTimeout) throw CommandError("Communication timeout during homing");
    if (res != McuTrsync::kReasonEndstopHit) return 0.;
    if (mcu_.is_fileoutput()) return home_end_time;
    throw NotPortedError("MCU_endstop.home_wait live branch", 5);
}

// mcu.py:348-353: the clock is computed first; file mode returns the int 0 and sends nothing, the live branch (the query) is a plan 5 shell
int McuEndstop::query_endstop(double print_time) {
    const int64_t clock = mcu_.print_time_to_clock(print_time);
    static_cast<void>(clock);   // the live branch's minclock
    if (mcu_.is_fileoutput()) return 0;
    throw NotPortedError("MCU_endstop.query_endstop live branch", 5);
}

}  // namespace ph::kc
