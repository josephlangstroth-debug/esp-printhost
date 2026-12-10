// SPDX-License-Identifier: GPL-3.0-only
// PrinterMotionReport (contract 4.17, N.4, N.10, 7.1): extras/motion_report.py:105-117, 133-168, 203-230. See motion_report_impl.h.
#include "motion_report_impl.h"
#include "extruder_impl.h"
#include "motion_shell.h"
#include "toolhead_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/pynum.h>
#include <ph/kc/units/toolhead.h>
#include <ph/kc/units/webhooks.h>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

// K/extras/motion_report.py:133-148 (the constructor; :139 looks gcode up for its Coord type, which writes no row and needs nothing here)
PrinterMotionReport::PrinterMotionReport(Printer& printer) : printer_(printer) {
    // get_status information
    last_status_ = StatusVal::dict();
    last_status_.set("live_position", StatusVal::coord(0., 0., 0., 0.));
    last_status_.set("live_velocity", StatusVal::real(0.));
    last_status_.set("live_extruder_velocity", StatusVal::real(0.));
    last_status_.set("steppers", StatusVal::list());
    last_status_.set("trapq", StatusVal::list());
    // Register handlers
    printer_.register_event_handler("klippy:connect", lbl::PrinterMotionReportConnect, [this](const EventArgs&) { connect(); });
    printer_.register_event_handler("klippy:shutdown", lbl::PrinterMotionReportShutdown, motion_shell_event(lbl::PrinterMotionReportShutdown, 4));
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
    StatusVal steppers = StatusVal::list();
    for (const std::string& name : last_steppers_) steppers.push(StatusVal::str(name));
    StatusVal trapq = StatusVal::list();
    for (const std::string& name : last_trapq_) trapq.push(StatusVal::str(name));
    last_status_.set("steppers", std::move(steppers));   // an existing key keeps its place, as the Python dict assignment does
    last_status_.set("trapq", std::move(trapq));
}

namespace {

// K/extras/motion_report.py:105-117 (DumpTrapQ.get_trapq_position): false when trapq_extract_old finds no move (Python's (None, None)); else pos holds the
// three axis positions and velocity the speed at print_time
bool trapq_position(chelper::Trapq& trapq, double print_time, double pos[3], double& velocity) {
    chelper::PullMove data[1];
    const int count = trapq.extract_old(data, 1, 0., print_time);
    if (!count) return false;
    const chelper::PullMove& move = data[0];
    const double move_time = pynum::py_max(0., pynum::py_min(move.move_t, print_time - move.print_time));
    const double dist = (move.start_v + .5 * move.accel * move_time) * move_time;
    pos[0] = move.start_x + move.x_r * dist;
    pos[1] = move.start_y + move.y_r * dist;
    pos[2] = move.start_z + move.z_r * dist;
    velocity = move.start_v + move.accel * move_time;
    return true;
}

}  // namespace

// K/extras/motion_report.py:203-230
StatusVal PrinterMotionReport::get_status(double eventtime) {
    if (eventtime < next_status_time_ || trapqs_.empty()) return last_status_;
    next_status_time_ = eventtime + kStatusRefreshTime;
    double xyzpos[3] = {0., 0., 0.};
    double epos = 0.;
    double xyzvelocity = 0., evelocity = 0.;
    // Calculate current requested toolhead position
    std::shared_ptr<McuModel> mcu = printer_.lookup_as<McuModel>("mcu");
    const double print_time = mcu->estimated_print_time(eventtime);
    double pos[3];
    double velocity = 0.;
    if (trapq_position(*trapqs_.at("toolhead"), print_time, pos, velocity)) {
        for (int i = 0; i < 3; i++) xyzpos[i] = pos[i];
        xyzvelocity = velocity;
    }
    // Calculate requested position of currently active extruder
    std::shared_ptr<ToolHead> toolhead = printer_.lookup_as<ToolHead>("toolhead");
    auto ehandler = trapqs_.find(toolhead->get_extruder_name());
    if (ehandler != trapqs_.end()) {
        if (trapq_position(*ehandler->second, print_time, pos, velocity)) {
            epos = pos[0];
            evelocity = velocity;
        }
    }
    // Report status (Python copies the dict before it assigns; the copy returned here by value keeps an earlier result unchanged as well)
    last_status_.set("live_position", StatusVal::coord(xyzpos[0], xyzpos[1], xyzpos[2], epos));
    last_status_.set("live_velocity", StatusVal::real(xyzvelocity));
    last_status_.set("live_extruder_velocity", StatusVal::real(evelocity));
    return last_status_;
}

// K/extras/motion_report.py:232-233
ModulePtr motion_report_load_config(Printer& printer, Config&) { return std::make_shared<PrinterMotionReport>(printer); }

}  // namespace ph::kc
