// SPDX-License-Identifier: GPL-3.0-only
// PrinterMotionReport (contract 4.17, N.4, N.10, 7.1): extras/motion_report.py:133-168, 203-230. The constructor, register_stepper and the klippy:connect handler
// run in the config phase and are real (the per-stepper and per-trapq mux endpoints go to WebHooks, recorded only: D18); get_status is real (MD.7); _shutdown runs
// after the cut and is a shell naming plan 4 (D2, D10). Private to host/src/kc/motion; tests reach it through this header.
#pragma once
#include <map>
#include <string>
#include <vector>
#include <ph/kc/chelper.h>
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/status.h>
#include <ph/kc/units/stepper.h>

namespace ph::kc {

class PrinterMotionReport : public Module {
public:
    static constexpr const char* kLabel = "PrinterMotionReport";
    static constexpr double kStatusRefreshTime = 0.250;   // STATUS_REFRESH_TIME (motion_report.py:130)
    // the two event handlers, klippy:connect then klippy:shutdown (motion_report.py:147-148); last_status is the dict of :140-144
    explicit PrinterMotionReport(Printer& printer);
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    // motion_report.py:203-230: the stored dict while eventtime < next_status_time or before connect (no trapq); otherwise next_status_time = eventtime + 0.250
    // and the toolhead position and velocity at mcu.estimated_print_time(eventtime) (0.0 in file mode) from the toolhead trapq's history, then the same for
    // the trapq of the active extruder (toolhead.get_extruder_name()). Keys in this order: live_position (a Coord), live_velocity, live_extruder_velocity,
    // steppers, trapq.
    StatusVal get_status(double eventtime) override;
    // motion_report.py:149-151: DumpStepper registers the mux endpoint motion_report/dump_stepper (key "name", value the stepper's name) through WebHooks
    void register_stepper(Config& config, McuStepper& mcu_stepper);
    // motion_report.py:152-168: the toolhead's trapq and then the trapq of extruder, extruder1, ... (each one a mux endpoint motion_report/dump_trapq), then the sorted
    // name lists of the status. The klippy:connect handler calls it; a second call is the WebHooks duplicate error.
    void connect();
    const std::vector<std::string>& steppers_sorted() const { return last_steppers_; }   // last_status["steppers"]: empty until connect, then the sorted stepper names
    const std::vector<std::string>& trapq_names() const { return last_trapq_; }          // last_status["trapq"]: empty until connect, then the sorted trapq names

private:
    Printer& printer_;
    std::map<std::string, McuStepper*> steppers_;
    std::map<std::string, chelper::Trapq*> trapqs_;
    std::vector<std::string> last_steppers_;
    std::vector<std::string> last_trapq_;
    double next_status_time_ = 0.;   // motion_report.py:138
    StatusVal last_status_;          // motion_report.py:140-144 (the constructor), then the last computed dict
};

// the table row's load_config (K/extras/motion_report.py:232-233)
ModulePtr motion_report_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
