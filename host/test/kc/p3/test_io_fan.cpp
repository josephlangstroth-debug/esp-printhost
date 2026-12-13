// SPDX-License-Identifier: GPL-3.0-only
// io_fan_* (contract 6.3, F2b 3.9): fan, heater_fan and controller_fan constructors and ready handlers, over the io test rig.
#include "../kctest.h"
#include "p3_testenv.h"
#include "test_io_util.h"
#include "../../../src/kc/io/fan.h"
#include "../../../src/kc/io/heaters.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_core.h>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

const std::string kMcu = "[mcu]\nserial: /dev/example\n";
const std::string kBedCfg = kMcu + "[heater_bed]\nheater_pin: PD7\nsensor_type: EPCOS 100K B57560G104F\nsensor_pin: PA1\ncontrol: pid\npid_Kp: 54.0\npid_Ki: 0.8\npid_Kd: 105.0\nmin_temp: 0\nmax_temp: 130\n";

}  // namespace

KC_TEST(io_fan_rows_and_settings) { IoRig r(kBedCfg + std::string("[fan]\npin: PB7\n")); r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); size_t m = r.mark();
  r.p().load_object(*r.root, "fan", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("fan", "fan", "<anon>"), e_handler("klippy:connect", "GCodeRequestQueue._handle_connect"), e_handler("gcode:request_restart", "Fan._handle_request_restart"),
    e_cmd("M106", "PrinterFan.cmd_M106"), e_cmd("M107", "PrinterFan.cmd_M107")}));
  KC_CHECK_EQ(settings_of(r.tracker, "fan"), (std::vector<std::string>{"max_power=1.0", "kick_start_time=0.1", "off_below=0.0", "cycle_time=0.01", "hardware_pwm=False", "shutdown_speed=0.0", "pin='PB7'"}));
  CHECK(!r.help_of("M106")); CHECK(!r.help_of("M107")); CHECK(r.p().registry().get("fan")->has_get_status());
  IoRig u(kBedCfg + std::string("[fan]\npin: PB7\nenable_pin: PB9\n")); u.p().load_object(*u.root, "fan", Printer::OnMissing::Raise, ph::kc::lbl::Anon);   // the enable_pin branch (fan.py:31-34): read after pin
  auto su = settings_of(u.tracker, "fan"); KC_CHECK_EQ(su.size(), 8u); const std::string su6 = su[6], su7 = su[7]; KC_CHECK_EQ(su6, "pin='PB7'"); KC_CHECK_EQ(su7, "enable_pin='PB9'");
  IoRig t(kBedCfg + std::string("[fan]\npin: PB7\ntachometer_pin: PB8\n"));   // fan.py:88-94: the tachometer needs a FrequencyCounter, plan 4
  try { t.p().load_object(*t.root, "fan", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::NotPortedError& e) { KC_CHECK_EQ(std::string(e.what()), "FanTachometer.__init__: plan 4"); } }
KC_TEST(io_fan_heater_fan_rows) { IoRig r(kBedCfg + std::string("[heater_fan hf]\npin: PB6\nheater: heater_bed\n")); r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); size_t m = r.mark();
  r.p().load_object(*r.root, "heater_fan hf", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("heater_fan hf", "heater_fan", "<anon>"), e_hit("heaters", "PrinterHeaterFan.__init__"), e_handler("klippy:ready", "PrinterHeaterFan.handle_ready"),
    e_handler("klippy:connect", "GCodeRequestQueue._handle_connect"), e_handler("gcode:request_restart", "Fan._handle_request_restart")}));
  KC_CHECK_EQ(settings_of(r.tracker, "heater_fan hf"), (std::vector<std::string>{"heater=('heater_bed',)", "heater_temp=50.0", "max_power=1.0", "kick_start_time=0.1", "off_below=0.0", "cycle_time=0.01", "hardware_pwm=False", "shutdown_speed=1.0", "pin='PB6'", "fan_speed=1.0"})); CHECK(r.p().registry().get("heater_fan hf")->has_get_status()); }
