// SPDX-License-Identifier: GPL-3.0-only
// McuTrsync and TriggerDispatch (contract 4.12): mcu.MCU_trsync (mcu.py:105-223) and mcu.TriggerDispatch (mcu.py:226-285). The constructors, the config
// callback, the stepper bookkeeping and McuTrsync::start, set_home_end_time and stop (plan 3 U.8) are real; every other method that runs after the cut is a
// shell (contract D2).
#include <ph/kc/errors.h>
#include <ph/kc/labels_mcu.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/printer.h>
#include <ph/kc/pynum.h>
#include <ph/kc/units/stepper.h>
#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

McuTrsync::McuTrsync(McuModel& mcu, chelper::TrDispatch& dispatch) : mcu_(mcu), dispatch_(dispatch), oid_(mcu.create_oid()), cmd_queue_(mcu.alloc_command_queue()) {
    mcu_.register_config_callback([this] { build_config(); });
    mcu_.printer_.register_event_handler("klippy:shutdown", lbl::MCUTrsyncShutdown, [](const EventArgs&) {
        throw NotPortedError(lbl::MCUTrsyncShutdown, 4);
    });
}

McuModel& McuTrsync::get_mcu() { return mcu_; }

int McuTrsync::get_oid() const { return oid_; }

uint32_t McuTrsync::get_command_queue() const { return cmd_queue_; }

void McuTrsync::add_stepper(McuStepper& stepper) {
    if (std::find(steppers_.begin(), steppers_.end(), &stepper) != steppers_.end()) return;
    steppers_.push_back(&stepper);
}

std::vector<McuStepper*> McuTrsync::get_steppers() const { return steppers_; }

// _build_config (mcu.py:140-189)
void McuTrsync::build_config() {
    const std::string oid = std::to_string(oid_);
    mcu_.add_config_cmd("config_trsync oid=" + oid);
    mcu_.add_config_cmd("trsync_start oid=" + oid + " report_clock=0 report_ticks=0 expire_reason=0", false, true);
    start_cmd_ = mcu_.lookup_command("trsync_start oid=%c report_clock=%u report_ticks=%u expire_reason=%c", cmd_queue_);
    set_timeout_cmd_ = mcu_.lookup_command("trsync_set_timeout oid=%c clock=%u", cmd_queue_);
    trigger_cmd_ = mcu_.lookup_command("trsync_trigger oid=%c reason=%c", cmd_queue_);
    query_cmd_ = mcu_.lookup_query_command("trsync_trigger oid=%c reason=%c", "trsync_state oid=%c can_trigger=%c trigger_reason=%c clock=%u", oid_, cmd_queue_);
    stepper_stop_cmd_ = mcu_.lookup_command("stepper_stop_on_trigger oid=%c trsync_oid=%c", cmd_queue_);
    // the trdispatch_mcu object: three tags looked up on the default queue
    const uint32_t set_timeout_tag = mcu_.lookup_command("trsync_set_timeout oid=%c clock=%u").msgtag();
    const uint32_t trigger_tag = mcu_.lookup_command("trsync_trigger oid=%c reason=%c").msgtag();
    const uint32_t state_tag = mcu_.lookup_command("trsync_state oid=%c can_trigger=%c trigger_reason=%c clock=%u").msgtag();
    dispatch_mcu_ = dispatch_.mcu_alloc(mcu_.sink_queue().raw(), mcu_.raw_queues_.at(cmd_queue_), static_cast<uint32_t>(oid_), set_timeout_tag, trigger_tag, state_tag);
}

