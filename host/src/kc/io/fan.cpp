// SPDX-License-Identifier: GPL-3.0-only
// K/extras/fan.py, K/extras/heater_fan.py and K/extras/controller_fan.py; see fan.h.
#include "fan.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/errors.h>
#include <ph/kc/labels_io.h>
#include <ph/kc/printer.h>
#include "heaters.h"
#include "output_pin.h"

namespace ph::kc {

namespace {
constexpr double kPinMinTime = 0.100;   // heater_fan.py:8 and controller_fan.py:8

// getlist("heater", ("extruder",)): the default is a tuple, so a present value and the default both come back as a tuple of names
std::vector<std::string> read_heater_names(Config& config) {
    PyVal v = config.getlist("heater", PyVal::tuple({PyVal::str("extruder")}));
    std::vector<std::string> names;
    for (const PyVal& item : as_list(v)) names.push_back(as_str(item));
    return names;
}

std::vector<std::shared_ptr<Heater>> lookup_heaters(Printer& printer, const std::vector<std::string>& names) {
    std::shared_ptr<HeatersUnit> pheaters = printer.lookup_as<HeatersUnit>("heaters");
    std::vector<std::shared_ptr<Heater>> heaters;
    for (const std::string& n : names) heaters.push_back(pheaters->lookup_heater(n));
    return heaters;
}
}  // namespace

Fan::Fan(Config& config, double default_shutdown_speed) {
    Printer& printer = config.get_printer();
    max_power_ = as_real(config.getfloat("max_power", PyVal::real(1.0), std::nullopt, PyNum::real(1.0), PyNum::real(0.0)));
    kick_start_time_ = as_real(config.getfloat("kick_start_time", PyVal::real(0.1), PyNum::real(0.0)));
    off_below_ = as_real(config.getfloat("off_below", PyVal::real(0.0), PyNum::real(0.0), PyNum::real(1.0)));
    double cycle_time = as_real(config.getfloat("cycle_time", PyVal::real(0.010), std::nullopt, std::nullopt, PyNum::real(0.0)));
    bool hardware_pwm = as_bool(config.getboolean("hardware_pwm", PyVal::boolean(false)));
    double shutdown_speed = as_real(config.getfloat("shutdown_speed", PyVal::real(default_shutdown_speed), PyNum::real(0.0), PyNum::real(1.0)));
    ChipRegistry& ppins = printer.pins();
    std::string pin = as_str(config.get("pin"));
    mcu_fan_ = std::static_pointer_cast<McuPwm>(ppins.setup_pin("pwm", pin));
    mcu_fan_->setup_max_duration(0.0);
    mcu_fan_->setup_cycle_time(cycle_time, hardware_pwm);
    double shutdown_power = std::max(0.0, std::min(max_power_, shutdown_speed));
    mcu_fan_->setup_start_value(0.0, shutdown_power);

    PyVal enable_pin = config.get("enable_pin", PyVal::none());
    if (!is_none(enable_pin)) {
        enable_pin_ = std::static_pointer_cast<McuDigitalOut>(ppins.setup_pin("digital_out", as_str(enable_pin)));
        enable_pin_->setup_max_duration(0.0);
    }

    gcrq_ = std::make_unique<GCodeRequestQueue>(config, mcu_fan_->get_mcu());

    // FanTachometer.__init__ (fan.py:84-94): the pin is read; a configured tachometer needs the FrequencyCounter of plan 4
    PyVal tachometer_pin = config.get("tachometer_pin", PyVal::none());
    if (!is_none(tachometer_pin)) throw NotPortedError("FanTachometer.__init__", 4);

    printer.register_event_handler("gcode:request_restart", lbl::FanHandleRequestRestart, [this](const EventArgs&) { handle_request_restart(); });
}

Fan::~Fan() = default;   // out of line: GCodeRequestQueue is complete here

void Fan::apply_speed() { throw NotPortedError("Fan._apply_speed", 4); }
void Fan::handle_request_restart() { throw NotPortedError("Fan._handle_request_restart", 4); }

PrinterFan::PrinterFan(Config& config) {
    fan_ = std::make_unique<Fan>(config, 0.0);
    GCodeDispatch& gcode = config.get_printer().gcode();
    gcode.register_command("M106", lbl::PrinterFanCmdM106, [this](ph::gc::GCodeCommand&) -> ph::gc::Step { cmd_M106(); });
    gcode.register_command("M107", lbl::PrinterFanCmdM107, [this](ph::gc::GCodeCommand&) -> ph::gc::Step { cmd_M107(); });
}

void PrinterFan::cmd_M106() { throw NotPortedError("PrinterFan.cmd_M106", 4); }
void PrinterFan::cmd_M107() { throw NotPortedError("PrinterFan.cmd_M107", 4); }

PrinterHeaterFan::PrinterHeaterFan(Config& config) : printer_(config.get_printer()) {
    printer_.load_as<HeatersUnit>(config, "heaters", lbl::PrinterHeaterFanInit);
    printer_.register_event_handler("klippy:ready", lbl::PrinterHeaterFanHandleReady, [this](const EventArgs&) { handle_ready(); });
    heater_names_ = read_heater_names(config);
    heater_temp_ = as_real(config.getfloat("heater_temp", PyVal::real(50.0)));
    fan_ = std::make_unique<Fan>(config, 1.0);
    fan_speed_ = as_real(config.getfloat("fan_speed", PyVal::real(1.0), PyNum::real(0.0), PyNum::real(1.0)));
}

void PrinterHeaterFan::handle_ready() {
    heaters_ = lookup_heaters(printer_, heater_names_);
    printer_.register_timer(lbl::PrinterHeaterFanCallback, [this](double) -> double { callback(); }, printer_.reactor().monotonic() + kPinMinTime);
}

void PrinterHeaterFan::callback() { throw NotPortedError("PrinterHeaterFan.callback", 4); }

ControllerFan::ControllerFan(Config& config) : printer_(config.get_printer()) {
    printer_.register_event_handler("klippy:ready", lbl::ControllerFanHandleReady, [this](const EventArgs&) { handle_ready(); });
    printer_.register_event_handler("klippy:connect", lbl::ControllerFanHandleConnect, [this](const EventArgs&) { handle_connect(); });
    stepper_names_ = config.getlist("stepper", PyVal::none());
    stepper_enable_ = printer_.load_as<PrinterStepperEnable>(config, "stepper_enable", lbl::ControllerFanInit);
    printer_.load_as<HeatersUnit>(config, "heaters", lbl::ControllerFanInit);
    fan_ = std::make_unique<Fan>(config, 0.0);
    fan_speed_ = as_real(config.getfloat("fan_speed", PyVal::real(1.0), PyNum::real(0.0), PyNum::real(1.0)));
    idle_speed_ = as_real(config.getfloat("idle_speed", PyVal::real(fan_speed_), PyNum::real(0.0), PyNum::real(1.0)));
    idle_timeout_ = as_int(config.getint("idle_timeout", PyVal::integer(30), PyNum::integer(0)));
    heater_names_ = read_heater_names(config);
}

void ControllerFan::handle_connect() {
    heaters_ = lookup_heaters(printer_, heater_names_);
    std::vector<std::string> all_steppers = stepper_enable_->get_steppers();
    if (is_none(stepper_names_)) {
        std::vector<PyVal> names;
        for (const std::string& s : all_steppers) names.push_back(PyVal::str(s));
        stepper_names_ = PyVal::tuple(std::move(names));
        return;
    }
    bool all_known = true;
    for (const PyVal& x : as_list(stepper_names_))
        if (std::find(all_steppers.begin(), all_steppers.end(), as_str(x)) == all_steppers.end()) all_known = false;
    if (!all_known) {
        std::string valid;
        for (size_t i = 0; i < all_steppers.size(); i++) valid += (i ? ", " : "") + all_steppers[i];
        throw ConfigError("One or more of these steppers are unknown: " + stepper_names_.repr() + " (valid steppers are: " + valid + ")");
    }
}

void ControllerFan::handle_ready() {
    printer_.register_timer(lbl::ControllerFanCallback, [this](double) -> double { callback(); }, printer_.reactor().monotonic() + kPinMinTime);
}

void ControllerFan::callback() { throw NotPortedError("ControllerFan.callback", 4); }

ModulePtr fan_load_config(Printer&, Config& config) { return std::make_shared<PrinterFan>(config); }
ModulePtr heater_fan_load_config_prefix(Printer&, Config& config) { return std::make_shared<PrinterHeaterFan>(config); }
ModulePtr controller_fan_load_config_prefix(Printer&, Config& config) { return std::make_shared<ControllerFan>(config); }

}  // namespace ph::kc
