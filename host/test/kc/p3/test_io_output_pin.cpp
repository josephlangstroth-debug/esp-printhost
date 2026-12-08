// SPDX-License-Identifier: GPL-3.0-only
// io_output_pin_* (contract 6.3, D31, F2b 3.10): output_pin, GCodeRequestQueue and the display machinery rows, over the io test rig.
#include "../kctest.h"
#include "p3_testenv.h"
#include "test_io_util.h"
#include "../../../src/kc/io/output_pin.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_core.h>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

const std::string kMcu = "[mcu]\nserial: /dev/example\n";
const std::string kPin = kMcu + "[output_pin Motor_Power]\npin: PC13\nvalue: 1\n[output_pin Second]\npin: PC14\n";

}  // namespace

KC_TEST(io_output_pin_display_rows) {   // D31: ten rows, in Klipper's order; the tape rows 1036-1170 of the F2b trace
  IoRig r(kPin); size_t m = r.mark(); r.p().load_object(*r.root, "output_pin Motor_Power", Printer::OnMissing::Raise, ph::kc::lbl::Anon); auto t = r.since(m);
  std::vector<std::string> want = {e_load("output_pin Motor_Power", "output_pin", "<anon>"), e_handler("klippy:connect", "GCodeRequestQueue._handle_connect"), e_load("gcode_macro", "gcode_macro", "DisplayTemplate.__init__"),
    e_hit("gcode_macro", "DisplayTemplate.__init__"), e_hit("gcode_macro", "DisplayTemplate.__init__"), e_hit("gcode_macro", "DisplayTemplate.__init__"),
    e_hit("gcode_macro", "DisplayGroup.__init__"), e_hit("gcode_macro", "DisplayGroup.__init__"), e_hit("gcode_macro", "DisplayGroup.__init__"),
    e_add("display_template", "lookup_display_templates"), e_hit("gcode_macro", "PrinterTemplateEvaluator.__init__"), e_add("template_evaluator", "lookup_template_eval"), e_cmd("SET_PIN", "<anon>")};
  KC_CHECK_EQ(t, want);   // one real load, seven hits, two add_object rows between the pin's handler and SET_PIN
  auto& es = r.p().registry().entries();
  const std::string dt_name = es[es.size() - 3].name, dt_class = ModuleRegistry::class_of(es[es.size() - 3]);
  const std::string te_name = es[es.size() - 2].name, te_class = ModuleRegistry::class_of(es[es.size() - 2]), last_name = es.back().name;
  KC_CHECK_EQ(dt_name, "display_template"); KC_CHECK_EQ(dt_class, "PrinterDisplayTemplate");
  KC_CHECK_EQ(te_name, "template_evaluator"); KC_CHECK_EQ(te_class, "PrinterTemplateEvaluator"); KC_CHECK_EQ(last_name, "output_pin Motor_Power");
  size_t m2 = r.mark(); r.p().load_object(*r.root, "output_pin Second", Printer::OnMissing::Raise, ph::kc::lbl::Anon);   // the evaluator exists: only the pin's own rows; SET_PIN is the second value of PIN, no row
  KC_CHECK_EQ(r.since(m2), (std::vector<std::string>{e_load("output_pin Second", "output_pin", "<anon>"), e_handler("klippy:connect", "GCodeRequestQueue._handle_connect")}));
  CHECK(r.help_of("SET_PIN") == std::optional<std::string>("Set the value of an output pin"));
  CHECK(r.p().registry().get("output_pin Motor_Power")->has_get_status()); CHECK(!r.p().registry().get("display_template")->has_get_status()); CHECK(!r.p().registry().get("template_evaluator")->has_get_status());
  auto dt = r.p().lookup_as<PrinterDisplayTemplate>("display_template");   // display.py:168-174 with the default sections of display.cfg: names only, in file order
  KC_CHECK_EQ(dt->template_names(), (std::vector<std::string>{"_heater_temperature", "_fan_speed", "_printing_time", "_print_status"}));
  KC_CHECK_EQ(dt->group_names(), (std::vector<std::string>{"_default_16x4", "_multiextruder_16x4", "_default_20x4"})); }
KC_TEST(io_output_pin_reads_pwm_and_digital) {
  IoRig r(std::string(kMcu) + "[output_pin d]\npin: PC13\nvalue: 1\n[output_pin p]\npwm: True\npin: PC14\nscale: 2\nvalue: 1\n");
  r.p().load_object(*r.root, "output_pin d", Printer::OnMissing::Raise, ph::kc::lbl::Anon); r.p().load_object(*r.root, "output_pin p", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(settings_of(r.tracker, "output_pin d"), (std::vector<std::string>{"pwm=False", "pin='PC13'", "value=1.0", "shutdown_value=0.0"}));
  KC_CHECK_EQ(settings_of(r.tracker, "output_pin p"), (std::vector<std::string>{"pwm=True", "pin='PC14'", "cycle_time=0.1", "hardware_pwm=False", "scale=2.0", "value=1.0", "shutdown_value=0.0"})); }
KC_TEST(io_output_pin_queue_connect) { IoRig r(kPin); r.p().load_object(*r.root, "output_pin Motor_Power", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  auto q = std::static_pointer_cast<PrinterOutputPin>(r.p().registry().get("output_pin Motor_Power"));
  try { q->queue().handle_connect(); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Unknown config object 'toolhead'"); }
  r.p().registry().set("toolhead", std::make_shared<FakeToolHead>()); q->queue().handle_connect();
  try { q->queue().send_async_request(); CHECK(false); } catch (const ph::kc::NotPortedError& e) { KC_CHECK_EQ(std::string(e.what()), "GCodeRequestQueue.send_async_request: plan 4"); }
  // output_pin.py:29-31: a flush while klippy:connect runs (the toolhead flushes the MCU, which calls every flush callback) finds the request queue empty and does nothing:
  // two pins are two callbacks, then a probe callback registered after them (it runs only when neither threw); no E row is written by the flush
  IoRig f(kPin, std::string(ph::kc::testdata::kSkr2DictJson));
  f.p().load_object(*f.root, "output_pin Motor_Power", Printer::OnMissing::Raise, ph::kc::lbl::Anon); f.p().load_object(*f.root, "output_pin Second", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  f.p().registry().set("toolhead", std::make_shared<FakeToolHead>()); f.identify(); f.connect();
  McuModel& fmcu = *f.p().lookup_as<McuModel>("mcu"); int probe_calls = 0;
  fmcu.register_flush_callback([&probe_calls](double, uint64_t) { probe_calls++; });
  size_t fm = f.mark(); std::string thrown;
  try { fmcu.flush_moves(1.0, 0.5); } catch (const std::exception& e) { thrown = e.what(); }
  KC_CHECK_EQ(thrown, std::string()); KC_CHECK_EQ(probe_calls, 1); KC_CHECK_EQ(f.since(fm).size(), 0u); }
KC_TEST(io_output_pin_error_texts) {
  struct B { const char* body; const char* msg; };
  for (B b : {B{"pin: PC13\nvalue: 2\n", "Option 'value' in section 'output_pin e' must have maximum of 1.0"}, B{"pin: PC13\nshutdown_value: -1\n", "Option 'shutdown_value' in section 'output_pin e' must have minimum of 0.0"},
              B{"pwm: True\npin: PC13\ncycle_time: 9\n", "Option 'cycle_time' in section 'output_pin e' must have maximum of 5.0"}}) {
    IoRig r(std::string(kMcu) + "[output_pin e]\n" + b.body);
    try { r.p().load_object(*r.root, "output_pin e", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), b.msg); } } }
