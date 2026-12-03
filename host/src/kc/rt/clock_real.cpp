// SPDX-License-Identifier: GPL-3.0-only
// RealClock: the only file of the core that reads the host's steady clock. (The ESP build reads its own timer here in stage 4.)
#include <ph/kc/clock.h>
#include <chrono>

namespace ph::kc {

RealClock::RealClock() = default;

double RealClock::monotonic() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void RealClock::advance(double) {}

}  // namespace ph::kc
