// SPDX-License-Identifier: GPL-3.0-only
// The section policy table (design 11.2, plan Task 12). Sorted by kind (bytes). Every row is a PROPOSAL: reviewed = false until the owner
// approves decision O3. 37 baseline rows from the plan plus the kinds the generated corpus contains that those do not (plan decision 4:
// BlockPrint, listed in the report as unreviewed).
#include "ph/cfg/policy.h"

namespace ph::cfg {

namespace {

const OptInfo kShutdownSpeed[] = {
    {"shutdown_speed", Disp::BlockAll,
     "silently accepted by boardcfg.cpp:886-904 (shutdown_speed at :897) and never applied: a fan would not run at its shutdown speed (owner decision O3)"},
};

const KindInfo kTable[] = {
    {"adxl345", false, Impl::SchemaOnly, Risk::Monitor, Disp::Warn, false, nullptr, 0,
     "accelerometer for input shaping: not read by the host, the section is accepted. Proposal: owner decision O3."},
    {"bed_mesh", false, Impl::Implemented, Risk::Motion, Disp::Note, false, nullptr, 0,
     "implemented in the legacy planner. Proposal: owner decision O3."},
    {"board_pins", false, Impl::Implemented, Risk::Pin, Disp::Note, false, nullptr, 0,
     "pin aliases, resolved by ph_cfg. Proposal: owner decision O3."},
    {"controller_fan", true, Impl::Implemented, Risk::None, Disp::Note, false, kShutdownSpeed, 1,
     "implemented in the legacy planner. Proposal: owner decision O3."},
    {"delayed_gcode", true, Impl::Implemented, Risk::Print, Disp::Note, false, nullptr, 0,
     "macro runtime. Proposal: owner decision O3."},
    {"display_status", false, Impl::Absent, Risk::Ui, Disp::Warn, false, nullptr, 0,
     "no display on the board: M117 text is dropped. Proposal: owner decision O3."},
    {"exclude_object", false, Impl::Implemented, Risk::Print, Disp::Note, false, nullptr, 0,
     "implemented in the legacy planner. Proposal: owner decision O3."},
    {"extruder", false, Impl::Implemented, Risk::Heater, Disp::Note, false, nullptr, 0,
     "implemented in the legacy planner. Proposal: owner decision O3."},
    {"fan", false, Impl::Implemented, Risk::None, Disp::Note, false, kShutdownSpeed, 1,
     "implemented in the legacy planner. Proposal: owner decision O3."},
    {"fastconfig", false, Impl::Absent, Risk::Print, Disp::BlockPrint, false, nullptr, 0,
     "RatOS fast configuration module: not implemented. Proposal: owner decision O3."},
    {"filament_switch_sensor", true, Impl::Absent, Risk::Print, Disp::BlockPrint, false, nullptr, 0,
     "filament sensor: not implemented, a runout would go unnoticed. Added for the generated corpus (plan decision 4). Proposal: owner decision O3."},
    {"firmware_retraction", false, Impl::Implemented, Risk::Print, Disp::Note, false, nullptr, 0,
     "implemented in the legacy planner. Proposal: owner decision O3."},
    {"force_move", false, Impl::Absent, Risk::Motion, Disp::BlockAll, false, nullptr, 0,
     "FORCE_MOVE moves a stepper without homing: not implemented. Proposal: owner decision O3."},
    {"gcode_button", true, Impl::Absent, Risk::Print, Disp::BlockPrint, false, nullptr, 0,
     "button that runs a macro: not implemented. Added for the generated corpus (plan decision 4). Proposal: owner decision O3."},
    {"gcode_macro", true, Impl::Implemented, Risk::Print, Disp::Note, false, nullptr, 0,
     "macro runtime. Proposal: owner decision O3."},
    {"gcode_shell_command", true, Impl::Unimplementable, Risk::Ui, Disp::Warn, false, nullptr, 0,
     "runs a shell command: the chip has no shell. Proposal: owner decision O3."},
    {"heater_bed", false, Impl::Implemented, Risk::Heater, Disp::Note, false, nullptr, 0,
     "implemented in the legacy planner. Proposal: owner decision O3."},
    {"heater_fan", true, Impl::Implemented, Risk::None, Disp::Note, false, kShutdownSpeed, 1,
     "implemented in the legacy planner. Proposal: owner decision O3."},
    {"idle_timeout", false, Impl::Absent, Risk::Heater, Disp::BlockAll, false, nullptr, 0,
     "idle timeout turns heaters and steppers off: not implemented. Proposal: owner decision O3."},
    {"input_shaper", false, Impl::Implemented, Risk::Motion, Disp::Note, false, nullptr, 0,
     "implemented in the legacy planner. Proposal: owner decision O3."},
    {"mcu", true, Impl::Implemented, Risk::Pin, Disp::Note, false, nullptr, 0,
     "board connection, read by ph_cfg. Proposal: owner decision O3."},
    {"named_offsets", false, Impl::Absent, Risk::Print, Disp::BlockPrint, false, nullptr, 0,
     "RatOS named offsets: not implemented. Proposal: owner decision O3."},
    {"output_pin", true, Impl::Implemented, Risk::Pin, Disp::Note, false, nullptr, 0,
     "implemented in the legacy planner. Proposal: owner decision O3."},
    {"pause_resume", false, Impl::Absent, Risk::Print, Disp::BlockPrint, false, nullptr, 0,
     "PAUSE and RESUME state: not implemented. Proposal: owner decision O3."},
    {"printer", false, Impl::Implemented, Risk::Motion, Disp::Note, false, nullptr, 0,
     "implemented in the legacy planner. Proposal: owner decision O3."},
    {"probe", false, Impl::Implemented, Risk::Motion, Disp::Note, false, nullptr, 0,
     "implemented in the legacy planner. Proposal: owner decision O3."},
    {"ratos", false, Impl::Absent, Risk::Print, Disp::BlockPrint, false, nullptr, 0,
     "RatOS extension module: not implemented. Proposal: owner decision O3."},
    {"ratos_homing", false, Impl::Absent, Risk::Motion, Disp::BlockAll, false, nullptr, 0,
     "RatOS homing module: homing moves are not implemented. Proposal: owner decision O3."},
    {"resonance_generator", false, Impl::SchemaOnly, Risk::Monitor, Disp::Warn, false, nullptr, 0,
     "resonance test helper: accepted, no test runs. Proposal: owner decision O3."},
    {"resonance_tester", false, Impl::Absent, Risk::Monitor, Disp::BlockPrint, false, nullptr, 0,
     "resonance tester: not implemented. Added for the generated corpus (plan decision 4). Proposal: owner decision O3."},
    {"respond", false, Impl::SchemaOnly, Risk::Ui, Disp::Warn, false, nullptr, 0,
     "RESPOND output: accepted, messages are dropped. Proposal: owner decision O3."},
    {"save_variables", false, Impl::Absent, Risk::Print, Disp::BlockPrint, false, nullptr, 0,
     "save_variables file: not wired to the macro runtime yet. Proposal: owner decision O3."},
    {"screws_tilt_adjust", false, Impl::Implemented, Risk::Motion, Disp::Note, false, nullptr, 0,
     "implemented in the legacy planner. Proposal: owner decision O3."},
    {"skew_correction", false, Impl::Absent, Risk::Motion, Disp::Warn, false, nullptr, 0,
     "skew profile: Warn while no profile section exists, Block with one. Proposal: owner decision O3."},
    {"stepper_x", false, Impl::Implemented, Risk::Motion, Disp::Note, false, nullptr, 0,
     "implemented in the legacy planner. Proposal: owner decision O3."},
    {"stepper_y", false, Impl::Implemented, Risk::Motion, Disp::Note, false, nullptr, 0,
     "implemented in the legacy planner. Proposal: owner decision O3."},
    {"stepper_z", false, Impl::Implemented, Risk::Motion, Disp::Note, false, nullptr, 0,
     "implemented in the legacy planner. Proposal: owner decision O3."},
    {"temperature_sensor", true, Impl::SchemaOnly, Risk::Monitor, Disp::Warn, false, nullptr, 0,
     "extra temperature sensor: accepted, not reported. Proposal: owner decision O3."},
    {"tmc2209", true, Impl::Implemented, Risk::Motion, Disp::Note, false, nullptr, 0,
     "implemented in the legacy planner. Proposal: owner decision O3."},
    {"virtual_sdcard", false, Impl::Absent, Risk::Print, Disp::BlockPrint, false, nullptr, 0,
     "SD card printing: not implemented. Proposal: owner decision O3."},
};

}  // namespace

size_t kind_count() { return sizeof(kTable) / sizeof(kTable[0]); }
const KindInfo& kind_at(size_t i) { return kTable[i]; }

}  // namespace ph::cfg
