// SPDX-License-Identifier: GPL-3.0-only
// ManualProbe (contract 6.2, N.7): extras/manual_probe.py:9-61, the constructor, reset_status and get_status (contract 4.2). A stub unit of the module table: it
// registers its commands, every command body is a shell (D2). Private to host/src/kc/motion; tests reach it through this header.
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
    StatusVal get_status(double eventtime) override;   // manual_probe.py:60-61: the status dict as reset_status left it

private:
    void reset_status();   // manual_probe.py:53-59: is_active false, z_position, z_position_lower and z_position_upper None
    StatusVal status_;     // self.status
};

// the table row's load_config (K/extras/manual_probe.py:261-262)
ModulePtr manual_probe_load_config(Printer& printer, Config& config);

// plan 3 (contract 4.17, hom): manual_probe.py:117-124: register_command("ACCEPT", dummy), register_command("ACCEPT", None): two gcode_cmd rows with owner <anon>
// (F3 0.13); an ACCEPT that is registered already raises ph::kc::CommandError("Already in a manual Z probe. Use ABORT to abort it.")
void verify_no_manual_probe(Printer& printer);

}  // namespace ph::kc
