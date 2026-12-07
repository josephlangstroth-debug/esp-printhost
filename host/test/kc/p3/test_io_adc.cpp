// SPDX-License-Identifier: GPL-3.0-only
// io_adc_* (contract 6.3, F2b 3.5 and 3.6): the ADC temperature sensor, its diagnostics helper, query_adc and the creation of a thermistor sensor
// (thermistor.py PrinterThermistor), over the io test rig.
#include "../kctest.h"
#include "p3_testenv.h"
#include "test_io_util.h"
#include "../../../src/kc/io/adc_temperature.h"
#include "../../../src/kc/io/heaters.h"
#include "../../../src/kc/io/thermistor.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_core.h>
#include <optional>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

const std::string kMcu = "[mcu]\nserial: /dev/example\n";
const std::string kBed = kMcu + "[probe_s]\nsensor_type: EPCOS 100K B57560G104F\nsensor_pin: PA1\n";

}  // namespace

KC_TEST(io_adc_thermistor_sensor_rows_settings) { IoRig r(kBed); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); h->load_config(*r.root); size_t m = r.mark();
  auto s = std::static_pointer_cast<PrinterADCtoTemperature>(h->setup_sensor(r.sec("probe_s")));
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("query_adc", "query_adc", "HelperTemperatureDiagnostics.__init__"), e_cmd("QUERY_ADC", "QueryADC.cmd_QUERY_ADC"), e_hit("error_mcu", "HelperTemperatureDiagnostics.__init__")}));
  KC_CHECK_EQ(settings_of(r.tracker, "probe_s"), (std::vector<std::string>{"sensor_type='EPCOS 100K B57560G104F'", "pullup_resistor=4700.0", "inline_resistor=0.0", "sensor_pin='PA1'"}));
  s->setup_minmax(0.0, 130.0); KC_CHECK_BITS_EQ(s->adc_range().first, 0x1.77435f999a5e2p-2); KC_CHECK_BITS_EQ(s->adc_range().second, 0x1.f8d8034d3f359p-1); KC_CHECK_BITS_EQ(s->get_report_time_delta(), 0.3);
  KC_CHECK_BITS_EQ(s->adc_range().first * (8 * 4095.0), 12005.489936119076); KC_CHECK_BITS_EQ(s->adc_range().second * (8 * 4095.0), 32302.115039980134);   // the floats McuAdc turns into 12005 and 32303 (mcu_adc_thermistor_clamps pins that half)
  auto q = r.p().lookup_as<QueryADC>("query_adc"); KC_CHECK_EQ(q->adc_names(), (std::vector<std::string>{"probe_s"})); }
KC_TEST(io_adc_beta_sensor) { IoRig r(std::string(kMcu) + "[probe_b]\nsensor_type: Honeywell 100K 135-104LAG-J01\nsensor_pin: PA2\n"); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon);
  auto s = std::static_pointer_cast<PrinterADCtoTemperature>(h->setup_sensor(r.sec("probe_b"))); s->setup_minmax(0.0, 300.0);
  CHECK(s->adc_range().first > 0.0 && s->adc_range().first < s->adc_range().second && s->adc_range().second < 1.0);
  Thermistor t(4700.0, 0.0);   // thermistor.py calc_temp is a shell until plan 4 (contract 6.3)
  try { t.calc_temp(0.5); CHECK(false); } catch (const ph::kc::NotPortedError& e) { KC_CHECK_EQ(std::string(e.what()), "Thermistor.calc_temp: plan 4"); } }
KC_TEST(io_adc_query_command_row) { IoRig r(kMcu); size_t m = r.mark(); r.p().load_as<QueryADC>(*r.root, "query_adc", ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("query_adc", "query_adc", "<anon>"), e_cmd("QUERY_ADC", "QueryADC.cmd_QUERY_ADC")}));
  CHECK(r.help_of("QUERY_ADC") == std::optional<std::string>("Report the last value of an analog pin")); CHECK(!r.p().lookup_as<QueryADC>("query_adc")->has_get_status());   // query_adc.py has no get_status
  try { r.p().lookup_as<QueryADC>("query_adc")->cmd_QUERY_ADC(); CHECK(false); } catch (const ph::kc::NotPortedError& e) { KC_CHECK_EQ(std::string(e.what()), "QueryADC.cmd_QUERY_ADC: plan 4"); } }
KC_TEST(io_adc_error_texts) { IoRig r(std::string(kMcu) + "[probe_z]\nsensor_type: EPCOS 100K B57560G104F\nsensor_pin: PA1\npullup_resistor: 0\n[probe_i]\nsensor_type: EPCOS 100K B57560G104F\nsensor_pin: PA1\ninline_resistor: -1\n");
  auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon);
  try { h->setup_sensor(r.sec("probe_z")); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Option 'pullup_resistor' in section 'probe_z' must be above 0.0"); }
  try { h->setup_sensor(r.sec("probe_i")); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Option 'inline_resistor' in section 'probe_i' must have minimum of 0.0"); } }
