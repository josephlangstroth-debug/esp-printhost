// SPDX-License-Identifier: GPL-3.0-only
// io_heater_* (contract 6.3, F2b 3.1 and 3.2): Heater with the two controls, setup_heater, lookup_heater and heater_bed, over the io test rig.
#include "../kctest.h"
#include "p3_testenv.h"
#include "test_io_util.h"
#include "../../../src/kc/io/heater.h"
#include "../../../src/kc/io/heaters.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_core.h>
#include <optional>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

const std::string kMcu = "[mcu]\nserial: /dev/example\n";
const std::string kBedCfg = kMcu + "[heater_bed]\nheater_pin: PD7\nsensor_type: EPCOS 100K B57560G104F\nsensor_pin: PA1\ncontrol: pid\npid_Kp: 54.0\npid_Ki: 0.8\npid_Kd: 105.0\nmin_temp: 0\nmax_temp: 130\n";

}  // namespace

KC_TEST(io_heater_ctor_reads_and_rows) { IoRig r(kBedCfg); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); h->load_config(*r.root); size_t m = r.mark();
  auto hb = h->setup_heater(r.sec("heater_bed"), "B"); auto t = r.since(m);
  KC_CHECK_EQ(settings_of(r.tracker, "heater_bed"), (std::vector<std::string>{"sensor_type='EPCOS 100K B57560G104F'", "pullup_resistor=4700.0", "inline_resistor=0.0", "sensor_pin='PA1'", "min_temp=0.0", "max_temp=130.0",
    "min_extrude_temp=170.0", "max_power=1.0", "smooth_time=1.0", "control='pid'", "pid_kp=54.0", "pid_ki=0.8", "pid_kd=105.0", "heater_pin='PD7'", "pwm_cycle_time=0.1"}));   // F2b 3.1: 15 options
  std::vector<std::string> tail = {e_load("verify_heater heater_bed", "verify_heater", "Heater.__init__"), e_handler("klippy:connect", "HeaterCheck.handle_connect"), e_handler("klippy:shutdown", "HeaterCheck.handle_shutdown"),
    e_load("pid_calibrate", "pid_calibrate", "Heater.__init__"), e_cmd("PID_CALIBRATE", "PIDCalibrate.cmd_PID_CALIBRATE"), e_cmd("SET_HEATER_TEMPERATURE", "<anon>"), e_handler("klippy:shutdown", "Heater._handle_shutdown")};
  KC_CHECK_EQ(std::vector<std::string>(t.end() - 7, t.end()), tail); KC_CHECK_EQ(hb->get_name(), "heater_bed");
  KC_CHECK_EQ(h->available_heaters(), (std::vector<std::string>{"heater_bed"})); KC_CHECK_EQ(h->lookup_heater("heater_bed").get(), hb.get());
  CHECK(r.help_of("SET_HEATER_TEMPERATURE") == std::optional<std::string>("Sets a heater temperature")); }
KC_TEST(io_heater_control_choices) {   // watermark reads max_delta between control and heater_pin; an invalid key is the choice error
  IoRig w(std::string(kMcu) + "[heater_bed]\nheater_pin: PD7\nsensor_type: EPCOS 100K B57560G104F\nsensor_pin: PA1\ncontrol: watermark\nmin_temp: 0\nmax_temp: 130\n");
  auto h = w.p().load_as<HeatersUnit>(*w.root, "heaters", ph::kc::lbl::Anon); h->setup_heater(w.sec("heater_bed"), "B");
  auto s = settings_of(w.tracker, "heater_bed"); KC_CHECK_EQ(s[9], "control='watermark'"); KC_CHECK_EQ(s[10], "max_delta=2.0"); KC_CHECK_EQ(s[11], "heater_pin='PD7'");
  IoRig b(std::string(kMcu) + "[heater_bed]\nheater_pin: PD7\nsensor_type: EPCOS 100K B57560G104F\nsensor_pin: PA1\ncontrol: foo\nmin_temp: 0\nmax_temp: 130\n");
  try { b.p().load_as<HeatersUnit>(*b.root, "heaters", ph::kc::lbl::Anon)->setup_heater(b.sec("heater_bed"), "B"); CHECK(false); }
  catch (const ph::kc::ConfigError& x) { KC_CHECK_EQ(std::string(x.what()), "Choice 'foo' for option 'control' in section 'heater_bed' is not a valid choice"); } }
