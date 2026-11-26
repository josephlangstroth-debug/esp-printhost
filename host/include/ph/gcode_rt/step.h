// SPDX-License-Identifier: GPL-3.0-only
// What a command handler returns to the script runner: done, wait for something, or run a child script
// (the one thing Klipper's blocking handlers do through the reactor: toolhead waits, run_script_from_command).
#pragma once
#include "ph/gcode_rt/command.h"

#include <functional>
#include <string>
#include <utility>

namespace ph::gc {

struct Wait {
    enum Kind { None, MovesIdle, Homing, Heater, TempRange, ProbeRun, IdleThenMotorsOff, Throttle, Until };
    Kind kind = None;
    int heater = 0;
    double a = 0, b = 0;
};

struct FrameOpts {
    bool catch_errors = false;
    // runs with the message when catch_errors stopped an error
    std::function<void(const std::string& error)> on_caught;
    // runs when the child frame is popped normally or unwound
    std::function<void()> on_pop;
};

struct Step {
    enum class Kind { Done, Wait, PushScript };
    Kind kind = Kind::Done;
    Wait wait;
    std::string script;
    FrameOpts opts;

    static Step done() { return Step{}; }
    static Step wait_for(Wait w) {
        Step s;
        s.kind = Kind::Wait;
        s.wait = w;
        return s;
    }
    static Step push(std::string script, FrameOpts o = {}) {
        Step s;
        s.kind = Kind::PushScript;
        s.script = std::move(script);
        s.opts = std::move(o);
        return s;
    }
};

// Handlers capture what they need, as Klipper's bound methods do; there is no context parameter.
using Handler = std::function<Step(GCodeCommand&)>;

}  // namespace ph::gc
