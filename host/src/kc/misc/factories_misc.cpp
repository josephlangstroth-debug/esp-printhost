// SPDX-License-Identifier: GPL-3.0-only
// The misc track's rows and hooks of the factory table (contract 4.3, D3). The skeleton lands the empty body; the misc track fills it.
#include <ph/kc/module.h>
#include "error_mcu.h"
#include "gcode_macro_obj.h"
#include "save_variables.h"
#include "virtual_sdcard.h"
#include "webhooks_obj.h"

namespace ph::kc {

ModulePtr make_shell_command(Printer& printer, Config& config);   // stubs/shell_command.cpp
ModulePtr make_resonance_generator(Printer& printer, Config& config);   // stubs/resonance_generator.cpp
ModulePtr make_screws_tilt_adjust(Printer& printer, Config& config);   // stubs/screws_tilt_adjust.cpp
ModulePtr make_display_status(Printer& printer, Config& config);   // display_status.cpp
ModulePtr make_respond(Printer& printer, Config& config);   // respond.cpp
ModulePtr make_tuning_tower(Printer& printer, Config& config);   // tuning_tower.cpp
ModulePtr make_ratos_homing(Printer& printer, Config& config);   // ratos_homing.cpp
ModulePtr make_fastconfig(Printer& printer, Config& config);   // fastconfig.cpp
ModulePtr make_named_offsets(Printer& printer, Config& config);   // named_offsets.cpp
ModulePtr make_ratos(Printer& printer, Config& config);   // ratos.cpp

void register_misc_factories(FactoryTable& t) {
    t.add_construction_hook("webhooks", 20, &webhooks_add_early);
    t.add({"gcode_macro", UnitStatus::Implemented, &make_gcode_macro_module, &make_gcode_macro, "PrinterGCodeMacro"});
    t.add({"delayed_gcode", UnitStatus::Implemented, nullptr, &make_delayed_gcode, "DelayedGcodeObj"});
    t.add({"save_variables", UnitStatus::Implemented, &make_save_variables, nullptr, "SaveVariables"});
    t.add({"virtual_sdcard", UnitStatus::Implemented, &make_virtual_sdcard, nullptr, "VirtualSd"});
    t.add({"print_stats", UnitStatus::Implemented, &make_print_stats, nullptr, "PrintStats"});
    t.add({"pause_resume", UnitStatus::Implemented, &make_pause_resume, nullptr, "PauseResume"});
    t.add({"display_status", UnitStatus::Implemented, &make_display_status, nullptr, "DisplayStatus"});
    t.add({"respond", UnitStatus::Implemented, &make_respond, nullptr, "HostResponder"});
    t.add({"tuning_tower", UnitStatus::Implemented, &make_tuning_tower, nullptr, "TuningTower"});
    t.add({"ratos_homing", UnitStatus::Implemented, &make_ratos_homing, nullptr, "RatosHoming"});
    t.add({"fastconfig", UnitStatus::Implemented, &make_fastconfig, nullptr, "FastConfig"});
    t.add({"ratos", UnitStatus::Implemented, &make_ratos, nullptr, "Ratos"});
    t.add({"named_offsets", UnitStatus::Implemented, &make_named_offsets, nullptr, "NamedOffsets"});
    t.add({"error_mcu", UnitStatus::Implemented, &make_error_mcu, nullptr, "PrinterMcuError"});
    t.add({"statistics", UnitStatus::Implemented, &make_statistics, nullptr, "PrinterStats"});
    t.add({"gcode_shell_command", UnitStatus::Stub, nullptr, &make_shell_command, "stub"});
    t.add({"resonance_generator", UnitStatus::Stub, &make_resonance_generator, nullptr, "stub"});
    t.add({"screws_tilt_adjust", UnitStatus::Stub, &make_screws_tilt_adjust, nullptr, "stub"});
}

}  // namespace ph::kc
