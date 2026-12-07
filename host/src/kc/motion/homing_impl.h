// SPDX-License-Identifier: GPL-3.0-only
// PrinterHoming (contract 4.17, N.4): extras/homing.py:238-243. The constructor runs in the config phase and is real; G28 and the helper methods (manual_home,
// probing_move, cmd_G28) run after the cut and are shells (D2). Private to host/src/kc/motion; tests reach it through this header.
#pragma once
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>

namespace ph::kc {

class PrinterHoming : public Module {
public:
    static constexpr const char* kLabel = "PrinterHoming";
    // the one command G28 (homing.py:238-243)
    explicit PrinterHoming(Printer& printer);
    const char* class_label() const override { return kLabel; }
    // has_get_status stays false: PrinterHoming has no get_status
};

// the table row's load_config (K/extras/homing.py:289-290)
ModulePtr homing_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
