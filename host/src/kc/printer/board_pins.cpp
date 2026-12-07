// SPDX-License-Identifier: GPL-3.0-only
// BoardPins (contract 6.1, F1 4.2, extras/board_pins.py:7-24): `[board_pins <name>]` aliases and reserves pins on the pin resolvers of the named chips.
// The whole constructor is real: ph::cfg::load_board_pins makes the reads (getlist mcu, aliases, aliases_<n>) and the resolver calls in Klipper's order.
#include "board_pins.h"
#include <ph/kc/config.h>
#include <ph/kc/errors.h>
#include <ph/kc/printer.h>
#include "ph/cfg/modules.h"
#include <memory>

namespace ph::kc {

namespace {

class BoardPins : public Module {    // PrinterBoardAliases
public:
    BoardPins(Printer& printer, Config& config) {
        translate_errors([&] { ph::cfg::load_board_pins(config.raw(), printer.pin_space()); });
    }
    const char* class_label() const override { return "PrinterBoardAliases"; }
};

}  // namespace

ModulePtr board_pins_load_config(Printer& printer, Config& config) { return std::make_shared<BoardPins>(printer, config); }
ModulePtr board_pins_load_config_prefix(Printer& printer, Config& config) { return std::make_shared<BoardPins>(printer, config); }

}  // namespace ph::kc
