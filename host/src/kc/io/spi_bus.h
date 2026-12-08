// SPDX-License-Identifier: GPL-3.0-only
// K/extras/bus.py: resolve_bus_name (:8-33), the SPI helper MCU_SPI (:42-100) and MCU_SPI_from_config (:107-136). The I2C half of bus.py is not in this scope.
// Everything the config phase does is real: the oid, the config_spi line, the bus line at build_config and the two command lookups. The transfer bodies run
// after the cut (plan 4) and are not ported.
#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include "ph/cfg/pins.h"
#include <ph/kc/config.h>
#include <ph/kc/dictionary.h>
#include <ph/kc/mcu_model.h>

namespace ph::kc {

// bus.py:8-33. `bus` is the configured value (None when absent), `param` the option name ("spi_bus"). Returns "0" (Python's int 0) when the dictionary has neither the
// enumeration `param` nor `bus`; reserves the pins of BUS_PINS_<bus> in `resolver`. PinError: "Must specify <param> on mcu '<mcu>'" and "Unknown <param> '<bus>'".
std::string resolve_bus_name(const Dictionary& dict, const std::string& mcu_name, ph::cfg::PinResolver& resolver, const std::string& param,
                             const std::optional<std::string>& bus);

class Printer;

class SpiUnit {
public:
    // bus.py:107-136: cs_pin, spi_speed (default `default_speed`, minval 100000), spi_software_sclk_pin (None) and then either the three software pins (miso, mosi, sclk;
    // PinError "<section>: spi pins must be on same mcu") or spi_bus (None). The chip of cs_pin must be an MCU (Python would fail on an attribute otherwise).
    static SpiUnit from_config(Config& config, int mode, int default_speed);
    // bus.py:44-70: create_oid, config_spi (or config_spi_without_cs for no pin), the format of the bus line, alloc_command_queue, register_config_callback.
    // `pin` is nullopt for the pin text None; `sw_pins` is (miso, mosi, sclk) for software SPI.
    SpiUnit(Printer& printer, McuModel& mcu, std::optional<std::string> bus, std::optional<std::string> pin, int mode, int speed,
            const std::optional<std::array<std::string, 3>>& sw_pins = std::nullopt, bool cs_active_high = false);
    int get_oid() const;
    McuModel& get_mcu() const;
    uint32_t get_command_queue() const;

private:
    struct State;                      // shared with the registered config callback, so that the unit can be moved
    std::shared_ptr<State> state_;
};

}  // namespace ph::kc
