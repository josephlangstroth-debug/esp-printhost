// SPDX-License-Identifier: GPL-3.0-only
// Private header of the BoardPins unit (contract Changes entry 11): the two factories of the row `board_pins`, which factories_core.cpp names.
#pragma once
#include <ph/kc/module.h>
namespace ph::kc {
// board_pins.py:24 and :27-28: load_config and load_config_prefix both build a PrinterBoardAliases
ModulePtr board_pins_load_config(Printer& printer, Config& config);
ModulePtr board_pins_load_config_prefix(Printer& printer, Config& config);
}  // namespace ph::kc
