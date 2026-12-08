// SPDX-License-Identifier: GPL-3.0-only
// The motion track's rows and hooks of the factory table (contract 4.3, D3). The skeleton lands the empty body; the motion track fills it.
#include "bed_mesh_impl.h"
#include "exclude_object_impl.h"
#include "extruder_impl.h"
#include "firmware_retraction_impl.h"
#include "force_move_impl.h"
#include "gcode_move_impl.h"
#include "homing_impl.h"
#include "idle_timeout_impl.h"
#include "input_shaper_impl.h"
#include "manual_probe_impl.h"
#include "motion_report_impl.h"
#include "probe_impl.h"
#include "query_endstops_impl.h"
#include "skew_impl.h"
#include "stepper_enable_impl.h"
#include "toolhead_impl.h"
#include <ph/kc/module.h>

namespace ph::kc {

void register_motion_factories(FactoryTable& t) {
    t.add({"force_move", UnitStatus::Implemented, force_move_load_config, nullptr, "ForceMove"});
    t.add({"stepper_enable", UnitStatus::Implemented, stepper_enable_load_config, nullptr, "PrinterStepperEnable"});
    t.add({"motion_report", UnitStatus::Implemented, motion_report_load_config, nullptr, "PrinterMotionReport"});
    t.add({"query_endstops", UnitStatus::Implemented, query_endstops_load_config, nullptr, "QueryEndstops"});
    t.add({"homing", UnitStatus::Implemented, homing_load_config, nullptr, "PrinterHoming"});
    t.add({"probe", UnitStatus::Implemented, probe_load_config, nullptr, "PrinterProbe"});
    t.add({"gcode_move", UnitStatus::Implemented, gcode_move_load_config, nullptr, "GCodeMove"});
    t.add({"manual_probe", UnitStatus::Stub, manual_probe_load_config, nullptr, "ManualProbe"});
    t.add({"idle_timeout", UnitStatus::Implemented, idle_timeout_load_config, nullptr, "IdleTimeout"});
    t.add({"input_shaper", UnitStatus::Implemented, input_shaper_load_config, nullptr, "InputShaper"});
    t.add({"firmware_retraction", UnitStatus::Implemented, firmware_retraction_load_config, nullptr, "FirmwareRetraction"});
    t.add({"skew_correction", UnitStatus::Implemented, skew_correction_load_config, nullptr, "PrinterSkew"});
    t.add({"exclude_object", UnitStatus::Implemented, exclude_object_load_config, nullptr, "ExcludeObject"});
    t.add({"bed_mesh", UnitStatus::Implemented, bed_mesh_load_config, nullptr, "BedMesh"});
    // the kinds Klipper has no module for: load_object answers None (D33); ToolHead and the kinematics read their sections
    for (const char* kind : {"printer", "stepper_x", "stepper_y", "stepper_z", "extruder"}) t.add({kind, UnitStatus::Implemented, nullptr, nullptr, "ToolHead"});
    t.add_late_hook("toolhead", 10, toolhead_add_printer_objects);
    t.add_late_hook("extruder", 20, extruder_add_printer_objects);
}

}  // namespace ph::kc
