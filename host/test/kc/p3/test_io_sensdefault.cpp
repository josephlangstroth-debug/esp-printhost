// SPDX-License-Identifier: GPL-3.0-only
// io_sensdefault_* (contract 6.3, F2b 3.2): the embedded default-sensor table of K/extras/temperature_sensors.cfg and its private store.
#include "../kctest.h"
#include "../../../src/kc/io/sensors_default.h"
#include "ph/cfg/pyval.h"
#include <optional>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(io_sensdefault_section_names) {
  std::vector<std::string> want = {"adc_temperature", "bme280", "ds18b20", "htu21d", "sht3x", "aht10", "lm75", "spi_temperature", "temperature_host", "temperature_mcu", "temperature_combined",
    "thermistor ATC Semitec 104GT-2", "thermistor ATC Semitec 104NT-4-R025H42G", "thermistor EPCOS 100K B57560G104F", "thermistor Generic 3950", "thermistor SliceEngineering 450",
    "thermistor TDK NTCG104LH104JT1", "thermistor Honeywell 100K 135-104LAG-J01", "thermistor NTC 100K MGB18-104F39050L32"};
  KC_CHECK_EQ(default_sensor_section_names(), want); auto d = make_default_sensors(); KC_CHECK_EQ(d->store.sections().size(), 19u);
  for (size_t i = 0; i < want.size(); i++) KC_CHECK_EQ(std::string(d->store.name_of(d->store.sections()[i])), want[i]); }
KC_TEST(io_sensdefault_thermistor_values) {   // text of temperature_sensors.cfg:47-113; (t1, r1, t2, r2, t3, r3) or (t1, r1, beta)
  struct T { const char* sec; std::vector<const char*> v; };
  const char* o3[] = {"temperature1", "resistance1", "temperature2", "resistance2", "temperature3", "resistance3"};
  std::vector<T> rows = {{"thermistor ATC Semitec 104GT-2", {"20", "126800", "150", "1360", "300", "80.65"}}, {"thermistor ATC Semitec 104NT-4-R025H42G", {"25", "100000", "160", "1074", "300", "82.78"}},
    {"thermistor EPCOS 100K B57560G104F", {"25", "100000", "150", "1641.9", "250", "226.15"}}, {"thermistor Generic 3950", {"25", "100000", "150", "1770", "250", "230"}},
    {"thermistor SliceEngineering 450", {"25", "500000", "200", "3734", "400", "240"}}, {"thermistor TDK NTCG104LH104JT1", {"25", "100000", "50", "31230", "125", "2066"}}};
  auto d = make_default_sensors();
  for (auto& t : rows) for (size_t i = 0; i < 6; i++) { auto v = d->store.get_raw(t.sec, o3[i]); CHECK(v); KC_CHECK_EQ(std::string(*v), std::string(t.v[i])); }
  KC_CHECK_EQ(std::string(*d->store.get_raw("thermistor Honeywell 100K 135-104LAG-J01", "beta")), "3974"); KC_CHECK_EQ(std::string(*d->store.get_raw("thermistor NTC 100K MGB18-104F39050L32", "beta")), "4100");
  CHECK(!d->store.get_raw("thermistor Honeywell 100K 135-104LAG-J01", "temperature2")); }
KC_TEST(io_sensdefault_private_store) {   // reads go to the private tracker of the store only
  auto d = make_default_sensors(); ph::cfg::ConfigWrapper w(d->store, d->tracker, "printer"); auto s = w.getsection("thermistor EPCOS 100K B57560G104F");
  ph::cfg::PyVal r2 = s.getfloat("resistance2", std::nullopt, ph::cfg::PyNum::real(0.0)); CHECK(r2.same_as(ph::cfg::PyVal::real(1641.9)));
  ph::cfg::PyVal b = s.getfloat("beta", ph::cfg::PyVal::none(), std::nullopt, std::nullopt, ph::cfg::PyNum::real(0.0)); CHECK(b.same_as(ph::cfg::PyVal::none()));
  KC_CHECK_EQ(d->tracker.items().size(), 1u); }
