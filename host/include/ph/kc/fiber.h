// SPDX-License-Identifier: GPL-3.0-only
// Cooperative fibers for the Klipper-shaped core: exactly one fiber runs at a time and control moves only through switch_to(), the way
// greenlets do in Klipper's reactor.py. The PC backend gives every fiber its own OS thread and passes a baton between them (fiber_thread.cpp);
// a FreeRTOS backend can follow later. Members are hidden behind FiberImpl so this header names no OS facility.
// Contract section 3.3 (docs/superpowers/plans/2026-12-02-stage2-plan1-contract.md).
//
// Threading and lifetime (rules the callers keep; nothing here checks them): there is one fiber world per process. current() is the baton
// holder of the whole process, not the calling OS thread's fiber, and no call checks which thread it came from: a second thread that calls
// switch_to, kill or any reactor primitive runs concurrently with the holder and corrupts the hand-off. A Fiber must outlive the fibers it
// created (set_parent walks the parent chain); when the target of a switch ends instead of switching back, switch_to returns a stale value
// that no caller uses; a Fiber that started and is not dead terminates the process when destroyed. A firmware backend creates its tasks from
// Options (stack size, memory, core), and a task creation can fail there, which the PC backend never shows.
#pragma once
#include <cstddef>
#include <functional>
#include <memory>

namespace ph::kc {

class Timer;                                         // defined in reactor.h
struct FiberImpl;                                    // the backend state of one fiber (fiber_thread.cpp)

// Thrown into a killed fiber's pending switch_to so its destructors run. Deliberately not a std::exception: a handler for
// std::exception inside a fiber must not be able to swallow the kill.
struct FiberKilled {};

class Fiber {
public:
    struct Options {
        size_t stack_bytes = 256 * 1024;
        const char* name = "fiber";
        void* stack_memory = nullptr;                // reserved for static creation on FreeRTOS
        int core = -1;                               // reserved for static creation on FreeRTOS
    };
    using Entry = std::function<void()>;

    // Not started until the first switch_to. The calling fiber becomes the parent. Two overloads rather than a default argument,
    // because a nested class with default member initializers cannot be a default argument inside its enclosing class (CWG 1397).
    static std::unique_ptr<Fiber> create(Entry entry);
    static std::unique_ptr<Fiber> create(Entry entry, Options opt);   // the stack size is applied when the backing thread is made

    // The fiber that holds the baton. The thread that first asks is adopted as the root fiber.
    static Fiber* current();

    // Run this fiber and hand it `value`; returns the value carried by the next switch back into the caller. The first switch into a
    // new fiber starts its Entry and the value is dropped. Only the baton holder may call it. A dead fiber throws std::logic_error.
    double switch_to(double value);

    Fiber* parent() const;
    void set_parent(Fiber* p);
    bool started() const;
    bool dead() const;

    // Resume a started, live fiber with its kill flag set: its pending switch_to throws FiberKilled, destructors run, the fiber ends
    // quietly and the baton returns to the caller of kill(). Does nothing before the first switch or after death.
    void kill();

    std::shared_ptr<Timer> timer;                    // the g.timer slot of reactor.py:62

    ~Fiber();                                        // a fiber that started and is not dead terminates the process
    Fiber(const Fiber&) = delete;
    Fiber& operator=(const Fiber&) = delete;

private:
    Fiber(Entry entry, Options opt);
    std::unique_ptr<FiberImpl> impl_;
};

// An exception that escapes Entry is stored and rethrown from the parent's pending switch_to (greenlet semantics, K/klippy.py:176-188).

}  // namespace ph::kc
