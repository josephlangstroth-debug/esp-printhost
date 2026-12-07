// SPDX-License-Identifier: GPL-3.0-only
// PrinterMotionReport (contract 4.17, N.4): extras/motion_report.py:133-151. The constructor and register_stepper run in the config phase and are real (the
// per-stepper mux endpoints go to WebHooks, recorded only: D18); the connect handler (the toolhead and extruder trapq endpoints, N.10) and _shutdown run after
// the cut and are shells (D2). Private to host/src/kc/motion; tests reach it through this header.
#pragma once
#include <map>
#include <string>
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/stepper.h>

namespace ph::kc {

class PrinterMotionReport : public Module {
public:
    static constexpr const char* kLabel = "PrinterMotionReport";
    // the two event handlers, klippy:connect then klippy:shutdown (motion_report.py:147-148)
    explicit PrinterMotionReport(Printer& printer);
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    // motion_report.py:149-151: DumpStepper registers the mux endpoint motion_report/dump_stepper (key "name", value the stepper's name) through WebHooks
    void register_stepper(Config& config, McuStepper& mcu_stepper);

private:
    void connect();   // motion_report.py:152-199: a shell until N.10 (plan 3)
    Printer& printer_;
    std::map<std::string, McuStepper*> steppers_;
};

// the table row's load_config (K/extras/motion_report.py:232-233)
ModulePtr motion_report_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
