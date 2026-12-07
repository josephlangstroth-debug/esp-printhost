// SPDX-License-Identifier: GPL-3.0-only
// The mcu track's rows and hooks of the factory table (contract 4.3, D3, D33).
#include <ph/kc/labels_core.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <memory>
#include <vector>

namespace ph::kc {

namespace {

// mcu.add_printer_objects (mcu.py:1013-1020; klippy.py:120-125): the main clock and MCU first, then a secondary clock and MCU for every `mcu <name>`
// section. Klipper builds each clock before the MCU that owns it, so the clock's timer row comes first.
void mcu_hook(Printer& printer, Config& config) {
    auto main_clock = std::make_shared<ClockFile>(printer, nullptr);
    Config main_section = config.getsection("mcu");
    printer.add_object("mcu", std::make_shared<McuModel>(printer, main_section, main_clock), lbl::AddPrinterObjects);
    for (Config& section : config.get_prefix_sections("mcu ")) {
        auto clock = std::make_shared<ClockFile>(printer, main_clock.get());
        printer.add_object(section.get_name(), std::make_shared<McuModel>(printer, section, clock), lbl::AddPrinterObjects);
    }
}

}  // namespace

void register_mcu_factories(FactoryTable& t) {
    t.add(FactoryEntry{"mcu", UnitStatus::Implemented, nullptr, nullptr, "McuModel"});   // built by the early hook below: load_object answers None (D33)
    t.add_early_hook("mcu", 20, mcu_hook);
}

}  // namespace ph::kc
