// SPDX-License-Identifier: GPL-3.0-only
// Tape replay driver (contract sections 3.6 and 4.1): runs the rows of a tape T against the vendored chelper code through the serialqueue
// shim, into a RecordingSink, and feeds a Digest with the members of every steppersync flush (class S).
#pragma once
#include <ph/kc/digest.h>
#include <ph/kc/mcu_msg.h>
#include <cstdint>
#include <functional>
#include <istream>
#include <string>

namespace ph::kc {

struct ReplayOptions {
    bool allow_errorf = false;
    // Empty = no check; else it must equal the tape header's dict_sha256 (the SHA-256 of the dictionary FILE bytes), otherwise the replay stops
    // with exit code 4 and the error "dict_sha256 differs" before it runs a row (contract amendment 70).
    std::string dict_sha256_hex;
    // Called at every CASE row for the case that ends (not for the implicit case 0 of a tape whose first row is a CASE row) and once at the
    // end of the tape, then Digest::reset(). A tape without CASE rows is case 0. Not called when the replay stops with exit code 3 or 4.
    std::function<void(int64_t case_id, const Digest&)> on_case_done;
};

struct ReplayResult {
    bool ok;
    int exit_code;          // 0 ok; 1 the vendored code called errorf (and allow_errorf is false); 3 row outside the replay set or unknown name;
                            // 4 malformed tape or dict_sha256 difference
    std::string error;      // empty when ok; for codes 3 and 4 "row <n> (line <l>): <why>" (n = 0-based row number after the header)
    uint64_t rows;          // rows executed (events included)
    uint32_t errorf_count;  // shim error counter after the replay minus its value before it
};

// Executes tape rows (contract 4.1) in order: handles are (struct name, ordinal) and live per CASE; every serialqueue of the tape feeds `sink`;
// serialqueue_send rows go to the sink as from_python = true (never digested, their clocks as in the row, before any clamp); a steppersync flush
// goes as a batch with from_python = false and its members are digested. Every trapq is a zero-padded chelper::Trapq (amendment 85).
// A serialqueue_alloc_commandqueue row calls McuSink::alloc_command_queue once, in tape order, through the SinkQueue of the case's first
// serialqueue_alloc row, or, when the row comes first (W1's rows 0-2 do), through a private SinkQueue of the case: no tape gives exit code 4 for it.
// serialqueue_set_clock_est rows reach the shim (trdispatch reads the estimate back) and the sink's set_clock_est (SinkQueue does not forward them).
// `digest` may be null (the replay then keeps a private one for on_case_done). The tape's first line is the header.
ReplayResult replay_tape(std::istream& tape, RecordingSink& sink, Digest* digest, const ReplayOptions& opt);

}  // namespace ph::kc
