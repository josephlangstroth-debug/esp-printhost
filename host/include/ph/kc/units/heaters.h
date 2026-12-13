// SPDX-License-Identifier: GPL-3.0-only
// units/heaters.h (owner I): registry name "heaters", kLabel "PrinterHeaters"; contract 4.17.
// Plan 3 (contract 4.11, sta): Heater gains get_status, can_extrude and set_temp, PrinterHeaters gains turn_off_all_heaters, each non-pure with a throwing
// default (both classes have plan 2 test doubles: the declaration rule of 4.11).
#pragma once
#include <memory>
#include <string>
#include <ph/kc/config.h>
#include <ph/kc/errors.h>
#include <ph/kc/module.h>
#include <ph/kc/status.h>
namespace ph::kc {
class Heater {
public:
    virtual ~Heater() = default;
    virtual std::string get_name() const = 0;
    virtual StatusVal get_status(double) { throw NotPortedError("Heater.get_status", 3); }   // heaters.py:139-145: {temperature (round(.,2), a G1 recorded site), target, power}, three reals
    virtual bool can_extrude() const { throw NotPortedError("Heater.can_extrude", 3); }      // :34-36 (true in file mode)
    virtual void set_temp(double) { throw NotPortedError("Heater.set_temp", 3); }            // :104-110 (the raise is 105-108)
};
class PrinterHeaters : public Module {
public:
    static constexpr const char* kLabel = "PrinterHeaters";
    // heaters.py:294-310: the extruder passes gcode_id "T0", the bed "B" (not the gcode_id option); callbacks 25 and 26 of the owner chain are created in here
    virtual std::shared_ptr<Heater> setup_heater(Config& config, const std::string& gcode_id) = 0;
    virtual std::shared_ptr<Heater> lookup_heater(const std::string& name) = 0;      // ConfigError("Unknown heater '<n>'")
    virtual void turn_off_all_heaters(double = 0.) { throw NotPortedError("PrinterHeaters.turn_off_all_heaters", 3); }   // heaters.py:310-312: set_temp(0.) of every heater; the handler of gcode:request_restart
};
}  // namespace ph::kc
