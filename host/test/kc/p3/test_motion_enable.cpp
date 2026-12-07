// SPDX-License-Identifier: GPL-3.0-only
// Motion N.3 (contract 4.17; F2a 4.4; K/extras/stepper_enable.py:11-135): StepperEnableImpl, the enable lines of the steppers. Unit prefix motion_enable_.
#include "../kctest.h"
#include "motion_testenv.h"
#include "../../../src/kc/motion/stepper_enable_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <memory>
#include <string>
#include <typeinfo>
#include <vector>

using namespace ph::kc;

namespace {

// the unit of the row `stepper_enable`, loaded as the section loop of Printer._read_config does
std::shared_ptr<StepperEnableImpl> load_enable(MotionFixture& f) {
  ModulePtr m = f.printer->load_object(f.root, "stepper_enable", Printer::OnMissing::Raise, lbl::PrinterReadConfig);
  return std::dynamic_pointer_cast<StepperEnableImpl>(m);
}

// a stepper on the pins of kStepperX or kStepperY (N.2: steps per rotation 12800 = 200 full steps and 64 microsteps)
std::unique_ptr<McuStepperImpl> make_stepper(MotionFixture& f, const std::string& name, const std::string& step, const std::string& dir, double rotation_distance) {
  KcPinParams& sp = f.printer->pins().lookup_pin(step, true); KcPinParams& dp = f.printer->pins().lookup_pin(dir, true);
  return std::make_unique<McuStepperImpl>(*f.printer, name, sp, dp, rotation_distance, 12800.0, std::nullopt);
}

std::string replace_first(std::string text, const std::string& from, const std::string& to) {
  size_t at = text.find(from);
  if (at != std::string::npos) text.replace(at, from.size(), to);
  return text;
}

}  // namespace

KC_TEST(motion_enable_constructor_rows) {   // F2a 4.4 listing T#3321-3326 (the load row is the test's own by)
  MotionFixture f(kMcu); size_t n0 = f.rows().size();
  std::shared_ptr<StepperEnableImpl> en = load_enable(f); CHECK(en != nullptr);
  KC_CHECK_EQ(evs(delta(f, n0)), (std::vector<std::string>{"load_object|stepper_enable|Printer._read_config", "event_handler|gcode:request_restart|PrinterStepperEnable._handle_request_restart",
      "gcode_cmd|M18|PrinterStepperEnable.cmd_M18", "gcode_cmd|M84|PrinterStepperEnable.cmd_M18", "gcode_cmd|SET_STEPPER_ENABLE|PrinterStepperEnable.cmd_SET_STEPPER_ENABLE"}));
  // the help rule: only SET_STEPPER_ENABLE passes a desc
  f.printer->gcode().registry().set_ready(true);
  const auto& reg = f.printer->gcode().registry();
  CHECK(reg.find("M18") != nullptr && !reg.find("M18")->help.has_value());
  CHECK(reg.find("M84") != nullptr && !reg.find("M84")->help.has_value());
  CHECK(reg.find("SET_STEPPER_ENABLE") != nullptr && reg.find("SET_STEPPER_ENABLE")->help.has_value());
  KC_CHECK_EQ(reg.find("SET_STEPPER_ENABLE")->help.value_or(""), std::string("Enable/disable individual stepper by name"));
  CHECK(en->has_get_status()); KC_CHECK_EQ(std::string(en->class_label()), std::string("PrinterStepperEnable"));
  // the event handler is a shell of plan 3
  KC_CHECK_EQ(what_of([&] { f.printer->send_event("gcode:request_restart"); }), std::string("PrinterStepperEnable._handle_request_restart: plan 3"));
}

KC_TEST(motion_enable_register_stepper_dedicated) {   // F2a 4.4: a dedicated pin gets its digital_out and its oid at connect
  MotionFixture f(kMcu + kStepperX); std::shared_ptr<StepperEnableImpl> en = load_enable(f);
  std::unique_ptr<McuStepperImpl> x = make_stepper(f, "stepper_x", "PE2", "!PE3", 40.0);
  Config xc = f.root.getsection("stepper_x"); en->register_stepper(xc, *x);
  KC_CHECK_EQ(acc(f, "stepper_x"), (std::vector<std::string>{"enable_pin='!PE4'"}));
  EnableTracking& line = en->lookup_enable("stepper_x");
  CHECK(line.has_dedicated_enable()); CHECK(!line.is_motor_enabled());
  KC_CHECK_EQ(x->active_callback_count(), (size_t)1);   // stepper_enable.py:53: motor_enable is the stepper's active callback
  f.identify(); f.connect();
  int stepper_at = sent_index(f.mcu(), "config_stepper oid=0 step_pin=PE2 dir_pin=PE3 invert_step=0 step_pulse_ticks=336");
  int enable_at = sent_index(f.mcu(), "config_digital_out oid=1 pin=PE4 value=1 default_value=1 max_duration=0");
  CHECK(stepper_at >= 0); CHECK(enable_at >= 0); CHECK(stepper_at < enable_at);
}

