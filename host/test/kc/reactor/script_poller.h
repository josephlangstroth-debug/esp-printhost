// SPDX-License-Identifier: GPL-3.0-only
// ScriptPoller: the poll step of the G3 trace interpreter (port of FakePoll in host/tools/kc_g3/g3_trace.py). Every wait() logs "POLL #n ms=<ms>",
// runs the injections scripted for poll n, moves the virtual clock by the timeout unless an injection ran, and reports the async wake and the
// scripted descriptors that are still registered. Member API internal to the interpreter (trace_runner.cpp).
#pragma once
#include <ph/kc/clock.h>
#include <ph/kc/poller.h>
#include <ph/kc/reactor.h>
#include <atomic>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace ph::kc::trace {

class ScriptPoller : public Poller {
public:
    using Emit = std::function<void(const std::string&)>;
    ScriptPoller(VirtualClock& clock, Emit emit);
    void bind(Reactor& r) { reactor_ = &r; }                    // end() is called on it when maxpoll is reached
    void set_maxpoll(int n) { maxpoll_ = n; }
    void inject(int poll_no, std::function<void()> fn);         // runs during poll number poll_no, in registration order
    void ready(FdId fd) { pending_.push_back(fd); }             // scripted data arrival: reported once, by the next poll, if fd is still registered
    void add(FdId fd, bool in, bool out) override;
    void modify(FdId fd, bool in, bool out) override;
    void remove(FdId fd) override;
    void wait(int timeout_ms, std::vector<PollEvent>& out) override;
    void wake() override { woken_.store(true); }
private:
    VirtualClock& clock_;
    Emit emit_;
    Reactor* reactor_ = nullptr;
    int maxpoll_ = 10000;
    int n_ = 0;
    std::map<int, std::vector<std::function<void()>>> injections_;
    std::vector<FdId> pending_;
    std::set<FdId> regs_;
    std::atomic<bool> woken_{false};
};

}  // namespace ph::kc::trace
