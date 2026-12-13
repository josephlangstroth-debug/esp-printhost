// SPDX-License-Identifier: GPL-3.0-only
// The misc track's rows of the factory table (contract 6.4, D33): the 18 rows of register_misc_factories on a bare FactoryTable, one line per row
// (status, has load_config, has load_config_prefix, unit), and the one construction hook (webhooks, order 20).
#include "../kctest.h"
#include <ph/kc/module.h>
#include <cstddef>
#include <iterator>
#include <string>

using namespace ph::kc;

namespace {

// "<status> <has load_config> <has load_config_prefix> <unit>" of the row of a module, "no row" when the table has none
std::string row_line(const FactoryTable& f, const char* module) {
    const FactoryEntry* e = f.find(module);
    if (!e) return "no row";
    const char* status = e->status == UnitStatus::Implemented ? "Impl" : e->status == UnitStatus::Stub ? "Stub" : "Out";
    return std::string(status) + " " + (e->load_config ? "1" : "0") + " " + (e->load_config_prefix ? "1" : "0") + " " + e->unit;
}

struct Expect { const char* module; const char* line; };

}  // namespace

KC_TEST(misc_factories_table_rows) {
    FactoryTable f;
    register_misc_factories(f);
    const Expect rows[] = {
        {"error_mcu", "Impl 1 0 PrinterMcuError"},
        {"gcode_macro", "Impl 1 1 PrinterGCodeMacro"},
        {"delayed_gcode", "Impl 0 1 DelayedGcodeObj"},
        {"ratos_homing", "Impl 1 0 RatosHoming"},
        {"ratos", "Impl 1 0 Ratos"},
        {"named_offsets", "Impl 1 0 NamedOffsets"},
        {"fastconfig", "Impl 1 0 FastConfig"},
        {"save_variables", "Impl 1 0 SaveVariables"},
        {"virtual_sdcard", "Impl 1 0 VirtualSd"},
        {"print_stats", "Impl 1 0 PrintStats"},
        {"pause_resume", "Impl 1 0 PauseResume"},
        {"display_status", "Impl 1 0 DisplayStatus"},
        {"respond", "Impl 1 0 HostResponder"},
        {"statistics", "Impl 1 0 PrinterStats"},
        {"tuning_tower", "Impl 1 0 TuningTower"},
        {"gcode_shell_command", "Stub 0 1 stub"},
        {"resonance_generator", "Stub 1 0 stub"},
        {"screws_tilt_adjust", "Stub 1 0 stub"},
    };
    for (const Expect& r : rows) KC_CHECK_EQ(std::string(r.module) + ": " + row_line(f, r.module), std::string(r.module) + ": " + r.line);
    KC_CHECK_EQ(f.entries().size(), std::size(rows));   // no row beyond the 18 (D33: rows with both functions null belong to the core and motion)
    KC_CHECK_EQ(f.construction_hooks().size(), (size_t)1);
    if (f.construction_hooks().size() == 1) {
        KC_CHECK_EQ(std::string(f.construction_hooks()[0].name), std::string("webhooks"));
        KC_CHECK_EQ(f.construction_hooks()[0].order, 20);
    }
    KC_CHECK_EQ(f.early_hooks().size(), (size_t)0);
    KC_CHECK_EQ(f.late_hooks().size(), (size_t)0);
}
