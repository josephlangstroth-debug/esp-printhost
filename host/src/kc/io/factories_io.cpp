// SPDX-License-Identifier: GPL-3.0-only
// The io track's rows and hooks of the factory table (contract 4.3, D3): the heaters row and the thermal sensor rows of contract 6.3 (Changes 17 (b) for the unit
// texts), the heater_bed row, the verify_heater and pid_calibrate rows, output_pin, the three fan rows, adxl345 and tmc2209.
#include <ph/kc/module.h>
#include "adc_temperature.h"
#include "adxl345.h"
#include "fan.h"
#include "heater.h"
#include "heater_checks.h"
#include "heaters.h"
#include "output_pin.h"
#include "sensors.h"
#include "temperature_sensors.h"
#include "tmc2209.h"

namespace ph::kc {

void register_io_factories(FactoryTable& t) {
    t.add(FactoryEntry{"heaters", UnitStatus::Implemented, &heaters_load_config, nullptr, "PrinterHeaters"});
    t.add(FactoryEntry{"query_adc", UnitStatus::Implemented, &query_adc_load_config, nullptr, "QueryADC"});
    t.add(FactoryEntry{"adc_temperature", UnitStatus::Implemented, &adc_temperature_load_config, nullptr, "PrinterADCtoTemperature"});
    t.add(FactoryEntry{"temperature_mcu", UnitStatus::Implemented, &temperature_mcu_load_config, nullptr, "PrinterTemperatureMCU"});
    t.add(FactoryEntry{"temperature_host", UnitStatus::Stub, &temperature_host_load_config, nullptr, "TemperatureHost"});
    t.add(FactoryEntry{"bme280", UnitStatus::Stub, &bme280_load_config, nullptr, "SensorFactoryStub"});
    t.add(FactoryEntry{"ds18b20", UnitStatus::Stub, &ds18b20_load_config, nullptr, "SensorFactoryStub"});
    t.add(FactoryEntry{"htu21d", UnitStatus::Stub, &htu21d_load_config, nullptr, "SensorFactoryStub"});
    t.add(FactoryEntry{"sht3x", UnitStatus::Stub, &sht3x_load_config, nullptr, "SensorFactoryStub"});
    t.add(FactoryEntry{"aht10", UnitStatus::Stub, &aht10_load_config, nullptr, "SensorFactoryStub"});
    t.add(FactoryEntry{"lm75", UnitStatus::Stub, &lm75_load_config, nullptr, "SensorFactoryStub"});
    t.add(FactoryEntry{"spi_temperature", UnitStatus::Stub, &spi_temperature_load_config, nullptr, "SensorFactoryStub"});
    t.add(FactoryEntry{"temperature_combined", UnitStatus::Stub, &temperature_combined_load_config, nullptr, "SensorFactoryStub"});
    t.add(FactoryEntry{"thermistor", UnitStatus::Implemented, nullptr, &thermistor_load_config_prefix, "CustomThermistor"});
    t.add(FactoryEntry{"temperature_sensor", UnitStatus::Implemented, nullptr, &temperature_sensor_load_config_prefix, "PrinterSensorGeneric"});
    t.add(FactoryEntry{"verify_heater", UnitStatus::Implemented, nullptr, &heater_check_load_config_prefix, "HeaterCheck"});
    t.add(FactoryEntry{"heater_bed", UnitStatus::Implemented, &heater_bed_load_config, nullptr, "PrinterHeaterBed"});
    t.add(FactoryEntry{"pid_calibrate", UnitStatus::Stub, &pid_calibrate_load_config, nullptr, "PIDCalibrate"});
    t.add(FactoryEntry{"output_pin", UnitStatus::Implemented, nullptr, &output_pin_load_config_prefix, "PrinterOutputPin"});
    t.add(FactoryEntry{"fan", UnitStatus::Implemented, &fan_load_config, nullptr, "PrinterFan"});
    t.add(FactoryEntry{"heater_fan", UnitStatus::Implemented, nullptr, &heater_fan_load_config_prefix, "PrinterHeaterFan"});
    t.add(FactoryEntry{"controller_fan", UnitStatus::Implemented, nullptr, &controller_fan_load_config_prefix, "ControllerFan"});
    t.add(FactoryEntry{"adxl345", UnitStatus::Implemented, &adxl345_load_config, &adxl345_load_config_prefix, "Adxl345"});
    t.add(FactoryEntry{"tmc2209", UnitStatus::Implemented, nullptr, &tmc2209_load_config_prefix, "Tmc2209"});
}

}  // namespace ph::kc
