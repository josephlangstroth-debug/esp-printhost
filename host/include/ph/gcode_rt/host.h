// SPDX-License-Identifier: GPL-3.0-only
// The two interfaces the command runtime talks to: RuntimeHost (what the machine provides: wait answers, console
// output, the clock, state text) and Observer (tracing for tests: events the Python oracle records).
#pragma once
#include "ph/gcode_rt/step.h"

#include <kjinja/kjinja.h>

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ph::gc {

enum class WaitState { Pending, Done, Failed };

struct JobResult {
    bool ok = true;
    std::string error;
};
using JobDone = std::function<void(const JobResult&)>;

// The reactor's NEVER (reactor.py): a timer with this wake time is not armed.
constexpr double kNever = 9999999999999999.0;

class RuntimeHost {
public:
    virtual ~RuntimeHost() = default;
    // Polled by the runner every tick while a command waits. Failed fills *err with the CommandError text.
    virtual WaitState wait_done(const Wait& w, double now, std::string* err) = 0;
    virtual void cancel_wait(const Wait&) {}
    virtual void respond_raw(const std::string& text) = 0;
    virtual double now() = 0;
    // printer.get_state_message()[0]: the text a command gets while the printer is not ready
    virtual std::string state_message(bool shutdown, const std::string& reason) = 0;
    virtual std::string software_version() { return ""; }
    virtual void request_restart(const std::string& /*kind*/) {}
    // `method` is the object the template passed, as webhooks.call_remote_method gets it (usually a string)
    virtual void remote_method(const jinja::value& /*method*/,
                               const std::vector<std::pair<std::string, jinja::value>>& /*kwargs*/) {}
};

class Observer {
public:
    virtual ~Observer() = default;
    virtual void send_event(const std::string& /*name*/) {}
    virtual void shutdown(const std::string& /*msg*/) {}
    virtual void mutex(bool /*acquire*/) {}
    virtual void macro(const std::string& /*alias*/, bool /*enter*/) {}
    virtual void vars_changed(const std::string& /*section*/,
                              const std::vector<std::pair<std::string, std::string>>& /*changed*/) {}
    // `error` is set when the timer's script failed, even when the message is empty (the reactor callback raised).
    virtual void timer(const std::string& /*op*/, const std::string& /*section*/, double /*at_or_never*/,
                       const std::optional<std::string>& /*error*/) {}
    // A script that the runtime itself submitted (a delayed_gcode timer's run_script) is done. Console jobs and the
    // test driver's own jobs report through their JobDone.
    virtual void job(const std::string& /*kind*/, bool /*ok*/, const std::string& /*error*/) {}
};

}  // namespace ph::gc
