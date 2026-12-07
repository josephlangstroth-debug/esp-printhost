// SPDX-License-Identifier: GPL-3.0-only
// io_factories_* (contract 6.3 and Changes 17 (b)): the 24 rows that register_io_factories adds, in the sorted order of FactoryTable::entries(), with
// status, which of the two factory functions is set and the unit text of the waiver reason; the io track adds no hook.
#include "../kctest.h"
#include <ph/kc/module.h>
#include <cstddef>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

struct Row { const char* mod; UnitStatus st; bool lc, lcp; const char* unit; };

}  // namespace

KC_TEST(io_factories_table_rows) {
  FactoryTable t; register_io_factories(t);
  using S = UnitStatus;
  std::vector<Row> want = {
    {"adc_temperature", S::Implemented, true, false, "PrinterADCtoTemperature"}, {"adxl345", S::Implemented, true, true, "Adxl345"},
    {"aht10", S::Stub, true, false, "SensorFactoryStub"}, {"bme280", S::Stub, true, false, "SensorFactoryStub"},
    {"controller_fan", S::Implemented, false, true, "ControllerFan"}, {"ds18b20", S::Stub, true, false, "SensorFactoryStub"},
    {"fan", S::Implemented, true, false, "PrinterFan"}, {"heater_bed", S::Implemented, true, false, "PrinterHeaterBed"},
    {"heater_fan", S::Implemented, false, true, "PrinterHeaterFan"}, {"heaters", S::Implemented, true, false, "PrinterHeaters"},
    {"htu21d", S::Stub, true, false, "SensorFactoryStub"}, {"lm75", S::Stub, true, false, "SensorFactoryStub"},
    {"output_pin", S::Implemented, false, true, "PrinterOutputPin"}, {"pid_calibrate", S::Stub, true, false, "PIDCalibrate"},
    {"query_adc", S::Implemented, true, false, "QueryADC"}, {"sht3x", S::Stub, true, false, "SensorFactoryStub"},
    {"spi_temperature", S::Stub, true, false, "SensorFactoryStub"}, {"temperature_combined", S::Stub, true, false, "SensorFactoryStub"},
    {"temperature_host", S::Stub, true, false, "TemperatureHost"}, {"temperature_mcu", S::Implemented, true, false, "PrinterTemperatureMCU"},
    {"temperature_sensor", S::Implemented, false, true, "PrinterSensorGeneric"}, {"thermistor", S::Implemented, false, true, "CustomThermistor"},
    {"tmc2209", S::Implemented, false, true, "Tmc2209"}, {"verify_heater", S::Implemented, false, true, "HeaterCheck"}};   // sorted by module name, as FactoryTable::entries()
  KC_CHECK_EQ(t.entries().size(), want.size()); KC_CHECK_EQ(want.size(), 24u);
  for (size_t i = 0; i < want.size() && i < t.entries().size(); i++) {
    const FactoryEntry& e = t.entries()[i];
    KC_CHECK_EQ(std::string(e.module), std::string(want[i].mod));
    CHECK(e.status == want[i].st);
    CHECK((e.load_config != nullptr) == want[i].lc);
    CHECK((e.load_config_prefix != nullptr) == want[i].lcp);
    KC_CHECK_EQ(std::string(e.unit), std::string(want[i].unit));
  }
  CHECK(t.construction_hooks().empty() && t.early_hooks().empty() && t.late_hooks().empty());
}
