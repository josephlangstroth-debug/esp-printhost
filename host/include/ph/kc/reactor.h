// SPDX-License-Identifier: GPL-3.0-only
// The reactor of the Klipper-shaped core: a port of Klipper's reactor.py (timers, pause, completions, mutexes, file descriptors, callbacks
// posted from other threads). The three blocking primitives of the core are Reactor::pause, Completion::wait and Mutex::lock; nothing
// else may block. Time comes from a Clock and events from a Poller, so a VirtualClock and VirtualPoller make a run deterministic.
// Contract section 3.3 (docs/superpowers/plans/2026-12-02-stage2-plan1-contract.md).
//
// Threading and lifetime (rules the callers keep; nothing here checks them):
//  - There is one fiber world per process. Fiber::current() is the baton holder of the whole process, not the calling OS thread's fiber, and no
//    call checks which thread it came from. Only register_async_callback, async_complete and Poller::wake may be called from another thread;
//    end() writes a plain bool and is not thread-safe (from another thread, post it through register_async_callback).
//  - ~Reactor runs finalize(), which unwinds every paused fiber and, once run() has registered the async drain, removes kAsyncFd from the
//    Poller: destroy the Reactor before its Poller, its Clock and everything its timers and fibers capture. Completion and Mutex hold a Reactor&
//    and raw Fiber* of their waiters and must not outlive it.
//  - Value (None, bool, int, real, str) cannot carry Klipper's tuple and dict results: the McuModel family of plan 2 needs an interface amendment.
//  - The write callback of register_fd is unreachable today: no Poller reports "out", while webhooks.py asks for it with set_fd_wake(h, False, True).
//  - Porting: FiberKilled is deliberately not a std::exception, so a ported bare "except:" written as catch (...) swallows the kill (klippy.py
//    run() has three of them); every catch (...) of ported code must rethrow FiberKilled.
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>
#include "clock.h"
#include "fiber.h"
#include "poller.h"

namespace ph::kc {

// kNow and kNever come from clock.h.
using Value = std::variant<std::monostate, bool, int64_t, double, std::string>;   // None, bool, int, real, str: the results callbacks return

class Timer {
public:
    std::function<double(double)> callback;      // gets the event time, returns the next wake time (kNever = not armed)
    double waketime;
};
using TimerPtr = std::shared_ptr<Timer>;

class Reactor;

// ReactorCompletion (reactor.py:18-38).
class Completion {
public:
    explicit Completion(Reactor& r);
    bool test() const;                                        // a flag of its own: None is a valid result
    // a second call overwrites the result; the waiters wake in the order of their pause-timer slots (the order of reactor.py's timer list), which is
    // the order of their wait() calls only until a fiber pauses again into the slot it already holds (trace t06_second_pause_keeps_slot)
    void complete(Value result);
    Value wait(double waketime = kNever, Value waketime_result = {});   // PRIMITIVE 2; waketime is absolute; no pause when already complete
private:
    Reactor& r_;
    bool done_ = false;
    Value result_;
    std::vector<Fiber*> waiting_;
};

// ReactorMutex (reactor.py:65-92): no owner, FIFO, next_pending hand-off, the lock stays held across a hand-off.
class Mutex {
public:
    explicit Mutex(Reactor& r, bool locked = false);
    bool test() const;
    void lock();                                              // PRIMITIVE 3
    void unlock();
    class Guard {
    public:
        explicit Guard(Mutex& m);
        ~Guard();
        Guard(const Guard&) = delete;
        Guard& operator=(const Guard&) = delete;
    private:
        Mutex& m_;
    };
private:
    Reactor& r_;
    bool locked_;
    bool next_pending_ = false;
    std::vector<Fiber*> queue_;
};

class Reactor {
public:
    using TimerFn = std::function<double(double eventtime)>;
    using CallbackFn = std::function<Value(double eventtime)>;
    using FdHandlePtr = std::shared_ptr<struct FdHandle>;

    Reactor(Clock& clock, Poller& poller, Fiber::Options fopt = {});
    ~Reactor();                                                      // calls finalize()
    Reactor(const Reactor&) = delete;
    Reactor& operator=(const Reactor&) = delete;

    double monotonic();
    TimerPtr register_timer(TimerFn fn, double waketime = kNever);   // copy-on-write timer vector; appends; next_timer = min(next_timer, waketime)
    void unregister_timer(const TimerPtr& t);                        // waketime = kNever first; throws std::logic_error if not registered
    void update_timer(const TimerPtr& t, double waketime);           // sets waketime, next_timer = min(...); legal on an unregistered timer
    std::shared_ptr<Completion> completion();
    std::shared_ptr<Completion> register_callback(CallbackFn fn, double waketime = kNow);   // ReactorCallback: its timer slot is fixed at registration
    void register_async_callback(CallbackFn fn, double waketime = kNow);                    // any thread; the slot is taken at drain time
    void async_complete(std::shared_ptr<Completion> c, Value result);                       // any thread
    std::shared_ptr<Mutex> mutex(bool is_locked = false);
    double pause(double waketime);                                   // PRIMITIVE 1; returns the event time of the pass that woke it
    FdHandlePtr register_fd(FdId fd, std::function<void(double)> read_cb, std::function<void(double)> write_cb = {});
    void unregister_fd(const FdHandlePtr& h);
    void set_fd_wake(const FdHandlePtr& h, bool readable, bool writeable);
    void run();  void end();  void finalize();                       // run() returns when the current dispatch fiber ends; end() only clears the process flag

    bool loop_running() const;                                       // true while a live dispatch fiber exists (Mutex::lock asks it before it queues)

    // debug accessors used by the G3 trace (STATE and ORDER lines)
    size_t timer_count() const;  double next_timer() const;  size_t free_fiber_count() const;  size_t fiber_count() const;
    void for_each_timer(const std::function<void(const TimerPtr&, bool is_pause_timer)>& f) const;
    // refuse to create a fiber while fiber_count() >= cap (default 64); fiber_count() counts every fiber of the list, which only shrinks at finalize
    void set_fiber_cap(size_t cap);

private:
    double check_timers(double eventtime, bool busy);     // _check_timers (reactor.py:136-163, gc_checking omitted)
    void dispatch_loop();                                 // PollReactor._dispatch_loop (reactor.py:335-358)
    void end_fiber(Fiber* g_old);                         // _end_greenlet (reactor.py:211-220)
    Fiber* new_fiber();                                   // a fresh dispatch fiber appended to all_fibers_; throws FiberCapExceeded at the cap
    double sys_pause(double waketime);                    // pause while no reactor loop is running (reactor.py:202-207)

    Clock& clock_;
    Poller& poller_;
    Fiber::Options fopt_;
    bool process_ = false;
    std::shared_ptr<const std::vector<TimerPtr>> timers_;
    double next_timer_ = kNever;
    Fiber* g_dispatch_ = nullptr;
    std::vector<Fiber*> free_;                            // parked dispatch fibers, last in first out
    std::vector<std::unique_ptr<Fiber>> all_fibers_;      // only grows until finalize
    size_t cap_ = 64;
    // used from Task P2.6 on
    std::map<FdId, FdHandlePtr> fds_;
    std::vector<std::pair<CallbackFn, double>> async_queue_;
    std::mutex async_mutex_;
    bool async_ready_ = false;                            // false until the first run() has registered the kAsyncFd drain; false again after finalize
};

struct FiberCapExceeded : std::runtime_error { using std::runtime_error::runtime_error; FiberCapExceeded() : std::runtime_error("fiber cap exceeded") {} };

}  // namespace ph::kc
