// SPDX-License-Identifier: GPL-3.0-only
// K/extras/heaters.py Heater, ControlBangBang and ControlPID; see heater.h.
#include "heater.h"

#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "ph/cfg/modules.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_io.h>
#include <ph/kc/printer.h>
#include <ph/kc/pynum.h>
#include <ph/kc/status.h>

namespace ph::kc {

namespace {
constexpr double kKelvinToCelsius = -273.15;   // heaters.py:12
constexpr double kMaxHeatTime = 5.0;           // heaters.py:13
constexpr double kPidParamBase = 255.0;        // heaters.py:15
}  // namespace

ControlBangBang::ControlBangBang(Config& config, double heater_max_power) : heater_max_power_(heater_max_power) {
    max_delta_ = as_real(config.getfloat("max_delta", PyVal::real(2.0), std::nullopt, std::nullopt, PyNum::real(0.0)));
}

void ControlBangBang::temperature_update() { throw NotPortedError("ControlBangBang.temperature_update", 4); }
void ControlBangBang::check_busy() { throw NotPortedError("ControlBangBang.check_busy", 4); }

ControlPID::ControlPID(Config& config, double heater_max_power, double smooth_time) : heater_max_power_(heater_max_power), min_deriv_time_(smooth_time) {
    kp_ = as_real(config.getfloat("pid_Kp")) / kPidParamBase;
    ki_ = as_real(config.getfloat("pid_Ki")) / kPidParamBase;
    kd_ = as_real(config.getfloat("pid_Kd")) / kPidParamBase;
    if (ki_ != 0.0) temp_integ_max_ = heater_max_power_ / ki_;
}

void ControlPID::temperature_update() { throw NotPortedError("ControlPID.temperature_update", 4); }
void ControlPID::check_busy() { throw NotPortedError("ControlPID.check_busy", 4); }

HeaterUnit::HeaterUnit(Config& config, std::shared_ptr<TempSensor> sensor) : name_(config.get_name()), sensor_(std::move(sensor)) {
    Printer& printer = config.get_printer();
    std::vector<std::string> words = ph::cfg::py_split_words(name_);
    short_name_ = words.empty() ? std::string() : words.back();
    min_temp_ = as_real(config.getfloat("min_temp", std::nullopt, PyNum::real(kKelvinToCelsius)));
    max_temp_ = as_real(config.getfloat("max_temp", std::nullopt, std::nullopt, std::nullopt, PyNum::real(min_temp_)));
    sensor_->setup_minmax(min_temp_, max_temp_);
    sensor_->setup_callback([this](double, double) { temperature_callback(); });
    pwm_delay_ = sensor_->get_report_time_delta();
    // a default is never bound-checked, so a default of 170. above max_temp passes
    min_extrude_temp_ = as_real(config.getfloat("min_extrude_temp", PyVal::real(170.0), PyNum::real(min_temp_), PyNum::real(max_temp_)));
    can_extrude_ = true;   // heaters.py:39-41: `min_extrude_temp <= 0. or is_fileoutput`, and kc runs only on a file
    max_power_ = as_real(config.getfloat("max_power", PyVal::real(1.0), std::nullopt, PyNum::real(1.0), PyNum::real(0.0)));
    smooth_time_ = as_real(config.getfloat("smooth_time", PyVal::real(1.0), std::nullopt, std::nullopt, PyNum::real(0.0)));
    control_key_ = as_str(config.getchoice("control", {{PyVal::str("watermark"), PyVal::str("watermark")}, {PyVal::str("pid"), PyVal::str("pid")}}));
    if (control_key_ == "pid") pid_ = std::make_unique<ControlPID>(config, max_power_, smooth_time_);
    else bang_bang_ = std::make_unique<ControlBangBang>(config, max_power_);
    std::string heater_pin = as_str(config.get("heater_pin"));
    mcu_pwm_ = std::static_pointer_cast<McuPwm>(printer.pins().setup_pin("pwm", heater_pin));
    double pwm_cycle_time = as_real(config.getfloat("pwm_cycle_time", PyVal::real(0.100), std::nullopt, PyNum::real(pwm_delay_), PyNum::real(0.0)));
    mcu_pwm_->setup_cycle_time(pwm_cycle_time);
    mcu_pwm_->setup_max_duration(kMaxHeatTime);
    printer.load_object(config, "verify_heater " + short_name_, Printer::OnMissing::Raise, lbl::HeaterInit);
    printer.load_object(config, "pid_calibrate", Printer::OnMissing::Raise, lbl::HeaterInit);
    printer.gcode().register_mux_command("SET_HEATER_TEMPERATURE", "HEATER", short_name_, [this](ph::gc::GCodeCommand&) -> ph::gc::Step { cmd_SET_HEATER_TEMPERATURE(); },
                                         std::string("Sets a heater temperature"));
    printer.register_event_handler("klippy:shutdown", lbl::HeaterHandleShutdown, [this](const EventArgs&) { handle_shutdown(); });
}

StatusVal HeaterUnit::get_status(double) {
    StatusVal status = StatusVal::dict();
    status.set("temperature", StatusVal::real(pynum::py_round(smoothed_temp_, 2)));   // numerics_sites.txt row extras/heaters.py:144
    status.set("target", StatusVal::real(target_temp_));
    status.set("power", StatusVal::real(last_pwm_value_));
    return status;
}

void HeaterUnit::set_smoothed_and_pwm(double smoothed_temp, double last_pwm_value) {
    smoothed_temp_ = smoothed_temp;
    last_pwm_value_ = last_pwm_value;
}

// heaters.py:104-110: `degrees and (...)`, so 0. skips the range check; the raise (105-108) is printer.command_error. Python's %-format has no length
// limit (%.1f of 1e300 is 303 characters), so a first snprintf sizes the text; CPython's %.1f prints every NaN as "nan", C prints a sign-bit NaN as
// "-nan", so the sign bit of a NaN is cleared first ("-nan" passes min_temp's minval and max_temp's above: the comparisons are false)
void HeaterUnit::set_temp(double degrees) {
    if (degrees != 0. && (degrees < min_temp_ || degrees > max_temp_)) {
        const auto unsigned_nan = [](double v) { return std::isnan(v) ? std::fabs(v) : v; };
        const double shown = unsigned_nan(degrees), lo = unsigned_nan(min_temp_), hi = unsigned_nan(max_temp_);
        const int n = std::snprintf(nullptr, 0, "Requested temperature (%.1f) out of range (%.1f:%.1f)", shown, lo, hi);
        std::string text(static_cast<size_t>(n) + 1, '\0');
        std::snprintf(&text[0], text.size(), "Requested temperature (%.1f) out of range (%.1f:%.1f)", shown, lo, hi);
        text.resize(static_cast<size_t>(n));
        throw CommandError(text);
    }
    target_temp_ = degrees;
}

void HeaterUnit::set_pwm() { throw NotPortedError("Heater.set_pwm", 4); }
void HeaterUnit::temperature_callback() { throw NotPortedError("Heater.temperature_callback", 4); }
void HeaterUnit::check_busy() { throw NotPortedError("Heater.check_busy", 4); }
void HeaterUnit::handle_shutdown() { throw NotPortedError("Heater._handle_shutdown", 4); }
void HeaterUnit::cmd_SET_HEATER_TEMPERATURE() { throw NotPortedError("Heater.cmd_SET_HEATER_TEMPERATURE", 4); }

}  // namespace ph::kc
