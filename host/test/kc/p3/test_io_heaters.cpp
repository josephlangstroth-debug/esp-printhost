// SPDX-License-Identifier: GPL-3.0-only
// io_rig_*, io_heaters_*, io_ntcsection_* (contract 6.3, F2b 3.1 and 3.5): PrinterHeaters with its default-sensor load, the eleven sensor module rows and the
// `thermistor` section row, over the io test rig.
#include "../kctest.h"
#include "p3_testenv.h"
#include "test_io_util.h"
#include "../../../src/kc/io/heaters.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_core.h>
#include <optional>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

const std::string kMcu = "[mcu]\nserial: /dev/example\n";
// the 8 default thermistors of I.4 without the word `thermistor`, and the 11 module sections in file order
const std::vector<std::string> kThermNames = {"ATC Semitec 104GT-2", "ATC Semitec 104NT-4-R025H42G", "EPCOS 100K B57560G104F", "Generic 3950", "SliceEngineering 450",
                                              "TDK NTCG104LH104JT1", "Honeywell 100K 135-104LAG-J01", "NTC 100K MGB18-104F39050L32"};
const std::vector<std::string> kMods = {"adc_temperature", "bme280", "ds18b20", "htu21d", "sht3x", "aht10", "lm75", "spi_temperature", "temperature_host", "temperature_mcu", "temperature_combined"};

}  // namespace

KC_TEST(io_rig_smoke) { IoRig r(kMcu); CHECK(r.p().registry().contains("pins")); CHECK(r.p().registry().contains("mcu")); CHECK(r.p().pins().chip("mcu") != nullptr); }
KC_TEST(io_heaters_ctor_rows) { IoRig r(kMcu); size_t m = r.mark(); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("heaters", "heaters", "<anon>"), e_handler("klippy:ready", "PrinterHeaters._handle_ready"),
    e_handler("gcode:request_restart", "PrinterHeaters.turn_off_all_heaters"), e_cmd("TURN_OFF_HEATERS", "PrinterHeaters.cmd_TURN_OFF_HEATERS"),
    e_cmd("M105", "PrinterHeaters.cmd_M105"), e_cmd("TEMPERATURE_WAIT", "PrinterHeaters.cmd_TEMPERATURE_WAIT")}));
  KC_CHECK_EQ(std::string(r.p().registry().get("heaters")->class_label()), "PrinterHeaters"); CHECK(h->has_get_status());   // heaters.py:306
  CHECK(r.help_of("TURN_OFF_HEATERS") == std::optional<std::string>("Turn off all heaters")); CHECK(!r.help_of("M105")); CHECK(r.help_of("TEMPERATURE_WAIT") == std::optional<std::string>("Wait for a temperature on a sensor")); }
KC_TEST(io_heaters_default_sensor_rows) {   // 19 load_object rows, 16 hits: 8 module hits by load_config, 8 thermistor hits by load_config_prefix; htu21d, sht3x, aht10 only look up (K3)
  IoRig r(kMcu); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); size_t m = r.mark(); h->load_config(*r.root);
  std::vector<std::string> want;
  for (std::string n : kMods) { want.push_back(e_load(n, n, "PrinterHeaters.load_config")); if (n != "htu21d" && n != "sht3x" && n != "aht10") want.push_back(e_hit("heaters", "load_config")); }
  for (std::string n : kThermNames) { want.push_back(e_load("thermistor " + n, "thermistor", "PrinterHeaters.load_config")); want.push_back(e_hit("heaters", "load_config_prefix")); }
  KC_CHECK_EQ(r.since(m), want);
  std::vector<std::string> names; bool seen = false; for (auto& e : r.p().registry().entries()) { if (seen) { names.push_back(e.name); KC_CHECK_EQ(std::string(ModuleRegistry::class_of(e)), "NoneType"); } if (e.name == "heaters") seen = true; }
  std::vector<std::string> wn(kMods.begin(), kMods.end()); for (std::string n : kThermNames) { wn.push_back("thermistor " + n); }
  KC_CHECK_EQ(names, wn);
  KC_CHECK_EQ(settings_of(r.tracker, "thermistor epcos 100k b57560g104f").size(), 0u); }   // the private tracker: nothing reaches settings
KC_TEST(io_heaters_factory_names) {   // F2b 3.1: 33 names in registration order
  IoRig r(kMcu); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); h->load_config(*r.root);
  std::vector<std::string> want = {"AD595", "AD597", "AD8494", "AD8495", "AD8496", "AD8497", "PT100 INA826", "PT1000", "BME280", "DS18B20", "SI7013", "SI7020", "SI7021", "SHT21", "HTU21D", "SHT3X", "AHT10",
    "LM75", "MAX6675", "MAX31855", "MAX31856", "MAX31865", "temperature_host", "temperature_mcu", "temperature_combined"};
  for (std::string n : kThermNames) { want.push_back(n); }
  KC_CHECK_EQ(h->sensor_factory_names(), want); KC_CHECK_EQ(want.size(), 33u); }
