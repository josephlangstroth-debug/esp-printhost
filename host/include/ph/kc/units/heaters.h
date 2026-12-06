// SPDX-License-Identifier: GPL-3.0-only
// units/heaters.h (owner I): registry name "heaters", kLabel "PrinterHeaters"; contract 4.17.
#pragma once
#include <memory>
#include <string>
#include <ph/kc/config.h>
#include <ph/kc/module.h>
namespace ph::kc {
class Heater { public: virtual ~Heater() = default; virtual std::string get_name() const = 0; };
class PrinterHeaters : public Module {
public:
    static constexpr const char* kLabel = "PrinterHeaters";
    // heaters.py:294-310: the extruder passes gcode_id "T0", the bed "B" (not the gcode_id option); callbacks 25 and 26 of the owner chain are created in here
    virtual std::shared_ptr<Heater> setup_heater(Config& config, const std::string& gcode_id) = 0;
    virtual std::shared_ptr<Heater> lookup_heater(const std::string& name) = 0;      // ConfigError("Unknown heater '<n>'")
};
}  // namespace ph::kc
