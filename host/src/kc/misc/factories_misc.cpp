// SPDX-License-Identifier: GPL-3.0-only
// The misc track's rows and hooks of the factory table (contract 4.3, D3). The skeleton lands the empty body; the misc track fills it.
#include <ph/kc/module.h>
#include "error_mcu.h"
#include "webhooks_obj.h"

namespace ph::kc {

ModulePtr make_shell_command(Printer& printer, Config& config);   // stubs/shell_command.cpp

void register_misc_factories(FactoryTable& t) {
    t.add_construction_hook("webhooks", 20, &webhooks_add_early);
    t.add({"error_mcu", UnitStatus::Implemented, &make_error_mcu, nullptr, "PrinterMcuError"});
    t.add({"statistics", UnitStatus::Implemented, &make_statistics, nullptr, "PrinterStats"});
    t.add({"gcode_shell_command", UnitStatus::Stub, nullptr, &make_shell_command, "stub"});
}

}  // namespace ph::kc
