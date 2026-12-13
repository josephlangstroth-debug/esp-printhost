// SPDX-License-Identifier: GPL-3.0-only
// io_sensor_* (contract 6.3, C13, F2b 3.7 and 3.8): the generic temperature sensor section, the file-mode temperature_mcu sensor and the host-sensor stub,
// over the io test rig.
#include "../kctest.h"
#include "p3_testenv.h"
#include "test_io_util.h"
#include "../../../src/kc/io/heaters.h"
#include "../../../src/kc/io/temperature_sensors.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_core.h>
#include <algorithm>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

const std::string kMcu = "[mcu]\nserial: /dev/example\n";

}  // namespace

KC_TEST(io_sensor_generic_rows_and_settings) { IoRig r(std::string(kMcu) + "[temperature_sensor boardtemp]\nsensor_type: temperature_mcu\n"); size_t m = r.mark();
  r.p().load_object(*r.root, "temperature_sensor boardtemp", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  auto t = r.since(m); std::vector<std::string> want = {e_load("temperature_sensor boardtemp", "temperature_sensor", "<anon>"), e_load("heaters", "heaters", "PrinterSensorGeneric.__init__"),
    e_handler("klippy:ready", "PrinterHeaters._handle_ready"), e_handler("gcode:request_restart", "PrinterHeaters.turn_off_all_heaters"), e_cmd("TURN_OFF_HEATERS", "PrinterHeaters.cmd_TURN_OFF_HEATERS"),
    e_cmd("M105", "PrinterHeaters.cmd_M105"), e_cmd("TEMPERATURE_WAIT", "PrinterHeaters.cmd_TEMPERATURE_WAIT")};   // then the 35 default rows of I.5, then:
  for (size_t i = 0; i < want.size(); i++) KC_CHECK_EQ(t[i], want[i]);
  KC_CHECK_EQ(t.size(), want.size() + 35 + 3); KC_CHECK_EQ(t[t.size() - 3], e_load("query_adc", "query_adc", "HelperTemperatureDiagnostics.__init__"));
  KC_CHECK_EQ(t[t.size() - 2], e_cmd("QUERY_ADC", "QueryADC.cmd_QUERY_ADC")); KC_CHECK_EQ(t[t.size() - 1], e_hit("error_mcu", "HelperTemperatureDiagnostics.__init__"));
  KC_CHECK_EQ(settings_of(r.tracker, "temperature_sensor boardtemp"), (std::vector<std::string>{"sensor_type='temperature_mcu'", "sensor_mcu='mcu'", "min_temp=-273.15", "max_temp=99999999.9"}));
  std::vector<std::string> names; for (auto& e : r.p().registry().entries()) names.push_back(e.name);
  KC_CHECK_EQ(names.back(), "temperature_sensor boardtemp"); KC_CHECK_EQ(names[names.size() - 2], "query_adc");
  KC_CHECK_EQ(std::string(r.p().registry().get("temperature_sensor boardtemp")->class_label()), "PrinterSensorGeneric"); CHECK(r.p().registry().get("temperature_sensor boardtemp")->has_get_status());
  KC_CHECK_EQ(r.p().lookup_as<HeatersUnit>("heaters")->available_sensors(), (std::vector<std::string>{"temperature_sensor boardtemp"})); }
KC_TEST(io_sensor_mcutemp_file_mode) {   // no mcu_identify handler is registered in file mode (F2b 3.7); sensor_mcu is the only read besides the two optional temperatures
  IoRig r(std::string(kMcu) + "[temperature_sensor b2]\nsensor_type: temperature_mcu\nsensor_mcu: mcu\n"); size_t m = r.mark();
  r.p().load_object(*r.root, "temperature_sensor b2", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  for (auto& t : r.since(m)) CHECK(t.find("klippy:mcu_identify") == std::string::npos);
  auto sb = settings_of(r.tracker, "temperature_sensor b2"); KC_CHECK_EQ(sb[1], "sensor_mcu='mcu'"); }
KC_TEST(io_sensor_hostpi_stub) {   // contract C13: 4 settings entries, two registry objects, no sensor value
  IoRig r(std::string(kMcu) + "[temperature_sensor raspberry_pi]\nsensor_type: temperature_host\n"); r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); size_t m = r.mark();
  r.p().load_object(*r.root, "temperature_sensor raspberry_pi", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  auto rows = r.since(m);   // one named vector: begin() and end() below must belong to the same container
  KC_CHECK_EQ(rows.front(), e_load("temperature_sensor raspberry_pi", "temperature_sensor", "<anon>")); KC_CHECK_EQ(rows[1], e_hit("heaters", "PrinterSensorGeneric.__init__"));
  CHECK(std::find(rows.begin(), rows.end(), e_add("temperature_host raspberry_pi", "Temperature_HOST.__init__")) != rows.end());
  KC_CHECK_EQ(settings_of(r.tracker, "temperature_sensor raspberry_pi"), (std::vector<std::string>{"sensor_type='temperature_host'", "sensor_path='/sys/class/thermal/thermal_zone0/temp'", "min_temp=-273.15", "max_temp=99999999.9"}));
  auto& es = r.p().registry().entries(); KC_CHECK_EQ(es[es.size() - 2].name, "temperature_host raspberry_pi"); KC_CHECK_EQ(std::string(ModuleRegistry::class_of(es[es.size() - 2])), "Temperature_HOST"); KC_CHECK_EQ(es.back().name, "temperature_sensor raspberry_pi");
  CHECK(r.p().registry().get("temperature_host raspberry_pi")->has_get_status()); CHECK(r.p().registry().get("temperature_sensor raspberry_pi")->has_get_status()); }
KC_TEST(io_sensor_generic_bounds) {
  struct B { const char* body; const char* msg; };
  for (B b : {B{"min_temp: -300\n", "Option 'min_temp' in section 'temperature_sensor x' must have minimum of -273.15"}, B{"max_temp: -300\n", "Option 'max_temp' in section 'temperature_sensor x' must be above -273.15"}}) {
    IoRig r(std::string(kMcu) + "[temperature_sensor x]\nsensor_type: temperature_host\n" + b.body); r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon);
    try { r.p().load_object(*r.root, "temperature_sensor x", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), b.msg); } } }
