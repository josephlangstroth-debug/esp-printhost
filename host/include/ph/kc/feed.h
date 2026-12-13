// SPDX-License-Identifier: GPL-3.0-only
// Scripted input stream of a scenario: byte chunks that arrive at given times, then end-of-input. It behaves like the pipe the reference run
// feeds Klipper's G-code reader through. Time is whatever the caller passes in (virtual or real seconds); the Feed keeps no clock of its own.
// Contract section 3.3.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
#include "clock.h"

namespace ph::kc {

struct FeedChunk { double at; std::string bytes; };           // at = seconds after t0

class Feed {
public:
    // chunks must be in arrival order (a stable sort by time is applied anyway). An empty chunk is a zero-length arrival stop: it takes part in
    // next_arrival (the clock of a caller stops there) and is never readable and never read.
    // eof_at = seconds after t0 of end-of-input; kNever = the input never ends, so a caller whose scenario has no end time passes the last
    // chunk's at (0.0 without chunks), the rule of the reference run.
    Feed(double t0, std::vector<FeedChunk> chunks, double eof_at);
    bool readable(double now) const;                          // unread bytes exist whose chunk time <= t0 + at, or EOF reached
    bool at_eof(double now) const;                            // EOF time reached and no unread bytes have arrived
    bool eof_reached(double now) const;                       // EOF time reached, whether or not unread bytes remain: the hang-up a closed pipe reports beside its data
    size_t read(double now, uint8_t* buf, size_t cap);        // up to cap bytes of all arrived unread data, chunks concatenated like a pipe; 0 at EOF
    double next_arrival(double now) const;                    // earliest unread chunk time or EOF time that is > now (absolute), or kNever
private:
    struct Item { double at; std::string bytes; };            // at is absolute: t0 + chunk.at
    bool unread_arrived(double now) const;                    // the first non-empty unread chunk has arrived
    std::vector<Item> items_;
    size_t idx_ = 0;                                          // first chunk not yet consumed (an arrived empty chunk is consumed by read)
    size_t off_ = 0;                                          // bytes of items_[idx_] already read
    double eof_;                                              // absolute EOF time, kNever = none
};

}  // namespace ph::kc
