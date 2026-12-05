// SPDX-License-Identifier: GPL-3.0-only
// Time source of the Klipper-shaped core (stage 2). The reactor asks a Clock for the time and tells it how much work cost; the clock decides
// what that means. A VirtualClock is a number the tests and the reference comparison move by hand; a RealClock reads the host's steady clock
// (the ESP clock in stage 4). Contract section 3.3 (docs/superpowers/plans/2026-12-02-stage2-plan1-contract.md).
#pragma once

namespace ph::kc {

// kNow: "run at the next pass". kNever: the sentinel waketime of a timer that is not armed (Klipper's reactor.NEVER, 9999999999999999.).
// Defined here because feed.h needs kNever before the reactor exists; reactor.h includes this header.
constexpr double kNow = 0.0, kNever = 9999999999999999.0;
static_assert(kNever == 1e16, "kNever must be exactly 1e16, the double nearest 9999999999999999.");

class Clock {
public:
    virtual ~Clock();
    virtual double monotonic() = 0;            // seconds, never decreasing
    virtual void advance(double seconds) = 0;  // charge elapsed work; a clock that follows real time ignores it
};

// Starts at t0. advance() is a double addition (now = now + s), never a multiplication by 0.001, so a trace stays byte-identical to the Python one.
class VirtualClock : public Clock {
public:
    explicit VirtualClock(double t0 = 0.0);
    double monotonic() override;
    void advance(double s) override;
    void advance_to(double t);                 // now = max(now, t): time never goes back
private:
    double now_;
};

// The host's steady clock in seconds (clock_real.cpp is the only user of it); advance() does nothing.
class RealClock : public Clock {
public:
    RealClock();
    double monotonic() override;
    void advance(double) override;
};

}  // namespace ph::kc
