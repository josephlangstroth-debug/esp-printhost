// SPDX-License-Identifier: GPL-3.0-only
// io_adxl_* (contract 6.3, F2b 3.12): adxl345 with its SPI helper and the bus name resolution, over the io test rig.
#include "../kctest.h"
#include "../golden/skr2_dict.h"
#include "p3_testenv.h"
#include "test_io_util.h"
#include "../../../src/kc/io/adxl345.h"
#include "../../../src/kc/io/spi_bus.h"
#include <ph/kc/cmdenc.h>
#include <ph/kc/dictionary.h>
#include <ph/kc/errors.h>
#include <ph/kc/labels_core.h>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace ph::kc;

namespace {

const std::string kMcu = "[mcu]\nserial: /dev/example\n";
const std::string kAdxl = kMcu + "[adxl345 controlboard]\ncs_pin: PB12\nspi_bus: spi2\n";

}  // namespace

KC_TEST(io_adxl_rows_oids_settings) { IoRig r(kAdxl); auto wh = std::make_shared<FakeWebHooks>(); r.p().registry().set("webhooks", wh); size_t m = r.mark();
  r.p().load_object(*r.root, "adxl345 controlboard", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("adxl345 controlboard", "adxl345", "<anon>"), e_cmd("ACCELEROMETER_MEASURE", "<anon>"), e_cmd("ACCELEROMETER_QUERY", "<anon>"), e_cmd("ACCELEROMETER_DEBUG_READ", "<anon>"), e_cmd("ACCELEROMETER_DEBUG_WRITE", "<anon>")}));
  KC_CHECK_EQ(settings_of(r.tracker, "adxl345 controlboard"), (std::vector<std::string>{"axes_map=('x', 'y', 'z')", "rate=3200", "cs_pin='PB12'", "spi_speed=5000000", "spi_bus='spi2'"}));
  auto calls = wh->mux_calls(); KC_CHECK_EQ(calls.size(), 1u); KC_CHECK_EQ(calls[0], std::string("adxl345/dump_adxl345 sensor controlboard"));
  KC_CHECK_EQ(r.p().lookup_as<McuModel>("mcu")->create_oid(), 2);   // SPI took oid 0 and the ADXL oid 1 in the constructors
  KC_CHECK_EQ(std::string(r.p().registry().get("adxl345 controlboard")->class_label()), "ADXL345"); CHECK(!r.p().registry().get("adxl345 controlboard")->has_get_status());   // adxl345.py has no get_status
  CHECK(r.help_of("ACCELEROMETER_MEASURE") == std::optional<std::string>("Start/stop accelerometer")); CHECK(r.help_of("ACCELEROMETER_QUERY") == std::optional<std::string>("Query accelerometer for the current values"));
  CHECK(r.help_of("ACCELEROMETER_DEBUG_READ") == std::optional<std::string>("Query register (for debugging)")); CHECK(r.help_of("ACCELEROMETER_DEBUG_WRITE") == std::optional<std::string>("Set register (for debugging)"));
  auto build = [&](const std::string& dict) {   // the config callbacks: a rig with a dictionary, the ADXL loaded, then identify() and connect() run the SPI's and the ADXL's build_config
    IoRig q(kAdxl, dict); q.p().registry().set("webhooks", std::make_shared<FakeWebHooks>());
    q.p().load_object(*q.root, "adxl345 controlboard", Printer::OnMissing::Raise, ph::kc::lbl::Anon); q.identify(); q.connect(); };
  build(std::string(ph::kc::testdata::kSkr2DictJson));   // the skr2 dictionary: the two lookups find their commands, no throw
  struct G { const char* gone; const char* msg; };   // each command erased in turn by skr2_without of test_io_util.h (an io file never includes mcu_testenv.h)
  for (G g : {G{"query_adxl345 oid=%c rest_ticks=%u", "mcu 'mcu': Unknown command: query_adxl345"}, G{"query_adxl345_status oid=%c", "mcu 'mcu': Unknown command: query_adxl345_status"}}) {
    try { build(skr2_without(g.gone)); CHECK(false); } catch (const ph::kc::ProtocolError& x) { KC_CHECK_EQ(std::string(x.what()), std::string(g.msg)); } }
}
KC_TEST(io_adxl_axes_map_and_rate) {
  IoRig r(std::string(kMcu) + "[adxl345 a]\ncs_pin: PB12\n[adxl345 b]\ncs_pin: PB12\naxes_map: x, q, z\n[adxl345 c]\ncs_pin: PB12\nrate: 3201\n"); r.p().registry().set("webhooks", std::make_shared<FakeWebHooks>());
  auto am = read_axes_map(r.sec("adxl345 a"), 0x1.281516a55df2fp+5, 0x1.281516a55df2fp+5, 0x1.32702dd2a1222p+5);   // SCALE_XY, SCALE_Z of F2b 3.12
  KC_CHECK_EQ(am.size(), 3u); KC_CHECK_EQ(am[0].first, 0); KC_CHECK_EQ(am[2].first, 2); KC_CHECK_BITS_EQ(am[2].second, 0x1.32702dd2a1222p+5);
  try { r.p().load_object(*r.root, "adxl345 b", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Invalid axes_map parameter"); }
  try { r.p().load_object(*r.root, "adxl345 c", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Invalid rate parameter: 3201"); }
  IoRig s(std::string(kMcu) + "[mcu rpi]\nserial: /tmp/klipper_host_mcu\n[adxl345 d]\ncs_pin: PB12\nspi_software_miso_pin: rpi:gpio5\nspi_software_mosi_pin: PB14\nspi_software_sclk_pin: PB13\n[adxl345 e]\ncs_pin: PB11\nspi_software_sclk_pin: PB13\n");
  s.p().registry().set("webhooks", std::make_shared<FakeWebHooks>());   // the software-SPI branch (bus.py:121-134): the three pins are read in the order miso, mosi, sclk
  try { s.p().load_object(*s.root, "adxl345 d", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::PinError& x) { KC_CHECK_EQ(std::string(x.what()), "adxl345 d: spi pins must be on same mcu"); }
  try { s.p().load_object(*s.root, "adxl345 e", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& x) { KC_CHECK_EQ(std::string(x.what()), "Option 'spi_software_miso_pin' in section 'adxl345 e' must be specified"); }
  // cs_pin None (bus.py:113-119, early review EF1): reset_pin_sharing erases the record that the lookup returned and the chip is still read from it, so the sanitized unit run covers the branch; no pin: config_spi_without_cs
  IoRig n(std::string(kMcu) + "[adxl345 n]\ncs_pin: None\nspi_bus: spi2\n", std::string(ph::kc::testdata::kSkr2DictJson)); n.p().registry().set("webhooks", std::make_shared<FakeWebHooks>());
  n.p().load_object(*n.root, "adxl345 n", Printer::OnMissing::Raise, ph::kc::lbl::Anon); n.identify(); n.connect();
  McuModel& nm = *n.p().lookup_as<McuModel>("mcu"); std::vector<uint8_t> want; std::string err; CHECK(CommandEncoder(nm.dictionary()).create_command("config_spi_without_cs oid=0", want, &err)); bool seen = false;
  for (const auto& rec : nm.sink().records()) { if (rec.msg.bytes == want) seen = true; }
  CHECK(seen); }
KC_TEST(io_adxl_bus_resolution) {   // skr2: spi_bus = {spi1:1, spi1a:2, spi2:0, spi2a:3, spi3:4, spi3a:5, spi4:6}, BUS_PINS_spi2 = "PB14,PB15,PB13" (F2b 3.12)
  Dictionary d; std::string err; CHECK(d.load_json(ph::kc::testdata::kSkr2DictJson, &err)); ph::cfg::PinResolver pr;
  KC_CHECK_EQ(resolve_bus_name(d, "mcu", pr, "spi_bus", std::string("spi2")), "spi2");
  KC_CHECK_EQ(pr.reserved().size(), 3u); KC_CHECK_EQ(pr.reserved().at("PB14"), "spi2"); KC_CHECK_EQ(pr.reserved().at("PB15"), "spi2"); KC_CHECK_EQ(pr.reserved().at("PB13"), "spi2");
  ph::cfg::PinResolver p2; KC_CHECK_EQ(resolve_bus_name(d, "mcu", p2, "spi_bus", std::nullopt), "spi2");   // no bus: the key whose value is 0
  try { resolve_bus_name(d, "mcu", p2, "spi_bus", std::string("spi9")); CHECK(false); } catch (const ph::kc::PinError& e) { KC_CHECK_EQ(std::string(e.what()), "Unknown spi_bus 'spi9'"); }
  KC_CHECK_EQ(resolve_bus_name(d, "mcu", p2, "no_such_param", std::string("x")), "x"); }   // an enumeration that does not exist: the bus as given (bus.py:11-14)
