// SPDX-License-Identifier: GPL-3.0-only
// LookAheadQueue, the plan 3 members (contract 4.17, mva): toolhead.py:122-124, 183-191. NotPortedError stubs of T0.7; mva writes the bodies. The plan 2
// members (the constructor, set_flush_time, get_last, flush) stay in toolhead.cpp. See toolhead_impl.h.
#include "toolhead_impl.h"
#include "move.h"
#include <ph/kc/errors.h>
#include <memory>

namespace ph::kc {

// K/toolhead.py:122-124
void LookAheadQueue::reset() { throw NotPortedError("LookAheadQueue.reset", 3); }

// K/toolhead.py:183-191
void LookAheadQueue::add_move(std::unique_ptr<Move, MoveDelete>) { throw NotPortedError("LookAheadQueue.add_move", 3); }

// `not self.lookahead.queue` (toolhead.py:567)
bool LookAheadQueue::empty() const { return queue_.empty(); }

}  // namespace ph::kc
