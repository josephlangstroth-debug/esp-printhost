// SPDX-License-Identifier: GPL-3.0-only
// Clock base class and the virtual clock. See include/ph/kc/clock.h.
#include <ph/kc/clock.h>
#include <algorithm>

namespace ph::kc {

Clock::~Clock() = default;

VirtualClock::VirtualClock(double t0) : now_(t0) {}
double VirtualClock::monotonic() { return now_; }
void VirtualClock::advance(double s) { now_ = now_ + s; }
void VirtualClock::advance_to(double t) { now_ = std::max(now_, t); }

}  // namespace ph::kc
