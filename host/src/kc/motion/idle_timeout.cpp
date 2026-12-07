// SPDX-License-Identifier: GPL-3.0-only
// IdleTimeout (contract 6.2, N.7): extras/idle_timeout.py:8-43, 106-116. See idle_timeout_impl.h.
#include "idle_timeout_impl.h"
#include "motion_shell.h"
#include <ph/kc/events.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/units/gcode_macro.h>
#include <memory>
#include <string>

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
    printer_.gcode().register_command("SET_IDLE_TIMEOUT", lbl::IdleTimeoutCmdSETIDLETIMEOUT, motion_shell_handler(lbl::IdleTimeoutCmdSETIDLETIMEOUT, 3), false,
                                      std::string(kSetIdleTimeoutHelp));
}

// K/extras/idle_timeout.py:39-43
void IdleTimeout::handle_ready() {
    toolhead_ = printer_.lookup_as<ToolHead>("toolhead");
    timeout_timer_ = printer_.register_timer(lbl::IdleTimeoutTimeoutHandler, motion_shell_timer(lbl::IdleTimeoutTimeoutHandler, 3));
    printer_.register_event_handler("toolhead:sync_print_time", lbl::IdleTimeoutHandleSyncPrintTime, motion_shell_event(lbl::IdleTimeoutHandleSyncPrintTime, 3));
}

// K/extras/idle_timeout.py:115-116
ModulePtr idle_timeout_load_config(Printer&, Config& config) { return std::make_shared<IdleTimeout>(config); }

}  // namespace ph::kc
