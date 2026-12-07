// SPDX-License-Identifier: GPL-3.0-only
// IdleTimeout (contract 6.2, N.7): extras/idle_timeout.py:18-43. The constructor and handle_ready run in the config phase and are real; the timer callback, the
// sync_print_time handler and the command body run after the cut and are shells (D2). Private to host/src/kc/motion; tests reach it through this header.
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
    // the klippy:ready handler first, then timeout, the gcode_macro load and the template, then SET_IDLE_TIMEOUT (idle_timeout.py:18-34)
    explicit IdleTimeout(Config& config);
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    // klippy:ready (idle_timeout.py:39-43): the toolhead, the timer (wake NEVER), the handler of toolhead:sync_print_time
    void handle_ready();
    const std::string& idle_gcode() const { return idle_gcode_; }   // the text of the template (Python keeps the compiled template)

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
