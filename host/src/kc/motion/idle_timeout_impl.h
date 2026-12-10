// SPDX-License-Identifier: GPL-3.0-only
// IdleTimeout (contract 6.2, N.7): extras/idle_timeout.py:18-43, 57-105. The constructor and handle_ready run in the config phase and are real; the
// toolhead:sync_print_time handler and get_status are real (plan 3, MD.4); the timer body (timeout_handler, check_idle_timeout) is real up to the mutex
// test (MD.5; the mutex test, the Ready transition and transition_idle_state are MD.9's); the command body is still a shell (D2). Private to
// host/src/kc/motion; tests reach it through this header.
#pragma once
#include <memory>
#include <string>
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/reactor.h>
#include <ph/kc/units/toolhead.h>

namespace ph::kc {

class IdleTimeout : public Module {
public:
    static constexpr const char* kLabel = "IdleTimeout";
    static constexpr double kPinMinTime = 0.100;     // PIN_MIN_TIME (idle_timeout.py:15)
    static constexpr double kReadyTimeout = .500;    // READY_TIMEOUT (idle_timeout.py:16)
    // the klippy:ready handler first, then timeout, the gcode_macro load and the template, then SET_IDLE_TIMEOUT (idle_timeout.py:18-34)
    explicit IdleTimeout(Config& config);
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    StatusVal get_status(double eventtime) override;
    // klippy:ready (idle_timeout.py:39-43): the toolhead, the timer (wake NEVER), the handler of toolhead:sync_print_time
    void handle_ready();
    // toolhead:sync_print_time (idle_timeout.py:96-105). The Python parameter names are kept: they are the event's values[0], values[1], values[2], so
    // `print_time` is the toolhead's ESTIMATE and `est_print_time` the toolhead's real print time (toolhead.py:335 sends (curtime, est_print_time,
    // print_time); contract 4.10, F1 5.5).
    void handle_sync_print_time(double curtime, double print_time, double est_print_time);
    // the timer callback (idle_timeout.py:73-95), registered by handle_ready under the owner label IdleTimeout.timeout_handler
    double timeout_handler(double eventtime);
    // the Ready branch of the timer (idle_timeout.py:57-72)
    double check_idle_timeout(double eventtime);
    const std::string& idle_gcode() const { return idle_gcode_; }   // the text of the template (Python keeps the compiled template)
    const std::string& state() const { return state_; }
    double last_print_start_systime() const { return last_print_start_systime_; }
    double idle_timeout() const { return idle_timeout_; }
    const TimerPtr& timeout_timer() const { return timeout_timer_; }

private:
    Printer& printer_;
    double idle_timeout_;
    std::string idle_gcode_;
    std::string state_ = "Idle";
    double last_print_start_systime_ = 0.;
    std::shared_ptr<ToolHead> toolhead_;
    TimerPtr timeout_timer_;
};

// the table row's load_config (K/extras/idle_timeout.py:115-116)
ModulePtr idle_timeout_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
