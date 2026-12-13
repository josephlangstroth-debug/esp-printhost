// SPDX-License-Identifier: GPL-3.0-only
// io_verify_* and io_pidcal_* (contract 6.3, F2b 3.3 and 3.4): the verify_heater constructor with its file-mode handler and the pid_calibrate command
// registration, over the io test rig.
#include "../kctest.h"
#include "p3_testenv.h"
#include "test_io_util.h"
#include "../../../src/kc/io/heater_checks.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_core.h>
#include <optional>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

const std::string kMcu = "[mcu]\nserial: /dev/example\n";

}  // namespace

KC_TEST(io_verify_rows_and_settings) { IoRig r(std::string(kMcu) + "[verify_heater heater_bed]\n[verify_heater extruder]\n"); size_t m = r.mark();
  r.p().load_object(*r.root, "verify_heater heater_bed", Printer::OnMissing::Raise, ph::kc::lbl::Anon); r.p().load_object(*r.root, "verify_heater extruder", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("verify_heater heater_bed", "verify_heater", "<anon>"), e_handler("klippy:connect", "HeaterCheck.handle_connect"), e_handler("klippy:shutdown", "HeaterCheck.handle_shutdown"),
    e_load("verify_heater extruder", "verify_heater", "<anon>"), e_handler("klippy:connect", "HeaterCheck.handle_connect"), e_handler("klippy:shutdown", "HeaterCheck.handle_shutdown")}));
  KC_CHECK_EQ(settings_of(r.tracker, "verify_heater heater_bed"), (std::vector<std::string>{"hysteresis=5.0", "max_error=120.0", "heating_gain=2.0", "check_gain_time=60.0"}));
  auto sx = settings_of(r.tracker, "verify_heater extruder"); KC_CHECK_EQ(sx[3], "check_gain_time=20.0"); KC_CHECK_EQ(std::string(r.p().registry().get("verify_heater extruder")->class_label()), "HeaterCheck"); CHECK(!r.p().registry().get("verify_heater extruder")->has_get_status()); }
KC_TEST(io_verify_connect_file_mode) { IoRig r(std::string(kMcu) + "[verify_heater heater_bed]\nhysteresis: -1\n");   // a present value is bound-checked: minval 0.
  try { r.p().load_object(*r.root, "verify_heater heater_bed", Printer::OnMissing::Raise, ph::kc::lbl::Anon); CHECK(false); } catch (const ph::kc::ConfigError& e) { KC_CHECK_EQ(std::string(e.what()), "Option 'hysteresis' in section 'verify_heater heater_bed' must have minimum of 0.0"); }
  CHECK(!r.p().registry().contains("verify_heater heater_bed"));   // the failed load leaves no object
  IoRig q(std::string(kMcu) + "[verify_heater extruder]\n"); auto v = std::static_pointer_cast<HeaterCheck>(q.p().load_object(*q.root, "verify_heater extruder", Printer::OnMissing::Raise, ph::kc::lbl::Anon));
  size_t m = q.mark(); v->handle_connect(); v->handle_shutdown(); KC_CHECK_EQ(q.since(m).size(), 0u); }   // no heaters lookup, no timer row
KC_TEST(io_pidcal_command_row) { IoRig r(kMcu); size_t m = r.mark(); r.p().load_object(*r.root, "pid_calibrate", Printer::OnMissing::Raise, ph::kc::lbl::Anon);
  KC_CHECK_EQ(r.since(m), (std::vector<std::string>{e_load("pid_calibrate", "pid_calibrate", "<anon>"), e_cmd("PID_CALIBRATE", "PIDCalibrate.cmd_PID_CALIBRATE")}));
  CHECK(r.help_of("PID_CALIBRATE") == std::optional<std::string>("Run PID calibration test")); CHECK(!r.p().registry().get("pid_calibrate")->has_get_status()); }
