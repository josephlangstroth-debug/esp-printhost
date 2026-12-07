// SPDX-License-Identifier: GPL-3.0-only
// The core track's rows and hooks of the factory table (contract 4.3, D3). The skeleton lands the empty body; the core track fills it.
#include "board_pins.h"
#include <ph/kc/chips.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <memory>

namespace ph::kc {

namespace {

// gcode.add_early_printer_objects (gcode.py:466-468; klippy.py:39-40): GCodeDispatch registers itself, then GCodeIO
void gcode_hook(Printer& printer) {
    printer.add_object("gcode", std::make_shared<GCodeDispatch>(printer), lbl::AddEarlyPrinterObjects);
    printer.add_object("gcode_io", std::make_shared<GCodeIo>(printer), lbl::AddEarlyPrinterObjects);
}

// pins.add_printer_objects (pins.py:137-138; klippy.py:120-125): the chip registry over the PinSpace of the Printer
void pins_hook(Printer& printer, Config&) {
    printer.add_object("pins", std::make_shared<ChipRegistry>(printer.pin_space()), lbl::AddPrinterObjects);
}

}  // namespace

void register_core_factories(FactoryTable& t) {
    t.add_construction_hook("gcode", 10, gcode_hook);
    t.add_early_hook("pins", 10, pins_hook);
    t.add({"board_pins", UnitStatus::Implemented, board_pins_load_config, board_pins_load_config_prefix, "BoardPins"});
}

}  // namespace ph::kc
