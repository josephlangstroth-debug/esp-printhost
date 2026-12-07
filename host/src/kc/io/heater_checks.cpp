// SPDX-License-Identifier: GPL-3.0-only
// K/extras/verify_heater.py and K/extras/pid_calibrate.py; see heater_checks.h.
#include "heater_checks.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <ph/cfg/modules.h>
#include <ph/kc/errors.h>
#include <ph/kc/labels_io.h>
#include <ph/kc/printer.h>

namespace ph::kc {

namespace {
constexpr double kBedGainTime = 60.0;    // verify_heater.py:25-28
constexpr double kOtherGainTime = 20.0;
constexpr const char* kBedName = "heater_bed";
}  // namespace

HeaterCheck::HeaterCheck(Config& config) {
    Printer& printer = config.get_printer();
    printer.register_event_handler("klippy:connect", lbl::HeaterCheckHandleConnect, [this](const EventArgs&) { handle_connect(); });
    printer.register_event_handler("klippy:shutdown", lbl::HeaterCheckHandleShutdown, [this](const EventArgs&) { handle_shutdown(); });
    std::vector<std::string> words = ph::cfg::py_split_words(config.get_name());
    heater_name_ = words.size() > 1 ? words[1] : std::string();
    hysteresis_ = as_real(config.getfloat("hysteresis", PyVal::real(5.0), PyNum::real(0.0)));
    max_error_ = as_real(config.getfloat("max_error", PyVal::real(120.0), PyNum::real(0.0)));
    heating_gain_ = as_real(config.getfloat("heating_gain", PyVal::real(2.0), std::nullopt, std::nullopt, PyNum::real(0.0)));
    double default_gain_time = heater_name_ == kBedName ? kBedGainTime : kOtherGainTime;
    check_gain_time_ = as_real(config.getfloat("check_gain_time", PyVal::real(default_gain_time), PyNum::real(1.0)));
}

// verify_heater.py:35-37: the debugoutput start argument is set in file mode, so the method returns before it looks up the heater or registers the timer
void HeaterCheck::handle_connect() {}

void HeaterCheck::handle_shutdown() {
    if (have_timer_) throw NotPortedError("HeaterCheck.handle_shutdown", 4);
}

void HeaterCheck::check_event() { throw NotPortedError("HeaterCheck.check_event", 4); }

void HeaterCheck::heater_fault() { throw NotPortedError("HeaterCheck.heater_fault", 4); }

ModulePtr heater_check_load_config_prefix(Printer&, Config& config) { return std::make_shared<HeaterCheck>(config); }

PIDCalibrate::PIDCalibrate(Config& config) {
    config.get_printer().gcode().register_command("PID_CALIBRATE", lbl::PIDCalibrateCmdPIDCALIBRATE, [this](ph::gc::GCodeCommand&) -> ph::gc::Step { cmd_PID_CALIBRATE(); },
                                                  false, std::string("Run PID calibration test"));
}

void PIDCalibrate::cmd_PID_CALIBRATE() { throw NotPortedError("PIDCalibrate.cmd_PID_CALIBRATE", 4); }

ModulePtr pid_calibrate_load_config(Printer&, Config& config) { return std::make_shared<PIDCalibrate>(config); }

}  // namespace ph::kc