KC_TEST(io_heater_error_texts) {
  struct B { const char* extra; const char* msg; };   // each extra line replaces nothing: appended to a valid section (a later line of the same key wins)
  for (B b : {B{"max_power: 2\n", "Option 'max_power' in section 'heater_bed' must have maximum of 1.0"}, B{"pwm_cycle_time: 0.5\n", "Option 'pwm_cycle_time' in section 'heater_bed' must have maximum of 0.3"},
              B{"smooth_time: 0\n", "Option 'smooth_time' in section 'heater_bed' must be above 0.0"}, B{"min_extrude_temp: 200\n", "Option 'min_extrude_temp' in section 'heater_bed' must have maximum of 130.0"}}) {
    IoRig r(std::string(kBedCfg) + b.extra); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon);
    try { h->setup_heater(r.sec("heater_bed"), "B"); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), b.msg); } } }
KC_TEST(io_heater_lookup_and_duplicate) { IoRig r(kBedCfg); auto h = r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon); h->setup_heater(r.sec("heater_bed"), "B");
  try { h->setup_heater(r.sec("heater_bed"), "B2"); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Heater heater_bed already registered"); }
  try { h->lookup_heater("zz"); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Unknown heater 'zz'"); } }
KC_TEST(io_heater_bed_rows_objects) { IoRig r(kBedCfg); size_t m = r.mark(); r.p().load_object(*r.root, "heater_bed", Printer::OnMissing::Raise, ph::kc::lbl::Anon); auto t = r.since(m);
  KC_CHECK_EQ(t[0], e_load("heater_bed", "heater_bed", "<anon>")); KC_CHECK_EQ(t[1], e_load("heaters", "heaters", "PrinterHeaterBed.__init__"));
  KC_CHECK_EQ(t[t.size() - 2], e_cmd("M140", "PrinterHeaterBed.cmd_M140")); KC_CHECK_EQ(t[t.size() - 1], e_cmd("M190", "PrinterHeaterBed.cmd_M190"));
  auto& es = r.p().registry().entries(); KC_CHECK_EQ(es[es.size() - 3].name, "verify_heater heater_bed"); KC_CHECK_EQ(es[es.size() - 2].name, "pid_calibrate"); KC_CHECK_EQ(es.back().name, "heater_bed");
  KC_CHECK_EQ(std::string(ModuleRegistry::class_of(es.back())), "PrinterHeaterBed");
  CHECK(!r.help_of("M140")); CHECK(!r.help_of("M190")); CHECK(r.p().registry().get("heater_bed")->has_get_status()); }   // heater_bed.py:12 aliases get_status
KC_TEST(io_heater_shells_not_ported) { IoRig r(kBedCfg); auto hb = std::static_pointer_cast<HeaterUnit>(r.p().load_as<HeatersUnit>(*r.root, "heaters", ph::kc::lbl::Anon)->setup_heater(r.sec("heater_bed"), "B"));
  try { hb->check_busy(); CHECK(false); } catch (const ph::kc::NotPortedError& e) { KC_CHECK_EQ(std::string(e.what()), "Heater.check_busy: plan 4"); }
  // the values the constructor read: the sensor's report time is the pwm delay, the PID gains are divided by 255. and the integral bound is max_power / Ki
  KC_CHECK_EQ(hb->min_temp(), 0.0); KC_CHECK_EQ(hb->max_temp(), 130.0); KC_CHECK_EQ(hb->get_pwm_delay(), 0.300); KC_CHECK_EQ(hb->min_extrude_temp(), 170.0); CHECK(hb->can_extrude());
  KC_CHECK_EQ(hb->get_max_power(), 1.0); KC_CHECK_EQ(hb->get_smooth_time(), 1.0); KC_CHECK_EQ(hb->short_name(), "heater_bed"); KC_CHECK_EQ(hb->control_key(), "pid");
  CHECK(hb->bang_bang() == nullptr); const ControlPID* pid = hb->pid(); CHECK(pid != nullptr);
  if (pid) { KC_CHECK_EQ(pid->kp(), 54.0 / 255.0); KC_CHECK_EQ(pid->ki(), 0.8 / 255.0); KC_CHECK_EQ(pid->kd(), 105.0 / 255.0); KC_CHECK_EQ(pid->min_deriv_time(), 1.0); KC_CHECK_EQ(pid->temp_integ_max(), 1.0 / (0.8 / 255.0)); } }
