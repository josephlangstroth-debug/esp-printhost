// SPDX-License-Identifier: GPL-3.0-only
// The module-level functions of the sensor modules (contract 6.3, F2b 3.1, 3.5): the eleven load_config functions that register their sensor factory
// names with PrinterHeaters, and the load_config_prefix of the `thermistor` section. A factory of a sensor that is not ported throws
// NotPortedError("<factory name>", 4) when a section selects it; the thermistor factories call make_thermistor_sensor.
#include <array>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/errors.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/printer.h>
#include "adc_temperature.h"
#include "heaters.h"
#include "sensors.h"
#include "temperature_sensors.h"
#include "thermistor.h"

namespace ph::kc {
namespace {

SensorFactory shell_factory(const std::string& name) {
    return [name](Config&) -> std::shared_ptr<TempSensor> { throw NotPortedError(name, 4); };
}

void add_shells(HeatersUnit& heaters, std::initializer_list<const char*> names) {
    for (const char* n : names) heaters.add_sensor_factory(n, shell_factory(n));
}

// printer.load_object(config, "heaters"): a load_hit row, as the object exists when load_config runs
std::shared_ptr<HeatersUnit> load_heaters(Printer& printer, Config& config) { return printer.load_as<HeatersUnit>(config, "heaters", lbl::LoadConfig); }
// printer.lookup_object("heaters"): no row
std::shared_ptr<HeatersUnit> lookup_heaters(Printer& printer) { return printer.lookup_as<HeatersUnit>("heaters"); }

}  // namespace

ModulePtr adc_temperature_load_config(Printer& printer, Config& config) {   // adc_temperature.py:317-328
    add_shells(*load_heaters(printer, config), {"AD595", "AD597", "AD8494", "AD8495", "AD8496", "AD8497", "PT100 INA826", "PT1000"});
    return nullptr;
}
ModulePtr bme280_load_config(Printer& printer, Config& config) { add_shells(*load_heaters(printer, config), {"BME280"}); return nullptr; }              // bme280.py:801-804
ModulePtr ds18b20_load_config(Printer& printer, Config& config) { add_shells(*load_heaters(printer, config), {"DS18B20"}); return nullptr; }          // ds18b20.py:77-80
ModulePtr htu21d_load_config(Printer& printer, Config&) {                                                                                             // htu21d.py:246-250
    add_shells(*lookup_heaters(printer), {"SI7013", "SI7020", "SI7021", "SHT21", "HTU21D"});
    return nullptr;
}
ModulePtr sht3x_load_config(Printer& printer, Config&) { add_shells(*lookup_heaters(printer), {"SHT3X"}); return nullptr; }                           // sht3x.py:172-174
ModulePtr aht10_load_config(Printer& printer, Config&) { add_shells(*lookup_heaters(printer), {"AHT10"}); return nullptr; }                           // aht10.py:160-162
ModulePtr lm75_load_config(Printer& printer, Config& config) { add_shells(*load_heaters(printer, config), {"LM75"}); return nullptr; }               // lm75.py:105-108
ModulePtr spi_temperature_load_config(Printer& printer, Config& config) {                                                                             // spi_temperature.py:354-356
    add_shells(*load_heaters(printer, config), {"MAX6675", "MAX31855", "MAX31856", "MAX31865"});
    return nullptr;
}
ModulePtr temperature_host_load_config(Printer& printer, Config& config) {   // temperature_host.py:77-80
    load_heaters(printer, config)->add_sensor_factory("temperature_host", [](Config& c) -> std::shared_ptr<TempSensor> { return TemperatureHost::create(c); });
    return nullptr;
}
ModulePtr temperature_mcu_load_config(Printer& printer, Config& config) {   // temperature_mcu.py:174-176
    load_heaters(printer, config)->add_sensor_factory("temperature_mcu", [](Config& c) -> std::shared_ptr<TempSensor> { return std::make_shared<PrinterTemperatureMCU>(c); });
    return nullptr;
}
ModulePtr temperature_combined_load_config(Printer& printer, Config& config) { add_shells(*load_heaters(printer, config), {"temperature_combined"}); return nullptr; }   // temperature_combined.py:126-128

// thermistor.py:87-108: CustomThermistor.__init__ reads on the section it is given (the private tracker for the 8 default sections, the main one for a
// `thermistor <name>` section of printer.cfg), then heaters is loaded and the factory is added. No numeric work runs here.
ModulePtr thermistor_load_config_prefix(Printer& printer, Config& config) {
    ThermistorParams params;
    {   // name = " ".join(config.get_name().split()[1:])
        const std::string& full = config.get_name();
        size_t i = 0;
        auto skip_blank = [&] { while (i < full.size() && (full[i] == ' ' || full[i] == '\t')) i++; };
        std::vector<std::string> words;
        skip_blank();
        while (i < full.size()) {
            size_t start = i;
            while (i < full.size() && full[i] != ' ' && full[i] != '\t') i++;
            words.push_back(full.substr(start, i - start));
            skip_blank();
        }
        for (size_t k = 1; k < words.size(); k++) params.name += (k > 1 ? " " : "") + words[k];
    }
    const PyNum kelvin = PyNum::real(-273.15);
    params.t1 = as_real(config.getfloat("temperature1", std::nullopt, kelvin));
    params.r1 = as_real(config.getfloat("resistance1", std::nullopt, PyNum::real(0.0)));
    PyVal beta = config.getfloat("beta", PyVal::none(), std::nullopt, std::nullopt, PyNum::real(0.0));
    if (!is_none(beta)) {
        params.beta = as_real(beta);
    } else {
        double t2 = as_real(config.getfloat("temperature2", std::nullopt, kelvin));
        double r2 = as_real(config.getfloat("resistance2", std::nullopt, PyNum::real(0.0)));
        double t3 = as_real(config.getfloat("temperature3", std::nullopt, kelvin));
        double r3 = as_real(config.getfloat("resistance3", std::nullopt, PyNum::real(0.0)));
        std::array<ThermPoint, 3> pts = sorted_points({ThermPoint{params.t1, params.r1}, ThermPoint{t2, r2}, ThermPoint{t3, r3}});
        params.t1 = pts[0].first; params.r1 = pts[0].second;
        params.t2 = pts[1].first; params.r2 = pts[1].second;
        params.t3 = pts[2].first; params.r3 = pts[2].second;
    }
    std::shared_ptr<HeatersUnit> heaters = printer.load_as<HeatersUnit>(config, "heaters", lbl::LoadConfigPrefix);
    std::string name = params.name;
    heaters->add_sensor_factory(name, [params](Config& c) { return make_thermistor_sensor(c, params); });
    return nullptr;
}

}  // namespace ph::kc
