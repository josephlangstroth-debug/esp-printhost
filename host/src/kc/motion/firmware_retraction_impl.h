// SPDX-License-Identifier: GPL-3.0-only
// FirmwareRetraction (contract 6.2, N.11): K/extras/firmware_retraction.py:7-74. The constructor runs in the config phase; get_status and the four command
// bodies (SET_RETRACTION, GET_RETRACTION, G10, G11) run after the cut (MD.10). Private to host/src/kc/motion; tests reach it through this header, so every
// accessor a test names is public here.
#pragma once
#include "ph/gcode_rt/command.h"
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/status.h>

namespace ph::kc {

class FirmwareRetraction : public Module {
public:
    static constexpr const char* kLabel = "FirmwareRetraction";
    // :8-24 in order: the four reads, then SET_RETRACTION, GET_RETRACTION, G10 and G11
    explicit FirmwareRetraction(Config& config);
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    // :26-32: four Floats in this order
    StatusVal get_status(double eventtime) override;

    double retract_length() const { return retract_length_; }
    double retract_speed() const { return retract_speed_; }
    double unretract_extra_length() const { return unretract_extra_length_; }
    double unretract_speed() const { return unretract_speed_; }
    double unretract_length() const { return unretract_length_; }
    bool is_retracted() const { return is_retracted_; }

    void cmd_SET_RETRACTION(ph::gc::GCodeCommand& gcmd);   // :34-45
    void cmd_GET_RETRACTION(ph::gc::GCodeCommand& gcmd);   // :47-51
    void cmd_G10(ph::gc::GCodeCommand& gcmd);              // :53-61
    void cmd_G11(ph::gc::GCodeCommand& gcmd);              // :63-71

private:
    Printer& printer_;
    double retract_length_ = 0.;
    double retract_speed_ = 0.;
    double unretract_extra_length_ = 0.;
    double unretract_speed_ = 0.;
    double unretract_length_ = 0.;
    bool is_retracted_ = false;
};

// the table row's load_config (K/extras/firmware_retraction.py:73-74)
ModulePtr firmware_retraction_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
