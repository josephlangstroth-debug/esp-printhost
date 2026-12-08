// SPDX-License-Identifier: GPL-3.0-only
// VirtualPoller: the poll step of the reactor against a virtual clock and a scripted Feed (rules "VTB" 1-3 of the contract).
#include <ph/kc/poller.h>
#include <ph/kc/feed.h>
#include <atomic>
#include <cmath>
#include <map>
#include <stdexcept>

namespace ph::kc {

Poller::~Poller() = default;

struct VirtualPoller::Impl {
    VirtualClock& clock;
    Feed* feed;
    FdId feed_fd;
    bool round_ms = false;
    bool limited = false;
    double limit = 0.0;
    std::map<FdId, std::pair<bool, bool>> regs;     // fd -> (in, out)
    std::atomic<bool> woken{false};
    Impl(VirtualClock& c, Feed* f, FdId fd) : clock(c), feed(f), feed_fd(fd) {}
    // the feed descriptor's registration: 0 = not registered, 1 = registered without the in flag, 2 = registered for reading
    int feed_registration() const {
        auto it = regs.find(feed_fd);
        return it == regs.end() ? 0 : it->second.first ? 2 : 1;
    }
    // reports the feed fd at time t as poll(2) would: readable data only with the in flag, the hang-up once the end of input is reached (unread data
    // or not) whatever the flags
    void report_feed(double t, std::vector<PollEvent>& out) const {
        int reg = feed_registration();
        if (!feed || reg == 0) return;
        bool in = reg == 2 && feed->readable(t);
        bool hup = feed->eof_reached(t);
        if (in || hup) out.push_back(PollEvent{feed_fd, in, false, hup});
    }
    // moves the clock to t, or throws before it moves when t lies above the limit
    void advance(double t) {
        if (limited && t > limit) throw std::runtime_error("virtual time limit");
        clock.advance_to(t);
    }
};

VirtualPoller::VirtualPoller(VirtualClock& clock, Feed* feed, FdId feed_fd) : impl_(new Impl(clock, feed, feed_fd)) {}
VirtualPoller::~VirtualPoller() = default;

void VirtualPoller::set_feed_rounding_ms(bool on) { impl_->round_ms = on; }
void VirtualPoller::set_limit(double max_virtual) { impl_->limited = true; impl_->limit = max_virtual; }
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
    s.report_feed(now, out);
    if (out.size() != before) return;
    // rule 2
    if (timeout_ms <= 0) return;
    // rule 3
    double end = now + timeout_ms / 1000.0;
    double a = s.feed ? s.feed->next_arrival(now) : kNever;
    if (now < a && a <= end) {
        s.advance(s.round_ms ? now + std::ceil((a - now) * 1000.) / 1000.0 : a);
        s.report_feed(s.clock.monotonic(), out);
        return;
    }
    s.advance(end);
}

}  // namespace ph::kc
