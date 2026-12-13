// SPDX-License-Identifier: GPL-3.0-only
// ScriptPoller (see script_poller.h).
#include "script_poller.h"

namespace ph::kc::trace {

ScriptPoller::ScriptPoller(VirtualClock& clock, Emit emit) : clock_(clock), emit_(std::move(emit)) {}

void ScriptPoller::inject(int poll_no, std::function<void()> fn) { injections_[poll_no].push_back(std::move(fn)); }
void ScriptPoller::add(FdId fd, bool, bool) { regs_.insert(fd); }
void ScriptPoller::modify(FdId, bool, bool) {}
void ScriptPoller::remove(FdId fd) { regs_.erase(fd); }

void ScriptPoller::wait(int timeout_ms, std::vector<PollEvent>& out) {
    n_++;
    emit_("POLL #" + std::to_string(n_) + " ms=" + std::to_string(timeout_ms));
    bool injected = false;
    auto it = injections_.find(n_);
    if (it != injections_.end()) {
        std::vector<std::function<void()>> fns = std::move(it->second);
        injections_.erase(it);
        for (auto& fn : fns) {
            fn();
            injected = true;                        // an injection ends the sleep at once: no time advance in this poll
        }
    }
    if (n_ >= maxpoll_) {
        emit_("LIMIT maxpoll");
        if (reactor_) reactor_->end();
    }
    if (!injected) clock_.advance(timeout_ms / 1000.);      // VTB rule (a): idle advances by the millisecond-rounded timeout
    if (woken_.exchange(false)) out.push_back(PollEvent{kAsyncFd, true, false, false});
    for (FdId fd : pending_)                        // scripted data arrival; a closed fd is never reported
        if (regs_.count(fd)) out.push_back(PollEvent{fd, true, false, false});
    pending_.clear();
}

}  // namespace ph::kc::trace