KC_TEST(io_fan_controller_rows) { IoRig r(kBedCfg + std::string("[controller_fan cf]\npin: PB5\nidle_speed: 0.3\n")); r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); size_t m = r.mark();
  r.p().load_object(*r.root, "controller_fan cf", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("controller_fan cf", "controller_fan", "<anon>"), e_handler("klippy:ready", "ControllerFan.handle_ready"), e_handler("klippy:connect", "ControllerFan.handle_connect"),
    e_load("stepper_enable", "stepper_enable", "ControllerFan.__init__"), e_hit("heaters", "ControllerFan.__init__"), e_handler("klippy:connect", "GCodeRequestQueue._handle_connect"), e_handler("gcode:request_restart", "Fan._handle_request_restart")}));
  KC_CHECK_EQ(settings_of(r.tracker, "controller_fan cf"), (std::vector<std::string>{"max_power=1.0", "kick_start_time=0.1", "off_below=0.0", "cycle_time=0.01", "hardware_pwm=False", "shutdown_speed=0.0", "pin='PB5'", "fan_speed=1.0", "idle_speed=0.3", "idle_timeout=30", "heater=('extruder',)"})); CHECK(r.p().registry().get("controller_fan cf")->has_get_status()); }
KC_TEST(io_fan_ready_timers) {   // wake = monotonic() (0.0 on the virtual clock) + 0.100 = 0x1.999999999999ap-4 (E rows 761-762 of the old c00 tape)
  IoRig r(kBedCfg + std::string("[heater_fan hf]\npin: PB6\nheater: heater_bed\n[controller_fan cf]\npin: PB5\nheater: heater_bed\n")); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); h->setup_heater(r.sec("heater_bed"), "B");
  auto hf = std::static_pointer_cast<PrinterHeaterFan>(r.p().load_object(*r.root, "heater_fan hf", Printer::OnMissing::Raise, ph::kc::lbl::Anon));
  auto cf = std::static_pointer_cast<ControllerFan>(r.p().load_object(*r.root, "controller_fan cf", Printer::OnMissing::Raise, ph::kc::lbl::Anon)); size_t m = r.mark();
  hf->handle_ready(); cf->handle_ready();
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_timer("register", "PrinterHeaterFan.callback", "0x1.999999999999ap-4"), e_timer("register", "ControllerFan.callback", "0x1.999999999999ap-4")})); }
KC_TEST(io_fan_controller_connect_errors) { IoRig r(kBedCfg + std::string("[controller_fan cf]\npin: PB5\nheater: heater_bed\nstepper: stepper_q\n[controller_fan badh]\npin: PB4\nheater: nope\n[controller_fan allst]\npin: PB3\nheater: heater_bed\n"));
  auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); h->setup_heater(r.sec("heater_bed"), "B");
  r.p().registry().set("stepper_enable", std::make_shared<FakeStepperEnable>(std::vector<std::string>{"stepper_x", "stepper_y"}));
  auto cf = std::static_pointer_cast<ControllerFan>(r.p().load_object(*r.root, "controller_fan cf", Printer::OnMissing::Raise, ph::kc::lbl::Anon));
  try { cf->handle_connect(); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "One or more of these steppers are unknown: ('stepper_q',) (valid steppers are: stepper_x, stepper_y)"); }
  auto bad = std::static_pointer_cast<ControllerFan>(r.p().load_object(*r.root, "controller_fan badh", Printer::OnMissing::Raise, ph::kc::lbl::Anon));
  try { bad->handle_connect(); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Unknown heater 'nope'"); }
  auto all = std::static_pointer_cast<ControllerFan>(r.p().load_object(*r.root, "controller_fan allst", Printer::OnMissing::Raise, ph::kc::lbl::Anon)); size_t m = r.mark();
  all->handle_connect(); KC_CHECK_EQ(r.since(m).size(), 0u); }   // no stepper option (None): stepper_names = all_steppers and return, no error (controller_fan.py:35-37)
