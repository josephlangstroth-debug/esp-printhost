// SPDX-License-Identifier: GPL-3.0-only
// IdleTimeout (contract 6.2, N.7): extras/idle_timeout.py:8-116. See idle_timeout_impl.h.
#include "idle_timeout_impl.h"
#include "ph/gcode_rt/step.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/pynum.h>
#include <ph/kc/status.h>
#include <ph/kc/units/gcode_macro.h>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <variant>

namespace ph::kc {

namespace {

// K/extras/idle_timeout.py:8-13, Klipper's own text
constexpr const char* kDefaultIdleGcode = "\n{% if 'heaters' in printer %}\n   TURN_OFF_HEATERS\n{% endif %}\nM84\n";
constexpr const char* kSetIdleTimeoutHelp = "Set the idle timeout in seconds";   // :106

}  // namespace

// K/extras/idle_timeout.py:19-37
IdleTimeout::IdleTimeout(Config& config) : printer_(config.get_printer()) {
    printer_.register_event_handler("klippy:ready", lbl::IdleTimeoutHandleReady, [this](const EventArgs&) { handle_ready(); });
    idle_timeout_ = as_real(config.getfloat("timeout", Dflt(PyVal::real(600.)), {}, {}, PyNum::real(0.)));
    std::shared_ptr<PrinterGCodeMacro> gcode_macro = printer_.load_as<PrinterGCodeMacro>(config, "gcode_macro", lbl::IdleTimeoutInit);
    idle_gcode_ = gcode_macro->load_template(config, "gcode", std::string(kDefaultIdleGcode));
    printer_.gcode().register_command("SET_IDLE_TIMEOUT", lbl::IdleTimeoutCmdSETIDLETIMEOUT,
                                      [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
                                          cmd_SET_IDLE_TIMEOUT(gcmd);
                                          return ph::gc::Step::done();
                                      },
                                      false, std::string(kSetIdleTimeoutHelp));
}

// K/extras/idle_timeout.py:39-43
void IdleTimeout::handle_ready() {
    toolhead_ = printer_.lookup_as<ToolHead>("toolhead");
    timeout_timer_ = printer_.register_timer(lbl::IdleTimeoutTimeoutHandler, [this](double t) { return timeout_handler(t); });
    printer_.register_event_handler("toolhead:sync_print_time", lbl::IdleTimeoutHandleSyncPrintTime, [this](const EventArgs& a) {
        handle_sync_print_time(std::get<double>(a.values.at(0)), std::get<double>(a.values.at(1)), std::get<double>(a.values.at(2)));
    });
}

// K/extras/idle_timeout.py:96-105, with the Python parameter names (see idle_timeout_impl.h): the printing value is the toolhead's print_time plus PIN_MIN_TIME
void IdleTimeout::handle_sync_print_time(double curtime, double print_time, double est_print_time) {
    if (state_ == "Printing") return;
    // Transition to "printing" state
    state_ = "Printing";
    last_print_start_systime_ = curtime;
    const double check_time = kReadyTimeout + print_time - est_print_time;
    printer_.update_timer(timeout_timer_, curtime + check_time);
    EventArgs args;
    args.values = {Value(est_print_time + kPinMinTime)};
    printer_.send_event("idle_timeout:printing", args);
}

// K/extras/idle_timeout.py:44-56: the state is written first; rendering and running the idle template (and the bare except that sets Ready and returns
// eventtime + 1.) belong to plan 4's template engine (Changes 39). No plan 3 scenario reaches it: estimated_print_time is constant 0.0 (F2 0.13).
double IdleTimeout::transition_idle_state(double) {
    state_ = "Printing";
    throw NotPortedError("IdleTimeout.transition_idle_state", 4);
}

// K/extras/idle_timeout.py:57-72
double IdleTimeout::check_idle_timeout(double eventtime) {
    // Make sure toolhead class isn't busy
    const ToolHead::BusyInfo busy = toolhead_->check_busy(eventtime);
    const double idle_time = busy.est_print_time - busy.print_time;
    if (!busy.lookahead_empty || idle_time < 1.) {
        // Toolhead is busy
        return eventtime + idle_timeout_;
    }
    if (idle_time < idle_timeout_) {
        // Wait for idle timeout
        return eventtime + idle_timeout_ - idle_time;
    }
    if (printer_.gcode().get_mutex().test()) {
        // Gcode class busy
        return eventtime + 1.;
    }
    // Idle timeout has elapsed
    return transition_idle_state(eventtime);
}

// K/extras/idle_timeout.py:73-95
double IdleTimeout::timeout_handler(double eventtime) {
    if (printer_.is_shutdown()) return kNever;
    if (state_ == "Ready") return check_idle_timeout(eventtime);
    // Check if need to transition to "ready" state
    const ToolHead::BusyInfo busy = toolhead_->check_busy(eventtime);
    const double buffer_time = pynum::py_min(2., busy.print_time - busy.est_print_time);
    if (!busy.lookahead_empty) {
        // Toolhead is busy
        return eventtime + kReadyTimeout + pynum::py_max(0., buffer_time);
    }
    if (buffer_time > -kReadyTimeout) {
        // Wait for ready timeout
        return eventtime + kReadyTimeout + buffer_time;
    }
    if (printer_.gcode().get_mutex().test()) {
        // Gcode class busy
        return eventtime + kReadyTimeout;
    }
    // Transition to "ready" state
    state_ = "Ready";
    EventArgs args;
    args.values = {Value(busy.est_print_time + kPinMinTime)};
    printer_.send_event("idle_timeout:ready", args);
    return eventtime + idle_timeout_;
}

// K/extras/idle_timeout.py:107-113: TIMEOUT above 0. (default the current value), the %.2f text, and a new wake only in the Ready state
void IdleTimeout::cmd_SET_IDLE_TIMEOUT(ph::gc::GCodeCommand& gcmd) {
    const double timeout = gcmd.get_float_or("TIMEOUT", idle_timeout_, {}, {}, 0.);
    idle_timeout_ = timeout;
    char buf[400];   // the longest %.2f of a double (309 integer digits) fits
    // CPython's %.2f prints every NaN as "nan"; C prints a sign-bit NaN ("-nan" passes above=0.) as "-nan", so the sign bit of a NaN is cleared first
    std::snprintf(buf, sizeof buf, "idle_timeout: Timeout set to %.2f s", std::isnan(timeout) ? std::fabs(timeout) : timeout);
    gcmd.respond_info(buf);
    if (state_ == "Ready") {
        const double checktime = printer_.reactor().monotonic() + timeout;
        printer_.update_timer(timeout_timer_, checktime);
    }
}

// K/extras/idle_timeout.py:34-38: {'state': Str, 'printing_time': Float}
StatusVal IdleTimeout::get_status(double eventtime) {
    double printing_time = 0.;
    if (state_ == "Printing") printing_time = eventtime - last_print_start_systime_;
    StatusVal status = StatusVal::dict();
    status.set("state", StatusVal::str(state_));
    status.set("printing_time", StatusVal::real(printing_time));
    return status;
}

// K/extras/idle_timeout.py:115-116
ModulePtr idle_timeout_load_config(Printer&, Config& config) { return std::make_shared<IdleTimeout>(config); }

}  // namespace ph::kc
