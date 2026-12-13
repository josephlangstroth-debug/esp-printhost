// SPDX-License-Identifier: GPL-3.0-only
// Digest (contract sections 3.6 and 4.8): the three SHA-256 stream hashes and the counters of one replay case.
#pragma once
#include <ph/kc/mcu_msg.h>
#include <ph/kc/sha256.h>
#include <cstdint>
#include <string>

namespace ph::kc {

// Hooked at serialqueue_send_batch (stepcompress.c:823); records of messages passed to send_batch only (class S), in call order and list order.
// Three running SHA-256 states: D_pay over [len:1][payload]; D_full over [len:1][payload][min_clock:8 LE][req_clock:8 LE]; D_batch over the
// D_pay stream plus one 0xFF byte after each send_batch call (end_batch). The hex accessors finalise copies, so they can be called at any
// point and the stream goes on.
struct Digest {
    // Throws std::length_error, leaving the digest unchanged, for a payload above 255 bytes (the length is one byte; MCU payloads stop at 64).
    void add(const McuMsg& m);
    void end_batch();
    // Taken from the stepcompress_fill row (a negative id means "not set"). add() then decodes the leading msgid VLQ of each message and counts
    // queue_step (msgid, oid, interval, count, add: steps += |count|) and set_next_step_dir. A queue_step that does not decode through its five
    // fields counts as a message only. Without tags only msgs is counted.
    void set_tags(int32_t queue_step_msgid, int32_t set_next_step_dir_msgid);
    // Start the next case: counters to zero and the three hashes back to the empty-stream SHA-256. The tags are kept (one dictionary serves every case).
    void reset();

    uint64_t msgs = 0, queue_step = 0, set_next_step_dir = 0, steps = 0;   // steps = sum of |count| of queue_step
    std::string d_pay_hex() const;
    std::string d_full_hex() const;
    std::string d_batch_hex() const;   // always computed here; "n/a" is printed by kc_digest, which has no batch boundaries

private:
    Sha256 pay_, full_, batch_;
    int32_t queue_step_msgid_ = -1, set_dir_msgid_ = -1;
};

}  // namespace ph::kc
