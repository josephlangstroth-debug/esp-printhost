// SPDX-License-Identifier: GPL-3.0-only
// McuMsg, McuSink and RecordingSink (contract section 3.4): the message a core hands to the MCU side and the sink that takes it.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ph::kc {

struct McuMsg {                                      // SPEC 5.4.3
    // command-queue id; numbering is not part of the pass rule. Two id spaces meet here: a Python-sent message carries the id that
    // McuSink::alloc_command_queue() returned (dense, in allocation order, the default queue is 0); a batch member carries the opaque id of the
    // steppersync's own queue (see send_batch), which is not in that space and may equal one of its ids.
    uint32_t cq = 0;
    // For batch (S) messages the values at serialqueue_send_batch time (after steppersync_flush rewrote min_clock and the shim clamped it); for a
    // from_python message the values of the serialqueue_send call BEFORE the clamp (the reference M record takes them from the pre-clamp tape row).
    uint64_t min_clock = 0, req_clock = 0;
    uint64_t notify_id = 0;
    std::vector<uint8_t> bytes;                      // msgid VLQ + argument VLQs, no frame (P1 payload)
    std::string text;                                // optional decoded text; empty until requested
    bool from_python = true;                         // false for messages created by the vendored C and sent through send_batch
    // A message of CommandWrapper::send: the integer values it was given, one per parameter of the message in order (0 for an enumerated or buffer
    // parameter). They are the Python ints that the reference M record of a py:true message holds (contract 4.2, 64-bit exact), where the bytes
    // keep only bits 0-34 of a clock and the decode masks an unsigned value to 32 bits. Empty for every other message (config and init lines,
    // batch members, replayed tape rows): write_m_jsonl then takes every argument from the bytes.
    std::vector<int64_t> py_ints;
};

class McuSink {
public:
    virtual ~McuSink();
    virtual uint32_t alloc_command_queue() = 0;
    // serialqueue_send, but NOT with the clamp: the real serialqueue_send is message_fill plus serialqueue_send_one, so the real library clamps
    // min_clock (to req_clock - 2^31, unless req_clock is the background-priority value) like for every message; the replay shim hands the
    // sink the values of the call BEFORE the clamp, because the reference M record carries the pre-clamp tape values (contract amendment 31).
    // A real-time sink must apply the clamp itself when it schedules the message.
    virtual void send(const McuMsg& m) = 0;
    // One steppersync_flush; list order kept. The members are already clamped. The cq of a batch is an opaque id of the steppersync's own queue
    // (the vendored steppersync_alloc makes it with serialqueue_alloc_commandqueue(), which the sink never sees): it is outside the
    // alloc_command_queue() space, equals one of those ids only by accident, and a sink must not look it up there.
    virtual void send_batch(uint32_t cq, const McuMsg* msgs, size_t n) = 0;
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