// mcu.py:191-212. register_response has no counterpart: it writes no row and no tape.
void McuTrsync::start(double print_time, double report_offset, std::shared_ptr<Completion> trigger_completion, double expire_timeout) {
    trigger_completion_ = std::move(trigger_completion);
    home_end_clock_.reset();
    const int64_t clock = mcu_.print_time_to_clock(print_time);
    const int64_t expire_ticks = mcu_.seconds_to_clock(expire_timeout);
    const int64_t expire_clock = clock + expire_ticks;
    const int64_t report_ticks = mcu_.seconds_to_clock(expire_timeout * .3);
    const int64_t report_clock = clock + pynum::py_int(static_cast<double>(report_ticks) * report_offset + .5);
    const int64_t min_extend_ticks = pynum::py_int(static_cast<double>(report_ticks) * .8 + .5);
    dispatch_.mcu_setup(dispatch_mcu_, static_cast<uint64_t>(clock), static_cast<uint64_t>(expire_clock), static_cast<uint64_t>(expire_ticks),
                        static_cast<uint64_t>(min_extend_ticks));
    start_cmd_->send({CmdValue::Int(oid_), CmdValue::Int(report_clock), CmdValue::Int(report_ticks), CmdValue::Int(kReasonCommsTimeout)}, 0,
                     static_cast<uint64_t>(report_clock));
    for (McuStepper* s : steppers_) stepper_stop_cmd_->send({CmdValue::Int(s->get_oid()), CmdValue::Int(oid_)});
    set_timeout_cmd_->send({CmdValue::Int(oid_), CmdValue::Int(expire_clock)}, 0, static_cast<uint64_t>(expire_clock));
}

// mcu.py:213-214
void McuTrsync::set_home_end_time(double home_end_time) { home_end_clock_ = mcu_.print_time_to_clock(home_end_time); }

// mcu.py:215-224: in file mode REASON_ENDSTOP_HIT before any query; the live branch (the query and note_homing_end) is a plan 5 shell
int McuTrsync::stop() {
    trigger_completion_.reset();
    if (mcu_.is_fileoutput()) return kReasonEndstopHit;
    throw NotPortedError("MCU_trsync.stop live branch", 5);
}

TriggerDispatch::TriggerDispatch(McuModel& mcu) { trsyncs_.push_back(std::make_unique<McuTrsync>(mcu, trdispatch_)); }

int TriggerDispatch::get_oid() const { return trsyncs_.front()->get_oid(); }

uint32_t TriggerDispatch::get_command_queue() const { return trsyncs_.front()->get_command_queue(); }

namespace {

bool starts_with(const std::string& text, const std::string& prefix) { return text.compare(0, prefix.size(), prefix) == 0; }

}  // namespace

// mcu.py:240-255: the trsync of the stepper's MCU (by identity), a new one otherwise
void TriggerDispatch::add_stepper(McuStepper& stepper) {
    McuTrsync* trsync = nullptr;
    for (const std::unique_ptr<McuTrsync>& t : trsyncs_)
        if (&t->get_mcu() == &stepper.get_mcu()) trsync = t.get();   // a dict comprehension keeps the last one, and there is one per MCU
    if (trsync == nullptr) {
        trsyncs_.push_back(std::make_unique<McuTrsync>(stepper.get_mcu(), trdispatch_));
        trsync = trsyncs_.back().get();
    }
    trsync->add_stepper(stepper);
    // unsupported multi-mcu shared stepper rails: a `stepper_*` name whose first 9 characters open the name of a stepper of another trsync
    const std::string sname = stepper.get_name();
    if (!starts_with(sname, "stepper_")) return;
    const std::string axis = sname.substr(0, 9);
    for (const std::unique_ptr<McuTrsync>& other : trsyncs_) {
        if (other.get() == trsync) continue;
        for (McuStepper* s : other->get_steppers())
            if (starts_with(s->get_name(), axis)) throw ConfigError("Multi-mcu homing not supported on multi-mcu shared axis");
    }
}

std::vector<McuStepper*> TriggerDispatch::get_steppers() const {
    std::vector<McuStepper*> out;
    for (const std::unique_ptr<McuTrsync>& t : trsyncs_) {
        std::vector<McuStepper*> list = t->get_steppers();
        out.insert(out.end(), list.begin(), list.end());
    }
    return out;
}

std::shared_ptr<Completion> TriggerDispatch::start(double) { throw NotPortedError("TriggerDispatch.start", 3); }

void TriggerDispatch::wait_end(double) { throw NotPortedError("TriggerDispatch.wait_end", 3); }

int TriggerDispatch::stop() { throw NotPortedError("TriggerDispatch.stop", 3); }

}  // namespace ph::kc
