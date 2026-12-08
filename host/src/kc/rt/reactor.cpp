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

// ---- Mutex (ReactorMutex, reactor.py:65-92) ----

Mutex::Mutex(Reactor& r, bool locked) : r_(r), locked_(locked) {}

bool Mutex::test() const { return locked_; }

void Mutex::lock() {
    if (!locked_) {
        locked_ = true;
        return;
    }
    if (!r_.loop_running()) throw std::logic_error("Mutex::lock outside a loop");      // nothing could ever wake the waiter
    Fiber* me = Fiber::current();
    queue_.push_back(me);
    WaiterGuard guard{queue_, me};          // also drops the entry when finalize kills this fiber while it waits
    while (true) {
        r_.pause(kNever);
        if (next_pending_ && queue_.front() == me) {
            next_pending_ = false;
            queue_.erase(queue_.begin());
            return;
        }
    }
}

void Mutex::unlock() {
    if (queue_.empty()) {
        locked_ = false;
        return;
    }
    next_pending_ = true;                   // the lock stays held: the first waiter takes it over
    Fiber* w = queue_.front();
    if (w->timer) r_.update_timer(w->timer, kNow);
}

Mutex::Guard::Guard(Mutex& m) : m_(m) { m_.lock(); }
Mutex::Guard::~Guard() { m_.unlock(); }

std::shared_ptr<Mutex> Reactor::mutex(bool is_locked) { return std::make_shared<Mutex>(*this, is_locked); }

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

// ---- file descriptors (PollReactor, reactor.py:309-333) ----

Reactor::FdHandlePtr Reactor::register_fd(FdId fd, std::function<void(double)> read_cb, std::function<void(double)> write_cb) {
    auto h = std::make_shared<FdHandle>();
    h->fd = fd;
    h->read_cb = std::move(read_cb);
    h->write_cb = std::move(write_cb);
    fds_[fd] = h;
    poller_.add(fd, true, false);           // POLLIN | POLLHUP
    return h;
}

void Reactor::unregister_fd(const FdHandlePtr& h) {
    auto it = fds_.find(h->fd);
    if (it == fds_.end() || it->second != h) throw std::logic_error("unregister_fd: descriptor is not registered");   // a stale handle of a re-registered fd must not remove the new registration
    poller_.remove(h->fd);
    fds_.erase(it);
}

void Reactor::set_fd_wake(const FdHandlePtr& h, bool readable, bool writeable) { poller_.modify(h->fd, readable, writeable); }

// ---- callbacks from other threads (reactor.py:172-200) ----

// Queues one drain-time action and wakes the poller. Before the first run() nothing is queued and std::logic_error is thrown.
void Reactor::register_async_callback(CallbackFn fn, double waketime) {
    {
        std::lock_guard<std::mutex> lk(async_mutex_);
        if (!async_ready_) throw std::logic_error("register_async_callback before the first run()");
        async_queue_.emplace_back([this, fn = std::move(fn), waketime](double) {
            register_callback(fn, waketime);        // the timer slot is taken here, at drain time
            return Value{};
        }, 0.0);
    }
    poller_.wake();
}

void Reactor::async_complete(std::shared_ptr<Completion> c, Value result) {
    {
        std::lock_guard<std::mutex> lk(async_mutex_);
        if (!async_ready_) throw std::logic_error("async_complete before the first run()");
        async_queue_.emplace_back([c = std::move(c), result = std::move(result)](double) {
            c->complete(result);
            return Value{};
        }, 0.0);
    }
    poller_.wake();
}

double Reactor::sys_pause(double waketime) {
    if (waketime >= kNever) throw std::logic_error("pause(NEVER) outside a loop");     // Python: OverflowError from the clock advance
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
        if (g_dispatch_->dead()) return waketime;     // an exception ended run(): Python's switch into a dead greenlet returns the value at once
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
    if (!g_dispatch_) throw std::logic_error("end_fiber: no dispatch fiber");     // finalize() ran under it (Python: AttributeError on None)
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
    bool setup;
    {
        std::lock_guard<std::mutex> lk(async_mutex_);
        setup = !async_ready_;
        async_ready_ = true;                // from here on other threads may queue; the drain below is registered before they can wake it
    }
    if (setup) {
        // _setup_async_callbacks / _got_pipe_signal: the poller's wake is the pipe. One action is taken at a time, so one that throws leaves
        // the rest queued.
        register_fd(kAsyncFd, [this](double) {
            while (true) {
                CallbackFn fn;
                {
                    std::lock_guard<std::mutex> lk(async_mutex_);
                    if (async_queue_.empty()) return;
                    fn = std::move(async_queue_.front().first);
                    async_queue_.erase(async_queue_.begin());
                }
                fn(0.0);
            }
        });
    }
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
    free_.clear();                          // a fiber that swallowed the kill may have parked itself again while unwinding
    // A pause timer holds a raw pointer to its fiber, which is destroyed below: drop those timers so a later run() cannot fire one.
    {
        auto timers = std::make_shared<std::vector<TimerPtr>>(*timers_);
        timers->erase(std::remove_if(timers->begin(), timers->end(), [this](const TimerPtr& t) {
            for (const auto& f : all_fibers_)
                if (f->timer == t) return true;
            return false;
        }), timers->end());
        if (timers->size() != timers_->size()) timers_ = std::move(timers);
    }
    for (auto& f : all_fibers_) {
        if (f->timer) f->timer->waketime = kNever;
        f->timer.reset();
    }
    all_fibers_.clear();
    bool had_async;
    {
        std::lock_guard<std::mutex> lk(async_mutex_);
        had_async = async_ready_;
        async_ready_ = false;
    }
    if (had_async) {
        auto it = fds_.find(kAsyncFd);
        if (it != fds_.end()) {
            poller_.remove(kAsyncFd);
            fds_.erase(it);
        }
    }
}

bool Reactor::loop_running() const { return g_dispatch_ != nullptr && !g_dispatch_->dead(); }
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
