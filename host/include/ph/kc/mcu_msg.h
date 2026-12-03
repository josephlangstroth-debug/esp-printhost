// SPDX-License-Identifier: GPL-3.0-only
// McuMsg, McuSink and RecordingSink (contract section 3.4): the message a core hands to the MCU side and the sink that takes it.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ph::kc {

struct McuMsg {                                      // SPEC 5.4.3
    uint32_t cq = 0;                                 // command-queue id, dense in allocation order (default queue 0); numbering is not part of the pass rule
    // For batch (S) messages the values at serialqueue_send_batch time (after steppersync_flush rewrote min_clock and the shim clamped it); for a
    // from_python message the values of the serialqueue_send call BEFORE the clamp (the reference M record takes them from the pre-clamp tape row).
    uint64_t min_clock = 0, req_clock = 0;
    uint64_t notify_id = 0;
    std::vector<uint8_t> bytes;                      // msgid VLQ + argument VLQs, no frame (P1 payload)
    std::string text;                                // optional decoded text; empty until requested
    bool from_python = true;                         // false for messages created by the vendored C and sent through send_batch
};

class McuSink {
public:
    virtual ~McuSink();
    virtual uint32_t alloc_command_queue() = 0;
    virtual void send(const McuMsg& m) = 0;                                              // serialqueue_send semantics
    virtual void send_batch(uint32_t cq, const McuMsg* msgs, size_t n) = 0;              // one steppersync_flush; list order kept
    virtual void send_one(uint32_t cq, const McuMsg& m) = 0;
    virtual void set_clock_est(double est_freq, double conv_time, uint64_t conv_clock, uint64_t last_clock) = 0;
    virtual bool is_fileoutput() const = 0;
};

// PC sink: appends per arrival and never reorders across queues; the stage-4 sink is SerialQueueLite.
// send stores the message as given; send_one and send_batch store it with cq = the call's cq (send_batch also with from_python = false); alloc_command_queue returns
// 0, 1, 2, ...; is_fileoutput() is the constructor flag. Records are phase 'C' until mark_ready(), 'R' after it.
class RecordingSink : public McuSink {
public:
    explicit RecordingSink(bool fileoutput = true);
    void mark_ready();                               // the phase marker at klippy:ready: later messages have phase 'R'
    struct Rec { McuMsg msg; char phase; /* 'C' or 'R' */ int64_t case_id = -1; };
    void set_case(int64_t k);                        // later records carry case_id k; write_m_jsonl emits "case":k right after "i" when case_id >= 0
    const std::vector<Rec>& records() const;

    struct ClockEst { double est_freq = 0, conv_time = 0; uint64_t conv_clock = 0, last_clock = 0; };
    const ClockEst* clock_est() const;               // the latest set_clock_est values, null until the first call

    uint32_t alloc_command_queue() override;
    void send(const McuMsg& m) override;
    void send_batch(uint32_t cq, const McuMsg* msgs, size_t n) override;
    void send_one(uint32_t cq, const McuMsg& m) override;
    void set_clock_est(double est_freq, double conv_time, uint64_t conv_clock, uint64_t last_clock) override;
    bool is_fileoutput() const override;

private:
    void add(const McuMsg& m, bool from_python);
    std::vector<Rec> recs_;
    bool fileoutput_;
    bool ready_ = false;
    int64_t case_ = -1;
    uint32_t next_cq_ = 0;
    ClockEst est_;
    bool have_est_ = false;
};

}  // namespace ph::kc
