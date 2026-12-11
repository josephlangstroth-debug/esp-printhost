// SPDX-License-Identifier: GPL-3.0-only
// LookAheadQueue, the plan 3 members (contract 4.17, Changes 27, mva): toolhead.py:122-124, 131-191: reset, the planning pass plan(lazy), flush and
// add_move. The plan 2 members (the constructor, set_flush_time, get_last) stay in toolhead.cpp. See toolhead_impl.h.
#include "toolhead_impl.h"
#include "move.h"
#include <ph/kc/pynum.h>
#include <algorithm>
#include <cstddef>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

namespace ph::kc {

using pynum::py_min;

// K/toolhead.py:122-124
void LookAheadQueue::reset() {
    queue_.clear();
    junction_flush_ = LOOKAHEAD_FLUSH_TIME;
}

// K/toolhead.py:131-173: the backward pass of flush up to the flush count (the caller processes and removes queue_[:count])
std::size_t LookAheadQueue::plan(bool lazy) {
    junction_flush_ = LOOKAHEAD_FLUSH_TIME;
    bool update_flush_count = lazy;
    std::size_t flush_count = queue_.size();
    // Traverse queue from last to first move and determine maximum junction speed assuming the robot comes to a complete stop after the last move.
    std::vector<std::tuple<Move*, double, double>> delayed;
    double next_end_v2 = 0., next_smoothed_v2 = 0., peak_cruise_v2 = 0.;
    for (std::size_t i = flush_count; i-- > 0;) {
        Move& move = *queue_[i];
        double reachable_start_v2 = next_end_v2 + move.delta_v2;
        double start_v2 = py_min(move.max_start_v2, reachable_start_v2);
        double reachable_smoothed_v2 = next_smoothed_v2 + move.smooth_delta_v2;
        double smoothed_v2 = py_min(move.max_smoothed_v2, reachable_smoothed_v2);
        if (smoothed_v2 < reachable_smoothed_v2) {
            // It's possible for this move to accelerate
            if (smoothed_v2 + move.smooth_delta_v2 > next_smoothed_v2 || !delayed.empty()) {
                // This move can decelerate or this is a full accel move after a full decel move
                if (update_flush_count && peak_cruise_v2 != 0.) {
                    flush_count = i;
                    update_flush_count = false;
                }
                peak_cruise_v2 = py_min(move.max_cruise_v2, (smoothed_v2 + reachable_smoothed_v2) * .5);
                if (!delayed.empty()) {
                    // Propagate peak_cruise_v2 to any delayed moves
                    if (!update_flush_count && i < flush_count) {
                        double mc_v2 = peak_cruise_v2;
                        for (std::size_t k = delayed.size(); k-- > 0;) {   // reversed(delayed)
                            auto& [m, ms_v2, me_v2] = delayed[k];
                            mc_v2 = py_min(mc_v2, ms_v2);
                            m->set_junction(py_min(ms_v2, mc_v2), mc_v2, py_min(me_v2, mc_v2));
                        }
                    }
                    delayed.clear();
                }
            }
            if (!update_flush_count && i < flush_count) {
                double cruise_v2 = py_min(py_min((start_v2 + reachable_start_v2) * .5, move.max_cruise_v2), peak_cruise_v2);
                move.set_junction(py_min(start_v2, cruise_v2), cruise_v2, py_min(next_end_v2, cruise_v2));
            }
        } else {
            // Delay calculating this move until peak_cruise_v2 is known
            delayed.emplace_back(&move, start_v2, next_end_v2);
        }
        next_end_v2 = start_v2;
        next_smoothed_v2 = smoothed_v2;
    }
    if (update_flush_count || flush_count == 0) return 0;
    return flush_count;
}

// K/toolhead.py:131-182: the planning pass, then _process_moves of queue[:flush_count] and its removal; an exception of _process_moves leaves the queue as it is
// (the Python `del` is never reached)
void LookAheadQueue::flush(bool lazy) {
    const std::size_t flush_count = plan(lazy);
    if (flush_count == 0) return;
    // Generate step times for all moves ready to be flushed
    std::vector<Move*> moves;
    moves.reserve(flush_count);
    for (std::size_t i = 0; i < flush_count; i++) moves.push_back(queue_[i].get());
    toolhead_.process_moves(moves);
    // Remove processed moves from the queue (del queue[:flush_count]: a slice past the end removes what is there)
    queue_.erase(queue_.begin(), queue_.begin() + static_cast<std::ptrdiff_t>(std::min(flush_count, queue_.size())));
}

// K/toolhead.py:183-191
void LookAheadQueue::add_move(std::unique_ptr<Move, MoveDelete> move) {
    queue_.push_back(std::move(move));
    if (queue_.size() == 1) return;
    Move& last = *queue_.back();
    last.calc_junction(*queue_[queue_.size() - 2]);
    junction_flush_ -= last.min_move_t;
    if (junction_flush_ <= 0.) {
        // Enough moves have been queued to reach the target flush time.
        flush(true);
    }
}

// `not self.lookahead.queue` (toolhead.py:567)
bool LookAheadQueue::empty() const { return queue_.empty(); }

}  // namespace ph::kc
