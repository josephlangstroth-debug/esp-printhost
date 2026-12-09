// SPDX-License-Identifier: GPL-3.0-only
// Move (contract 4.17, mva): toolhead.py:14-111. NotPortedError stubs of T0.7; mva writes the bodies. See move.h.
#include "move.h"
#include "toolhead_impl.h"
#include <ph/kc/errors.h>
#include <vector>

namespace ph::kc {

// K/toolhead.py:15-50
Move::Move(ToolHeadImpl& th, const std::vector<double>&, const std::vector<double>&, double) : toolhead(th) { throw NotPortedError("Move.__init__", 3); }

// K/toolhead.py:51-58
void Move::limit_speed(double, double) { throw NotPortedError("Move.limit_speed", 3); }

// K/toolhead.py:59-60
void Move::limit_next_junction_speed(double) { throw NotPortedError("Move.limit_next_junction_speed", 3); }

// K/toolhead.py:61-64
CommandError Move::move_error(const char*) const { throw NotPortedError("Move.move_error", 3); }

// K/toolhead.py:65-96
void Move::calc_junction(const Move&) { throw NotPortedError("Move.calc_junction", 3); }

// K/toolhead.py:97-111
void Move::set_junction(double, double, double) { throw NotPortedError("Move.set_junction", 3); }

}  // namespace ph::kc
