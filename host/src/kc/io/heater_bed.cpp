// SPDX-License-Identifier: GPL-3.0-only
// K/extras/heater_bed.py PrinterHeaterBed; see heater.h.
#include "heater.h"

#include <ph/kc/errors.h>
#include <ph/kc/labels_io.h>
#include <ph/kc/printer.h>
#include "heaters.h"

namespace ph::kc {

PrinterHeaterBed::PrinterHeaterBed(Config& config) {
    Printer& printer = config.get_printer();
    std::shared_ptr<HeatersUnit> pheaters = printer.load_as<HeatersUnit>(config, "heaters", lbl::PrinterHeaterBedInit);
    heater_ = pheaters->setup_heater(config, "B");
    GCodeDispatch& gcode = printer.gcode();
    gcode.register_command("M140", lbl::PrinterHeaterBedCmdM140, [this](ph::gc::GCodeCommand&) -> ph::gc::Step { cmd_M140(); });
    gcode.register_command("M190", lbl::PrinterHeaterBedCmdM190, [this](ph::gc::GCodeCommand&) -> ph::gc::Step { cmd_M190(); });
}

void PrinterHeaterBed::cmd_M140() { throw NotPortedError("PrinterHeaterBed.cmd_M140", 4); }
void PrinterHeaterBed::cmd_M190() { throw NotPortedError("PrinterHeaterBed.cmd_M190", 4); }

ModulePtr heater_bed_load_config(Printer&, Config& config) { return std::make_shared<PrinterHeaterBed>(config); }

}  // namespace ph::kc
