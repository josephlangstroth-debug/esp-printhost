// SPDX-License-Identifier: GPL-3.0-only
// The temperature-sensor interface of the io units and the module-level functions of the sensor modules (contract 6.3, F2b 3.1): what heaters.py
// reads of a sensor object (setup_minmax, setup_callback, get_report_time_delta), the factory type that PrinterHeaters keeps by sensor type, the parameters
// of a CustomThermistor, and the load_config functions that sensor_modules.cpp defines for the rows of factories_io.cpp.
#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <ph/kc/config.h>
#include <ph/kc/module.h>

namespace ph::kc {

// The object that a sensor factory returns (PrinterADCtoTemperature and the sensors of plan 4 derive from it).
class TempSensor {
public:
    virtual ~TempSensor() = default;
    virtual void setup_minmax(double min_temp, double max_temp) = 0;                                  // heaters.py:27
    virtual void setup_callback(std::function<void(double read_time, double temp)> cb) = 0;           // heaters.py:28
    virtual double get_report_time_delta() const = 0;                                                 // heaters.py:29
};

// sensor_factories[sensor_type] of PrinterHeaters: called with the section that names the sensor type (heaters.py:293)
using SensorFactory = std::function<std::shared_ptr<TempSensor>(Config&)>;

// thermistor.py:93 and :100: the parameters of a `thermistor <name>` section; beta set means the (t1, r1, beta) form and the other points stay 0
struct ThermistorParams {
    std::string name;
    double t1, r1;
    std::optional<double> beta;
    double t2 = 0, r2 = 0, t3 = 0, r3 = 0;
};

// The load_config of each of the eleven sensor modules (each returns nullptr: the object is None) and the load_config_prefix of `thermistor`.
// adc_temperature, bme280, ds18b20, lm75, spi_temperature, temperature_host, temperature_mcu and temperature_combined load heaters (a load_object, so a
// load_hit row); htu21d, sht3x and aht10 look it up.
ModulePtr adc_temperature_load_config(Printer& printer, Config& config);
ModulePtr bme280_load_config(Printer& printer, Config& config);
ModulePtr ds18b20_load_config(Printer& printer, Config& config);
ModulePtr htu21d_load_config(Printer& printer, Config& config);
ModulePtr sht3x_load_config(Printer& printer, Config& config);
ModulePtr aht10_load_config(Printer& printer, Config& config);
ModulePtr lm75_load_config(Printer& printer, Config& config);
ModulePtr spi_temperature_load_config(Printer& printer, Config& config);
ModulePtr temperature_host_load_config(Printer& printer, Config& config);
ModulePtr temperature_mcu_load_config(Printer& printer, Config& config);
ModulePtr temperature_combined_load_config(Printer& printer, Config& config);
ModulePtr thermistor_load_config_prefix(Printer& printer, Config& config);

}  // namespace ph::kc
