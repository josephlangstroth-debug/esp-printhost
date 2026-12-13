// SPDX-License-Identifier: GPL-3.0-only
// PrinterMcuError (K/extras/error_mcu.py:61-68; F2c 3.14).
#include "error_mcu.h"
#include "shell.h"
#include <ph/kc/labels_misc.h>
#include <ph/kc/printer.h>
#include <memory>
#include <utility>

namespace ph::kc {

PrinterMcuError::PrinterMcuError(Printer& printer) {
    printer.register_event_handler("klippy:notify_mcu_shutdown", lbl::PrinterMCUErrorHandleNotifyMcuShutdown,
                                   shell_event("PrinterMCUError._handle_notify_mcu_shutdown", 4));
    printer.register_event_handler("klippy:notify_mcu_error", lbl::PrinterMCUErrorHandleNotifyMcuError,
                                   shell_event("PrinterMCUError._handle_notify_mcu_error", 4));
}

void PrinterMcuError::add_clarify(const std::string& msg, std::function<void()> callback) {
    clarify_callbacks_[msg].push_back(std::move(callback));
}

ModulePtr make_error_mcu(Printer& printer, Config&) {
    return std::make_shared<PrinterMcuError>(printer);
}

}  // namespace ph::kc
