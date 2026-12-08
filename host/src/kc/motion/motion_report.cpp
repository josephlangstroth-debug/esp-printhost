// SPDX-License-Identifier: GPL-3.0-only
// PrinterMotionReport (contract 4.17, N.4, N.10): extras/motion_report.py:133-168. See motion_report_impl.h.
#include "motion_report_impl.h"
#include "extruder_impl.h"
#include "motion_shell.h"
#include "toolhead_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/units/webhooks.h>
#include <memory>
#include <string>

namespace ph::kc {

// K/extras/motion_report.py:133-148 (the constructor)
PrinterMotionReport::PrinterMotionReport(Printer& printer) : printer_(printer) {
    printer_.register_event_handler("klippy:connect", lbl::PrinterMotionReportConnect, [this](const EventArgs&) { connect(); });
    printer_.register_event_handler("klippy:shutdown", lbl::PrinterMotionReportShutdown, motion_shell_event(lbl::PrinterMotionReportShutdown, 3));
}

// K/extras/motion_report.py:149-151 and :19-20 (DumpStepper.__init__, BatchBulkHelper.add_mux_endpoint at bulk_sensor.py:97-100)
void PrinterMotionReport::register_stepper(Config&, McuStepper& mcu_stepper) {
    std::shared_ptr<WebHooks> webhooks = printer_.lookup_as<WebHooks>("webhooks");
    webhooks->register_mux_endpoint("motion_report/dump_stepper", "name", mcu_stepper.get_name(), motion_empty_endpoint());
    steppers_[mcu_stepper.get_name()] = &mcu_stepper;
}

// K/extras/motion_report.py:152-168 (DumpTrapQ.__init__ registers the mux endpoint motion_report/dump_trapq, :67-77)
void PrinterMotionReport::connect() {
    // lookup toolhead trapq
    std::shared_ptr<ToolHeadImpl> toolhead = printer_.lookup_as<ToolHeadImpl>("toolhead");
    std::shared_ptr<WebHooks> webhooks = printer_.lookup_as<WebHooks>("webhooks");
    trapqs_["toolhead"] = toolhead->get_trapq();
    webhooks->register_mux_endpoint("motion_report/dump_trapq", "name", std::string("toolhead"), motion_empty_endpoint());
    // lookup extruder trapqs
    for (int i = 0; i < 99; i++) {
        const std::string ename = i == 0 ? std::string("extruder") : "extruder" + std::to_string(i);
        ModulePtr obj = printer_.lookup_object(ename, nullptr);
        if (!obj) break;
        std::shared_ptr<PrinterExtruder> extruder = std::dynamic_pointer_cast<PrinterExtruder>(obj);
        if (!extruder) throw KcError("PrinterMotionReport: the object '" + ename + "' is not an extruder");
        trapqs_[ename] = extruder->get_trapq();
        webhooks->register_mux_endpoint("motion_report/dump_trapq", "name", ename, motion_empty_endpoint());
    }
    // populate 'trapq' and 'steppers' in the get_status result
    last_steppers_.clear();
    for (const auto& s : steppers_) last_steppers_.push_back(s.first);   // a std::map is sorted: Python's sorted() of the keys
    last_trapq_.clear();
    for (const auto& t : trapqs_) last_trapq_.push_back(t.first);
}

// K/extras/motion_report.py:232-233
ModulePtr motion_report_load_config(Printer& printer, Config&) { return std::make_shared<PrinterMotionReport>(printer); }

}  // namespace ph::kc
