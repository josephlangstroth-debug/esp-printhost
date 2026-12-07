// SPDX-License-Identifier: GPL-3.0-only
// GCodeRuntime: the part of GCodeDispatch that is not the parser, the tables or the runner: console output,
// the connect/ready/shutdown life cycle and cmd_default (gcode.py:236-253, 272-305).
#pragma once
#include "ph/gcode_rt/host.h"
#include "ph/gcode_rt/registry.h"
#include "ph/gcode_rt/runner.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace ph::gc {

// The reactor timers of the delayed_gcode sections, on a virtual clock that the caller drives: a timer is started by
// start_due(limit) or fire(), never by itself, and only while the script runner is idle (a timer cannot interrupt a
// running job, Decision 7). A started timer is `running` until the Finished it was given is called, which also
// carries its next wake time (reactor.py: the value the callback returns).
class TimerList {
public:
    using Finished = std::function<void(double next_wake)>;
    using Start = std::function<void(double eventtime, Finished finished)>;
    explicit TimerList(std::function<bool()> runner_busy) : runner_busy_(std::move(runner_busy)) {}

    // register_timer: returns the handle (0, 1, ... in registration order)
    int add(const std::string& name, Start start, double waketime);
    // update_timer
    void update(int handle, double waketime);
    double waketime(int handle) const;
    // the handle of the timer registered under `name`, -1 when there is none
    int find(const std::string& name) const;
    // The wake time of the timer that start_due(limit) would start (earliest idle timer with waketime <= limit and not
    // kNever, ties by registration order); the driver sets its clock to it before the start.
    std::optional<double> next_due(double limit) const;
    // Starts that timer with eventtime == its waketime when the runner is idle and no timer is running. False when
    // nothing was started.
    bool start_due(double limit);
    // Starts timer `handle` now with `eventtime` whatever its wake time is (reactor timers can be called by hand).
    // False when the handle is unknown or the timer is running.
    bool fire(int handle, double eventtime);
    bool any_running() const;

private:
    struct Timer {
        std::string name;
        Start start;
        double waketime = kNever;
        bool running = false;
    };
    void begin(int handle, double eventtime);

    std::function<bool()> runner_busy_;
    std::vector<Timer> timers_;
};

class GCodeRuntime {
public:
    explicit GCodeRuntime(RuntimeHost& host, Observer* obs = nullptr);
    GCodeRuntime(const GCodeRuntime&) = delete;
    GCodeRuntime& operator=(const GCodeRuntime&) = delete;

    CommandRegistry& registry() { return registry_; }
    ScriptRunner& runner() { return runner_; }
    TimerList& timers() { return timers_; }
    RuntimeHost& host() { return host_; }
    Observer* observer() { return obs_; }

    // klippy:connect and klippy:ready handlers, run in registration order
    void on_connect(std::function<void()> fn) { connect_handlers_.push_back(std::move(fn)); }
    void on_ready(std::function<void()> fn) { ready_handlers_.push_back(std::move(fn)); }
    // Moves the registered handlers out (in registration order) and leaves the list empty, so a caller that loads one section at a time can make
    // what that section registered the body of its own event handler.
    std::vector<std::function<void()>> take_connect_handlers();
    std::vector<std::function<void()>> take_ready_handlers();
    void connect();
    // klippy:ready: the ready table becomes active, "// Klipper state: Ready", then the ready handlers
    void set_ready();
    // invoke_shutdown (klippy.py:203-216); idempotent. Only a printer that was ready swaps to the base table and
    // echoes "// Klipper state: Shutdown" (gcode.py:175-181).
    void shutdown(const std::string& msg);
    bool is_ready() const { return ready_; }
    bool is_shutdown() const { return shutdown_; }

    void respond_raw(const std::string& text) { host_.respond_raw(text); }
    // gcode.py:236-241: strip, split on newline, "// " before every stripped line
    void respond_info(const std::string& msg, bool log = true);
    // gcode.py:242-250: a multi-line message goes out as an info block first, then "!! <first line>"
    void respond_error(const std::string& msg);

    // gcode.py:272-305. May throw CommandError (not ready, bad S or similar); returns the Step of a
    // re-dispatched handler, else Step::done().
    Step cmd_default(GCodeCommand& gcmd);

private:
    // gcode.py:108-113: M110, M112, M115, RESTART, FIRMWARE_RESTART, ECHO, STATUS, HELP (all when_not_ready)
    void register_builtins();

    RuntimeHost& host_;
    Observer* obs_;
    CommandRegistry registry_;
    ScriptRunner runner_;
    TimerList timers_;
    std::vector<std::function<void()>> connect_handlers_, ready_handlers_;
    bool ready_ = false, shutdown_ = false;
    std::string shutdown_msg_;
};

}  // namespace ph::gc
