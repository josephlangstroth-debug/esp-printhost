// SPDX-License-Identifier: GPL-3.0-only
// PrinterMotionReport (contract 4.17, N.4): extras/motion_report.py:133-151. See motion_report_impl.h.
#include "motion_report_impl.h"
#include "motion_shell.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/units/webhooks.h>
#include <memory>

namespace ph::kc {

// K/extras/motion_report.py:133-148 (the constructor)
PrinterMotionReport::PrinterMotionReport(Printer& printer) : printer_(printer) {
    printer_.register_event_handler("klippy:connect", lbl::PrinterMotionReportConnect, motion_shell_event(lbl::PrinterMotionReportConnect, 3));
    printer_.register_event_handler("klippy:shutdown", lbl::PrinterMotionReportShutdown, motion_shell_event(lbl::PrinterMotionReportShutdown, 3));
}

// K/extras/motion_report.py:149-151 and :19-20 (DumpStepper.__init__, BatchBulkHelper.add_mux_endpoint at bulk_sensor.py:97-100)
void PrinterMotionReport::register_stepper(Config&, McuStepper& mcu_stepper) {
    std::shared_ptr<WebHooks> webhooks = printer_.lookup_as<WebHooks>("webhooks");
    webhooks->register_mux_endpoint("motion_report/dump_stepper", "name", mcu_stepper.get_name(), motion_empty_endpoint());
    steppers_[mcu_stepper.get_name()] = &mcu_stepper;
}

void PrinterMotionReport::connect() { throw NotPortedError(lbl::PrinterMotionReportConnect, 3); }

// K/extras/motion_report.py:232-233
ModulePtr motion_report_load_config(Printer& printer, Config&) { return std::make_shared<PrinterMotionReport>(printer); }

}  // namespace ph::kc
