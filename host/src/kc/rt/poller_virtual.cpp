// SPDX-License-Identifier: GPL-3.0-only
// VirtualPoller: the poll step of the reactor against a virtual clock and a scripted Feed (rules "VTB" 1-3 of the contract).
#include <ph/kc/poller.h>
#include <ph/kc/feed.h>
#include <atomic>
#include <cmath>
#include <map>

namespace ph::kc {

Poller::~Poller() = default;

struct VirtualPoller::Impl {
    VirtualClock& clock;
    Feed* feed;
    FdId feed_fd;
    bool round_ms = false;
    std::map<FdId, std::pair<bool, bool>> regs;     // fd -> (in, out)
    std::atomic<bool> woken{false};
    Impl(VirtualClock& c, Feed* f, FdId fd) : clock(c), feed(f), feed_fd(fd) {}
    bool feed_registered_in() const {
        auto it = regs.find(feed_fd);
        return it != regs.end() && it->second.first;
    }
};

VirtualPoller::VirtualPoller(VirtualClock& clock, Feed* feed, FdId feed_fd) : impl_(new Impl(clock, feed, feed_fd)) {}
VirtualPoller::~VirtualPoller() = default;

void VirtualPoller::set_feed_rounding_ms(bool on) { impl_->round_ms = on; }
void VirtualPoller::add(FdId fd, bool in, bool out) { impl_->regs[fd] = {in, out}; }
void VirtualPoller::modify(FdId fd, bool in, bool out) { impl_->regs[fd] = {in, out}; }
void VirtualPoller::remove(FdId fd) { impl_->regs.erase(fd); }
void VirtualPoller::wake() { impl_->woken.store(true); }

void VirtualPoller::wait(int timeout_ms, std::vector<PollEvent>& out) {
    Impl& s = *impl_;
    double now = s.clock.monotonic();
    // rule 1: a pending wake or a readable registered feed fd is reported with no time passing
    size_t before = out.size();
    if (s.woken.exchange(false)) out.push_back(PollEvent{kAsyncFd, true, false, false});
    if (s.feed && s.feed_registered_in() && s.feed->readable(now))
        out.push_back(PollEvent{s.feed_fd, s.feed->readable(now), false, s.feed->at_eof(now)});
    if (out.size() != before) return;
    // rule 2
    if (timeout_ms <= 0) return;
    // rule 3
    double end = now + timeout_ms / 1000.0;
    double a = s.feed ? s.feed->next_arrival(now) : kNever;
    if (now < a && a <= end) {
        s.clock.advance_to(s.round_ms ? now + std::ceil((a - now) * 1000.) / 1000.0 : a);
        double t = s.clock.monotonic();
        if (s.feed_registered_in()) out.push_back(PollEvent{s.feed_fd, s.feed->readable(t), false, s.feed->at_eof(t)});
        return;
    }
    s.clock.advance_to(end);
}

}  // namespace ph::kc
