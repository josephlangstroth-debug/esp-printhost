// SPDX-License-Identifier: GPL-3.0-only
// RecordingSink (contract section 3.4): the recording McuSink of the replay driver and the unit tests.
#include <ph/kc/mcu_msg.h>

namespace ph::kc {

McuSink::~McuSink() = default;

RecordingSink::RecordingSink(bool fileoutput) : fileoutput_(fileoutput) {}

void RecordingSink::mark_ready() { ready_ = true; }

void RecordingSink::set_case(int64_t k) { case_ = k; }

const std::vector<RecordingSink::Rec>& RecordingSink::records() const { return recs_; }

const RecordingSink::ClockEst* RecordingSink::clock_est() const { return have_est_ ? &est_ : nullptr; }

void RecordingSink::add(const McuMsg& m, bool from_python) {
    Rec r;
    r.msg = m;
    r.msg.from_python = from_python;
    r.phase = ready_ ? 'R' : 'C';
    r.case_id = case_;
    recs_.push_back(std::move(r));
}

uint32_t RecordingSink::alloc_command_queue() { return next_cq_++; }

void RecordingSink::send(const McuMsg& m) { add(m, m.from_python); }

void RecordingSink::send_batch(uint32_t cq, const McuMsg* msgs, size_t n) {
    for (size_t i = 0; i < n; i++) {
        add(msgs[i], false);
        recs_.back().msg.cq = cq;
    }
}

void RecordingSink::send_one(uint32_t cq, const McuMsg& m) {
    add(m, m.from_python);
    recs_.back().msg.cq = cq;                        // the call names the queue, as for send_batch
}

void RecordingSink::set_clock_est(double est_freq, double conv_time, uint64_t conv_clock, uint64_t last_clock) {
    est_.est_freq = est_freq;
    est_.conv_time = conv_time;
    est_.conv_clock = conv_clock;
    est_.last_clock = last_clock;
    have_est_ = true;
}

bool RecordingSink::is_fileoutput() const { return fileoutput_; }

}  // namespace ph::kc