KC_TEST(motion_enable_shared_pin) {   // K/extras/stepper_enable.py:35-38: the second user of a pin reuses the line and clears is_dedicated on the shared object
  MotionFixture f(kMcu + kStepperX + replace_first(kStepperY, "enable_pin: !PE7", "enable_pin: !PE4")); std::shared_ptr<StepperEnableImpl> en = load_enable(f);
  std::unique_ptr<McuStepperImpl> x = make_stepper(f, "stepper_x", "PE2", "!PE3", 40.0); std::unique_ptr<McuStepperImpl> y = make_stepper(f, "stepper_y", "PE5", "!PE6", 40.0);
  Config xc = f.root.getsection("stepper_x"); Config yc = f.root.getsection("stepper_y");
  en->register_stepper(xc, *x);
  CHECK(en->lookup_enable("stepper_x").has_dedicated_enable());
  en->register_stepper(yc, *y);
  CHECK(!en->lookup_enable("stepper_x").has_dedicated_enable()); CHECK(!en->lookup_enable("stepper_y").has_dedicated_enable());
  KC_CHECK_EQ(acc(f, "stepper_y"), (std::vector<std::string>{"enable_pin='!PE4'"}));
  f.identify(); f.connect();
  CHECK(sent_index(f.mcu(), "config_digital_out oid=2 pin=PE4 value=1 default_value=1 max_duration=0") >= 0);
  CHECK(sent_index(f.mcu(), "config_digital_out oid=3 pin=PE4 value=1 default_value=1 max_duration=0") < 0);
  int digital_outs = 0;   // the line is sent once: one digital_out among the config lines, none for the second user
  for (int oid = 0; oid < 8; oid++)
    if (sent_index(f.mcu(), "config_digital_out oid=" + std::to_string(oid) + " pin=PE4 value=1 default_value=1 max_duration=0") >= 0) digital_outs++;
  KC_CHECK_EQ(digital_outs, 1);
}

KC_TEST(motion_enable_no_pin_and_lookup_errors) {   // stepper_enable.py:27-31, 128-134
  MotionFixture f(kMcu + replace_first(kStepperX, "enable_pin: !PE4\n", "") + kStepperY); std::shared_ptr<StepperEnableImpl> en = load_enable(f);
  std::unique_ptr<McuStepperImpl> x = make_stepper(f, "stepper_x", "PE2", "!PE3", 40.0); std::unique_ptr<McuStepperImpl> y = make_stepper(f, "stepper_y", "PE5", "!PE6", 40.0);
  Config xc = f.root.getsection("stepper_x"); Config yc = f.root.getsection("stepper_y");
  en->register_stepper(xc, *x);
  CHECK(acc(f, "stepper_x").empty());   // a None default is not recorded
  CHECK(!en->lookup_enable("stepper_x").has_dedicated_enable()); CHECK(!en->lookup_enable("stepper_x").is_motor_enabled());
  en->register_stepper(yc, *y);
  KC_CHECK_EQ(en->get_steppers(), (std::vector<std::string>{"stepper_x", "stepper_y"}));
  CHECK(en->lookup_enable("stepper_y").has_dedicated_enable());
  KC_CHECK_EQ(what_of([&] { en->lookup_enable("nope"); }), std::string("Unknown stepper 'nope'"));
  bool is_config_error = false;
  try { en->lookup_enable("nope"); } catch (const ConfigError&) { is_config_error = true; } catch (const std::exception&) {}
  CHECK(is_config_error);
  KC_CHECK_EQ(what_of([&] { en->lookup_enable("stepper_x").register_state_callback([](double, bool) {}); }), std::string());
  // the motor callbacks run after the cut: shells of plan 3
  KC_CHECK_EQ(what_of([&] { static_cast<EnableTrackingImpl&>(en->lookup_enable("stepper_x")).motor_enable(0.); }), std::string("EnableTracking.motor_enable: plan 3"));
  KC_CHECK_EQ(what_of([&] { static_cast<EnableTrackingImpl&>(en->lookup_enable("stepper_x")).motor_disable(0.); }), std::string("EnableTracking.motor_disable: plan 3"));
  KC_CHECK_EQ(what_of([&] { en->motor_off(); }), std::string("PrinterStepperEnable.motor_off: plan 3"));
}
