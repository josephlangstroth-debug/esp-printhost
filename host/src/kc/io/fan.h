// SPDX-License-Identifier: GPL-3.0-only
// K/extras/fan.py (Fan, PrinterFan), K/extras/heater_fan.py (PrinterHeaterFan) and K/extras/controller_fan.py (ControllerFan): contract 6.3 and F2b 3.9.
// The constructors and the ready and connect handlers are real; the speed update, the restart body, the M106 and M107 bodies and the two timer callbacks run
// after the cut and are shells of plan 4 (D2). The tachometer needs a FrequencyCounter (plan 4): a section with tachometer_pin throws NotPortedError.
#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <ph/kc/config.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/module.h>
#include <ph/kc/units/heaters.h>
#include <ph/kc/units/stepper_enable.h>

namespace ph::kc {

class GCodeRequestQueue;

// fan.py:9-45: the pwm pin, the optional enable pin and the request queue; the owner of a fan section
class Fan {
public:
    // The reads and registrations of fan.py:11-45 in order: max_power, kick_start_time, off_below, cycle_time, hardware_pwm, shutdown_speed (default
    // default_shutdown_speed), pin, the pwm pin (max duration 0., cycle time, start value 0. and the shutdown power), enable_pin (a digital_out with max duration 0.),
    // the GCodeRequestQueue, tachometer_pin (NotPortedError("FanTachometer.__init__", 4) when set), then the handler gcode:request_restart
    Fan(Config& config, double default_shutdown_speed);
    ~Fan();
    Fan(const Fan&) = delete;                              // the registered handler points at this object
    Fan& operator=(const Fan&) = delete;
    McuModel& get_mcu() { return mcu_fan_->get_mcu(); }    // fan.py:47
    double max_power() const { return max_power_; }
    double kick_start_time() const { return kick_start_time_; }
    double off_below() const { return off_below_; }
    bool has_enable_pin() const { return static_cast<bool>(enable_pin_); }

    // shells of plan 4
    [[noreturn]] void apply_speed();                       // NotPortedError("Fan._apply_speed", 4)
    [[noreturn]] void handle_request_restart();            // NotPortedError("Fan._handle_request_restart", 4)

private:
    double max_power_ = 1.0;
    double kick_start_time_ = 0.1;
    double off_below_ = 0.0;
    std::shared_ptr<McuPwm> mcu_fan_;
    std::shared_ptr<McuDigitalOut> enable_pin_;            // set when enable_pin is configured
    std::unique_ptr<GCodeRequestQueue> gcrq_;
};

// fan.py:104-121: registry name `fan`
class PrinterFan : public Module {
public:
    static constexpr const char* kLabel = "PrinterFan";
    explicit PrinterFan(Config& config);                   // Fan(config, 0.), then M106 and M107 (no help text)
    PrinterFan(const PrinterFan&) = delete;                // the registered commands point at this object
    PrinterFan& operator=(const PrinterFan&) = delete;
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; } // fan.py:111
    Fan& fan() { return *fan_; }
    [[noreturn]] void cmd_M106();                          // NotPortedError("PrinterFan.cmd_M106", 4)
    [[noreturn]] void cmd_M107();                          // NotPortedError("PrinterFan.cmd_M107", 4)

private:
    std::unique_ptr<Fan> fan_;
};

// heater_fan.py:11-20: registry name `heater_fan <name>`
class PrinterHeaterFan : public Module {
public:
    static constexpr const char* kLabel = "PrinterHeaterFan";
    // load_object heaters (by PrinterHeaterFan.__init__), the handler klippy:ready, heater, heater_temp, Fan(config, 1.), fan_speed
    explicit PrinterHeaterFan(Config& config);
    PrinterHeaterFan(const PrinterHeaterFan&) = delete;    // the registered handler points at this object
    PrinterHeaterFan& operator=(const PrinterHeaterFan&) = delete;
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }  // heater_fan.py:26
    void handle_ready();                                   // heater_fan.py:21-25: lookup_heater of every name, then the timer PrinterHeaterFan.callback at monotonic() + 0.100
    const std::vector<std::string>& heater_names() const { return heater_names_; }
    double heater_temp() const { return heater_temp_; }
    double fan_speed() const { return fan_speed_; }
    [[noreturn]] void callback();                          // NotPortedError("PrinterHeaterFan.callback", 4)

private:
    Printer& printer_;
    std::vector<std::string> heater_names_;
    double heater_temp_ = 50.0;
    std::vector<std::shared_ptr<Heater>> heaters_;
    std::unique_ptr<Fan> fan_;
    double fan_speed_ = 1.0;
};

// controller_fan.py:11-27: registry name `controller_fan <name>`
class ControllerFan : public Module {
public:
    static constexpr const char* kLabel = "ControllerFan";
    // the handlers klippy:ready and klippy:connect, stepper (None when absent), load_object stepper_enable and heaters (by ControllerFan.__init__), Fan(config, 0.),
    // fan_speed, idle_speed (default fan_speed), idle_timeout (30) and heater
    explicit ControllerFan(Config& config);
    ControllerFan(const ControllerFan&) = delete;          // the registered handlers point at this object
    ControllerFan& operator=(const ControllerFan&) = delete;
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }  // controller_fan.py:46
    void handle_connect();                                 // controller_fan.py:29-42: heater lookup, then the stepper check (ConfigError for unknown steppers)
    void handle_ready();                                   // controller_fan.py:43-45: the timer ControllerFan.callback at monotonic() + 0.100
    double fan_speed() const { return fan_speed_; }
    double idle_speed() const { return idle_speed_; }
    int64_t idle_timeout() const { return idle_timeout_; }
    [[noreturn]] void callback();                          // NotPortedError("ControllerFan.callback", 4)

private:
    Printer& printer_;
    // None until the option is read; after handle_connect without a stepper option, the names of all steppers (Python keeps a list there; only a tuple is ever printed)
    PyVal stepper_names_;
    std::shared_ptr<PrinterStepperEnable> stepper_enable_;
    std::vector<std::string> heater_names_;
    std::vector<std::shared_ptr<Heater>> heaters_;
    std::unique_ptr<Fan> fan_;
    double fan_speed_ = 1.0;
    double idle_speed_ = 1.0;
    int64_t idle_timeout_ = 30;
};

// fan.py:123-124, heater_fan.py:30-31, controller_fan.py:49-50: the table rows `fan`, `heater_fan` and `controller_fan`
ModulePtr fan_load_config(Printer& printer, Config& config);
ModulePtr heater_fan_load_config_prefix(Printer& printer, Config& config);
ModulePtr controller_fan_load_config_prefix(Printer& printer, Config& config);

}  // namespace ph::kc
