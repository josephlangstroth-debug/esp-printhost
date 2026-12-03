// SPDX-License-Identifier: GPL-3.0-only
// Reactor, Completion and (from Task P2.6) Mutex: a literal port of Klipper's klippy/reactor.py (SelectReactor methods 94-308 and the
// PollReactor loop 335-358). Python greenlets become ph::kc::Fiber, the reactor's own switch_to calls the only ones in the core.
#include <ph/kc/reactor.h>
#include <algorithm>
#include <cmath>

namespace ph::kc {

struct FdHandle {
    FdId fd = -1;
    std::function<void(double)> read_cb, write_cb;
};

namespace {

// Removes the first entry of `w` equal to `f` when it goes out of scope, also when a kill unwinds the waiting fiber.
struct WaiterGuard {
    std::vector<Fiber*>& w;
    Fiber* f;
    ~WaiterGuard() {
        auto it = std::find(w.begin(), w.end(), f);
        if (it != w.end()) w.erase(it);
    }
};

}  // namespace

// ---- Completion (reactor.py:18-38) ----

Completion::Completion(Reactor& r) : r_(r) {}

bool Completion::test() const { return done_; }

void Completion::complete(Value result) {
    result_ = std::move(result);
    done_ = true;
    for (Fiber* w : waiting_)
        if (w->timer) r_.update_timer(w->timer, kNow);
}

Value Completion::wait(double waketime, Value waketime_result) {
    if (!done_) {
        Fiber* me = Fiber::current();
        waiting_.push_back(me);
        {
            WaiterGuard guard{waiting_, me};
            r_.pause(waketime);
        }
        if (!done_) return waketime_result;
    }
    return result_;
}

// ---- Reactor ----

Reactor::Reactor(Clock& clock, Poller& poller, Fiber::Options fopt)
    : clock_(clock), poller_(poller), fopt_(fopt), timers_(std::make_shared<std::vector<TimerPtr>>()) {}

Reactor::~Reactor() { finalize(); }

double Reactor::monotonic() { return clock_.monotonic(); }

TimerPtr Reactor::register_timer(TimerFn fn, double waketime) {
    auto t = std::make_shared<Timer>();
    t->callback = std::move(fn);
    t->waketime = waketime;
    auto timers = std::make_shared<std::vector<TimerPtr>>(*timers_);
    timers->push_back(t);
    timers_ = std::move(timers);
    next_timer_ = std::min(next_timer_, waketime);
    return t;
}

void Reactor::unregister_timer(const TimerPtr& t) {
    t->waketime = kNever;
    auto timers = std::make_shared<std::vector<TimerPtr>>(*timers_);
    auto it = std::find(timers->begin(), timers->end(), t);
    if (it == timers->end()) throw std::logic_error("unregister_timer: timer is not registered");
    timers->erase(it);
    timers_ = std::move(timers);
}

void Reactor::update_timer(const TimerPtr& t, double waketime) {
    t->waketime = waketime;
    next_timer_ = std::min(next_timer_, waketime);
}

double Reactor::check_timers(double eventtime, bool busy) {
    if (eventtime < next_timer_) {
        if (busy) return 0.;
        return std::min(1., std::max(.001, next_timer_ - eventtime));
    }
    next_timer_ = kNever;
    Fiber* g_dispatch = g_dispatch_;
    std::shared_ptr<const std::vector<TimerPtr>> timers = timers_;      // the snapshot this pass iterates
    for (const TimerPtr& t : *timers) {
        double waketime = t->waketime;
        if (eventtime >= waketime) {
            t->waketime = kNever;
            t->waketime = waketime = t->callback(eventtime);
            if (g_dispatch != g_dispatch_) {
                next_timer_ = std::min(next_timer_, waketime);
                end_fiber(g_dispatch);
                return 0.;
            }
        }
        next_timer_ = std::min(next_timer_, waketime);
    }
    return 0.;
}

std::shared_ptr<Completion> Reactor::completion() { return std::make_shared<Completion>(*this); }

// ReactorCallback (reactor.py:40-48): the timer slot is taken at registration; the callback runs once, then the timer is unregistered.
std::shared_ptr<Completion> Reactor::register_callback(CallbackFn fn, double waketime) {
    auto comp = completion();
    auto t = register_timer(nullptr, waketime);
    std::weak_ptr<Timer> wt = t;                      // a strong reference would make the timer own itself
    t->callback = [this, wt, fn = std::move(fn), comp](double eventtime) {
        unregister_timer(wt.lock());
        Value res = fn(eventtime);
        comp->complete(std::move(res));
        return kNever;
    };
    return comp;
}

double Reactor::sys_pause(double waketime) {
    double delay = waketime - monotonic();
    if (delay > 0.) clock_.advance(delay);
    return monotonic();
}

Fiber* Reactor::new_fiber() {
    if (all_fibers_.size() >= cap_) throw FiberCapExceeded();
    all_fibers_.push_back(Fiber::create([this] { dispatch_loop(); }, fopt_));
    return all_fibers_.back().get();
}

double Reactor::pause(double waketime) {
    Fiber* g = Fiber::current();
    if (g != g_dispatch_) {
        if (g_dispatch_ == nullptr) return sys_pause(waketime);
        // switch to check_timers (through the return of g.timer's callback)
        return g_dispatch_->switch_to(waketime);
    }
    // pausing the dispatch fiber: another fiber takes over the dispatching
    Fiber* g_next;
    if (!free_.empty()) {
        g_next = free_.back();
        free_.pop_back();
    } else {
        g_next = new_fiber();
    }
    g_next->set_parent(g->parent());
    g->timer = register_timer([g](double ev) { return g->switch_to(ev); }, waketime);
    next_timer_ = kNow;
    // switch to dispatch_loop (through end_fiber or directly)
    return g_next->switch_to(0.0);     // the fiber is reactivated from g.timer's callback (through check_timers) and gets that pass's event time
}

void Reactor::end_fiber(Fiber* g_old) {
    free_.push_back(g_old);
    unregister_timer(g_old->timer);
    g_old->timer.reset();
    // switch to check_timers (through the return of g_old.timer's callback)
    g_dispatch_->switch_to(kNever);
    // reactivated from pause(): back to the main dispatch loop
    g_dispatch_ = g_old;
}

void Reactor::dispatch_loop() {
    Fiber* g_dispatch = Fiber::current();
    g_dispatch_ = g_dispatch;
    bool busy = true;
    double eventtime = monotonic();
    std::vector<PollEvent> res;
    while (process_) {
        double timeout = check_timers(eventtime, busy);
        busy = false;
        res.clear();
        poller_.wait(static_cast<int>(std::ceil(timeout * 1000.)), res);
        eventtime = monotonic();
        for (const PollEvent& ev : res) {
            busy = true;
            if (ev.in || ev.hup) {
                auto it = fds_.find(ev.fd);
                FdHandlePtr h = it == fds_.end() ? nullptr : it->second;
                if (h && h->read_cb) {
                    h->read_cb(eventtime);
                    if (g_dispatch != g_dispatch_) {
                        end_fiber(g_dispatch);
                        eventtime = monotonic();
                        break;
                    }
                }
            }
            if (ev.out) {
                auto it = fds_.find(ev.fd);
                FdHandlePtr h = it == fds_.end() ? nullptr : it->second;
                if (h && h->write_cb) {
                    h->write_cb(eventtime);
                    if (g_dispatch != g_dispatch_) {
                        end_fiber(g_dispatch);
                        eventtime = monotonic();
                        break;
                    }
                }
            }
        }
    }
    g_dispatch_ = nullptr;
}

void Reactor::run() {
    process_ = true;
    Fiber* g_next = new_fiber();
    g_next->switch_to(0.0);
}

void Reactor::end() { process_ = false; }

void Reactor::finalize() {
    g_dispatch_ = nullptr;
    free_.clear();
    for (auto& f : all_fibers_) {
        try {
            f->kill();
        } catch (...) {
        }
    }
    all_fibers_.clear();
}

size_t Reactor::timer_count() const { return timers_->size(); }
double Reactor::next_timer() const { return next_timer_; }
size_t Reactor::free_fiber_count() const { return free_.size(); }
size_t Reactor::fiber_count() const { return all_fibers_.size(); }

void Reactor::for_each_timer(const std::function<void(const TimerPtr&, bool is_pause_timer)>& f) const {
    for (const TimerPtr& t : *timers_) {
        bool is_pause = false;
        for (const auto& g : all_fibers_)
            if (g->timer == t) { is_pause = true; break; }
        f(t, is_pause);
    }
}

void Reactor::set_fiber_cap(size_t cap) { cap_ = cap; }

}  // namespace ph::kc
