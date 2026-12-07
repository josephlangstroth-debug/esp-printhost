// SPDX-License-Identifier: GPL-3.0-only
// FirmwareRetraction (contract 6.2, N.11): K/extras/firmware_retraction.py:7-74. The constructor runs in the config phase and is real; the four command bodies run
// after the cut and are shells (D2). Private to host/src/kc/motion; tests reach it through this header, so every accessor a test names is public here.
#pragma once
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>

namespace ph::kc {

class FirmwareRetraction : public Module {
public:
    static constexpr const char* kLabel = "FirmwareRetraction";
    // :8-24 in order: the four reads, then SET_RETRACTION, GET_RETRACTION, G10 and G11
    explicit FirmwareRetraction(Config& config);
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }

    double retract_length() const { return retract_length_; }
    double retract_speed() const { return retract_speed_; }
    double unretract_extra_length() const { return unretract_extra_length_; }
    double unretract_speed() const { return unretract_speed_; }
    double unretract_length() const { return unretract_length_; }
    bool is_retracted() const { return is_retracted_; }

private:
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
