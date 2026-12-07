// SPDX-License-Identifier: GPL-3.0-only
// Event wait of the Klipper-shaped core's reactor: which descriptors are ready, and the one special wake-up the reactor uses for callbacks
// posted from other threads. VirtualPoller serves tests and the reference comparison and moves a VirtualClock itself; RealPoller waits on the
// host. Contract section 3.3 (docs/superpowers/plans/2026-12-02-stage2-plan1-contract.md), rules "VTB".
#pragma once
#include <memory>
#include <vector>
#include "clock.h"

namespace ph::kc {

class Feed;                                          // feed.h

using FdId = int;
constexpr FdId kAsyncFd = -2;                        // reserved: reported when wake() was called since the last wait
struct PollEvent { FdId fd; bool in; bool out; bool hup; };

class Poller {
public:
    virtual ~Poller();
    virtual void add(FdId fd, bool in, bool out) = 0;      // readers always get hang-up reports too, as with poll(2)
    virtual void modify(FdId fd, bool in, bool out) = 0;
    virtual void remove(FdId fd) = 0;
    virtual void wait(int timeout_ms, std::vector<PollEvent>& out) = 0;   // appends events; a zero timeout never moves a virtual clock, a longer one may
    virtual void wake() = 0;                               // callable from any thread; the next wait() reports kAsyncFd
};

// Time-free poller driven by a scripted Feed. The rules are those of the contract's "VTB" paragraph:
//  1. a pending wake, or a readable registered feed fd, is reported at once and no time passes;
//  2. otherwise a timeout of zero or less returns nothing;
//  3. otherwise the clock moves to the feed's next arrival if it falls inside the timeout, else by the whole timeout.
// Registrations behave like those of poll(2): a readable feed fd is reported (in set) only while it is registered for reading, and the
// hang-up at end-of-input is reported for a registered feed fd whatever its flags (in clear then); the clock still jumps to the arrival
// when the fd is not registered.
class VirtualPoller : public Poller {
public:
    VirtualPoller(VirtualClock& clock, Feed* feed, FdId feed_fd);
    ~VirtualPoller() override;
    void set_feed_rounding_ms(bool on);      // default false = the clock lands exactly on the arrival; true = now + ceil((a - now) * 1000.) / 1000.0
    void set_limit(double max_virtual);      // default: no limit. A wait whose clock target lies above max_virtual throws std::runtime_error("virtual time limit") before the clock moves; a target equal to it is allowed
    void add(FdId fd, bool in, bool out) override;
    void modify(FdId fd, bool in, bool out) override;
    void remove(FdId fd) override;
    void wait(int timeout_ms, std::vector<PollEvent>& out) override;
    void wake() override;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Waits on the host. Descriptors are remembered but none is reported in plan 1; only wake() and the timeout end a wait.
class RealPoller : public Poller {
public:
    RealPoller();
    ~RealPoller() override;
    void add(FdId fd, bool in, bool out) override;
    void modify(FdId fd, bool in, bool out) override;
    void remove(FdId fd) override;
    void wait(int timeout_ms, std::vector<PollEvent>& out) override;   // a wake that arrived before the call is not lost
    void wake() override;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace ph::kc
