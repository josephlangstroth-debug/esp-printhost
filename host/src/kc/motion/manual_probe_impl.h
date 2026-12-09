// SPDX-License-Identifier: GPL-3.0-only
// ManualProbe (contract 6.2, N.7): extras/manual_probe.py:9-49, constructor only. A stub unit of the module table: it registers its commands, every command body is a
// shell (D2). Private to host/src/kc/motion; tests reach it through this header.
#pragma once
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>

namespace ph::kc {

class ManualProbe : public Module {
public:
    static constexpr const char* kLabel = "ManualProbe";
    // gcode_move load, MANUAL_PROBE, four untracked position_endstop reads, the endstop commands, the required kinematics read (manual_probe.py:11-49)
    explicit ManualProbe(Config& config);
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
};

// the table row's load_config (K/extras/manual_probe.py:261-262)
ModulePtr manual_probe_load_config(Printer& printer, Config& config);

// plan 3 (contract 4.17, hom): manual_probe.py:117-124: register_command("ACCEPT", dummy), register_command("ACCEPT", None): two gcode_cmd rows with owner <anon>
// (F3 0.13). A NotPortedError("manual_probe.verify_no_manual_probe", 3) stub of T0.7 in manual_probe.cpp
void verify_no_manual_probe(Printer& printer);

}  // namespace ph::kc