KC_TEST(io_heaters_setup_sensor_errors) {   // the first call loads the defaults BEFORE sensor_type is read; the flag is set before the loop (heaters.py:254, 287)
  IoRig r("[mcu]\nserial: /dev/example\n[probe_s]\nsensor_type: nope\n"); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); size_t m = r.mark();
  for (int i = 0; i < 2; i++) { try { h->setup_sensor(r.sec("probe_s")); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Unknown temperature sensor 'nope'"); } }
  size_t loads = 0; for (auto& t : r.since(m)) { if (t.find("\"ev\":\"load_object\"") != std::string::npos) loads++; }
  KC_CHECK_EQ(loads, 19u); }
KC_TEST(io_heaters_register_sensor_errors) { IoRig r("[mcu]\nserial: /dev/example\n[s1]\ngcode_id: T9\n[s2]\nx: 1\n"); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon);
  h->register_sensor(r.sec("s1"), std::nullopt); h->register_sensor(r.sec("s2"), std::string("B"));   // None reads gcode_id (T9); an explicit id registers B
  KC_CHECK_EQ(h->available_sensors(), (std::vector<std::string>{"s1", "s2"}));
  try { h->register_sensor(r.sec("s2"), std::string("B")); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "G-Code sensor id B already registered"); } }
KC_TEST(io_heaters_ready_and_shells) { IoRig r(kMcu); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon);
  CHECK(!h->has_started()); h->handle_ready(); CHECK(h->has_started());
  try { h->cmd_M105(); CHECK(false); } catch (const ph::kc::NotPortedError& e) { KC_CHECK_EQ(std::string(e.what()), "PrinterHeaters.cmd_M105: plan 4"); }
  try { h->turn_off_all_heaters(); CHECK(false); } catch (const ph::kc::NotPortedError& e) { KC_CHECK_EQ(std::string(e.what()), "PrinterHeaters.turn_off_all_heaters: plan 4"); }
  try { h->wait_for_temperature(nullptr); CHECK(false); } catch (const ph::kc::NotPortedError& e) { KC_CHECK_EQ(std::string(e.what()), "PrinterHeaters._wait_for_temperature: plan 4"); } }   // heaters.py:336, contract 6.3 row heaters
KC_TEST(io_ntcsection_reads_and_registers) {   // `thermistor <name>` of the main config: reads first, then the hit, then add_sensor_factory; the object is None (heaters.py via thermistor.py:87-108)
  IoRig r(std::string(kMcu) + "[thermistor bench3]\ntemperature1: 25\nresistance1: 100000\ntemperature2: 150\nresistance2: 1641.9\ntemperature3: 250\nresistance3: 226.15\n"
    "[thermistor benchbeta]\ntemperature1: 25\nresistance1: 100000\nbeta: 3950\n");
  auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); size_t m = r.mark();
  r.p().load_object(*r.root, "thermistor bench3", Printer::OnMissing::Raise, ph::kc::lbl::Anon); r.p().load_object(*r.root, "thermistor benchbeta", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("thermistor bench3", "thermistor", "<anon>"), e_hit("heaters", "load_config_prefix"), e_load("thermistor benchbeta", "thermistor", "<anon>"), e_hit("heaters", "load_config_prefix")}));
  KC_CHECK_EQ(settings_of(r.tracker, "thermistor bench3"), (std::vector<std::string>{"temperature1=25.0", "resistance1=100000.0", "temperature2=150.0", "resistance2=1641.9", "temperature3=250.0", "resistance3=226.15"}));
  KC_CHECK_EQ(settings_of(r.tracker, "thermistor benchbeta"), (std::vector<std::string>{"temperature1=25.0", "resistance1=100000.0", "beta=3950.0"}));
  KC_CHECK_EQ(h->sensor_factory_names(), (std::vector<std::string>{"bench3", "benchbeta"}));
  CHECK(r.p().registry().contains("thermistor bench3")); KC_CHECK_EQ(std::string(ModuleRegistry::class_of(r.p().registry().entries().back())), "NoneType"); }
KC_TEST(io_ntcsection_bounds) {   // thermistor.py:90-93: temperature minval -273.15, resistance minval 0., beta above 0.
  auto text = [](const char* sec, const char* body) { return std::string("[mcu]\nserial: /dev/example\n[thermistor ") + sec + "]\n" + body; };
  struct B { const char* sec; const char* body; const char* msg; };
  for (B b : {B{"badt", "temperature1: -300\nresistance1: 1\nbeta: 1\n", "Option 'temperature1' in section 'thermistor badt' must have minimum of -273.15"},
              B{"badr", "temperature1: 25\nresistance1: -1\nbeta: 1\n", "Option 'resistance1' in section 'thermistor badr' must have minimum of 0.0"},
              B{"badb", "temperature1: 25\nresistance1: 1\nbeta: 0\n", "Option 'beta' in section 'thermistor badb' must be above 0.0"}}) {
    IoRig r(text(b.sec, b.body)); r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon);
    try { r.p().load_object(*r.root, std::string("thermistor ") + b.sec, Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), b.msg); } } }
