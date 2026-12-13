// SPDX-License-Identifier: GPL-3.0-only
// RealPoller: waits on a lock and a signal until the timeout or a wake(). std::chrono appears only for the length of the wait; no clock is
// read here (contract amendment 46). Descriptors are remembered and never reported in plan 1; the ESP build uses a queue with a timeout.
#include <ph/kc/poller.h>
#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>

namespace ph::kc {

struct RealPoller::Impl {
    std::mutex m;
    std::condition_variable cv;
    bool woken = false;
    std::map<FdId, std::pair<bool, bool>> regs;
};

RealPoller::RealPoller() : impl_(new Impl) {}
RealPoller::~RealPoller() = default;

void RealPoller::add(FdId fd, bool in, bool out) { std::lock_guard<std::mutex> lk(impl_->m); impl_->regs[fd] = {in, out}; }
void RealPoller::modify(FdId fd, bool in, bool out) { std::lock_guard<std::mutex> lk(impl_->m); impl_->regs[fd] = {in, out}; }
void RealPoller::remove(FdId fd) { std::lock_guard<std::mutex> lk(impl_->m); impl_->regs.erase(fd); }

void RealPoller::wake() {
    { std::lock_guard<std::mutex> lk(impl_->m); impl_->woken = true; }
    impl_->cv.notify_all();
}

void RealPoller::wait(int timeout_ms, std::vector<PollEvent>& out) {
    Impl& s = *impl_;
    std::unique_lock<std::mutex> lk(s.m);
    if (!s.woken && timeout_ms > 0) s.cv.wait_for(lk, std::chrono::milliseconds(timeout_ms), [&] { return s.woken; });
    if (s.woken) {
        s.woken = false;
        out.push_back(PollEvent{kAsyncFd, true, false, false});
    }
}

}  // namespace ph::kc
