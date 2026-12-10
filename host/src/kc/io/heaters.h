// SPDX-License-Identifier: GPL-3.0-only
// K/extras/heaters.py PrinterHeaters (contract 4.17, 6.3; F2b 3.1): registry name "heaters". The constructor, the lazy load of the 19 default sensor sections
// (load_config), the sensor factories, setup_sensor, register_sensor, setup_heater, lookup_heater, the ready handler and turn_off_all_heaters (plan 3,
// sta: the gcode:request_restart handler) and get_status (plan 3, sta) are real (the Heater is heater.h), and the command bodies are shells of plan 4 (D2).
#pragma once
#include <cstddef>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/status.h>
#include <ph/kc/units/heaters.h>
#include "sensors.h"

namespace ph::kc {

class HeatersUnit : public PrinterHeaters {
public:
    // heaters.py:234-252: handlers klippy:ready and gcode:request_restart, then the commands TURN_OFF_HEATERS, M105 and TEMPERATURE_WAIT
    explicit HeatersUnit(Printer& printer);
    HeatersUnit(const HeatersUnit&) = delete;              // the registered callbacks point at this object
    HeatersUnit& operator=(const HeatersUnit&) = delete;
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }   // heaters.py:306
    // heaters.py:306-309: {available_heaters, available_sensors, available_monitors}, each a List of the section names (Str) in registration order
    StatusVal get_status(double eventtime) override;

    // heaters.py:253-265: the 19 sections of the embedded default-sensor table are read through a private config (nothing reaches settings) and each is load_object'ed
    void load_config(Config& config);
    void add_sensor_factory(const std::string& sensor_type, SensorFactory factory);   // heaters.py:266: a name that exists is replaced in place
    std::shared_ptr<TempSensor> setup_sensor(Config& config);                          // heaters.py:286-293
    // heaters.py:294-303; the G-code ids are kept as a name set until plan 4. nullopt reads the section's gcode_id option.
    void register_sensor(Config& config, const std::optional<std::string>& gcode_id);
    void register_monitor(Config& config);                                             // heaters.py:304
    void handle_ready();                                                               // heaters.py:317
    bool has_started() const { return has_started_; }
    const std::vector<std::string>& available_heaters() const { return available_heaters_; }
    const std::vector<std::string>& available_sensors() const { return available_sensors_; }
    const std::vector<std::string>& available_monitors() const { return available_monitors_; }
    std::vector<std::string> sensor_factory_names() const;                              // in registration order

    // heaters.py:268-278: ConfigError "Heater <name> already registered" (name = last word of the section); setup_sensor, the Heater, register_sensor(config, gcode_id), then
    // available_heaters gets config.get_name()
    std::shared_ptr<Heater> setup_heater(Config& config, const std::string& gcode_id) override;
    std::shared_ptr<Heater> lookup_heater(const std::string& name) override;                       // heaters.py:280-284: ConfigError "Unknown heater '<name>'"

    // shells of plan 4
    [[noreturn]] void cmd_TURN_OFF_HEATERS();
    [[noreturn]] void cmd_M105();
    [[noreturn]] void cmd_TEMPERATURE_WAIT();
    void turn_off_all_heaters(double print_time = 0.) override;   // contract 4.11: the override of PrinterHeaters, heaters.py:310-312
    [[noreturn]] void wait_for_temperature(const std::shared_ptr<Heater>& heater);   // heaters.py:336 _wait_for_temperature (contract 6.3 row heaters)

private:
    Printer& printer_;
    std::vector<std::pair<std::string, SensorFactory>> factories_;   // sensor_factories: a dict in insertion order
    std::vector<std::pair<std::string, std::shared_ptr<Heater>>> heaters_;   // self.heaters: a dict in insertion order
    std::vector<std::string> available_heaters_, available_sensors_, available_monitors_;
    std::set<std::string> gcode_ids_;
    bool has_started_ = false;
    bool have_load_sensors_ = false;
};

// heaters.py:231-232 load_config(config): the table row `heaters`
ModulePtr heaters_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
