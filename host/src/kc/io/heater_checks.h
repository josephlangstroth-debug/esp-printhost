// SPDX-License-Identifier: GPL-3.0-only
// K/extras/verify_heater.py (HeaterCheck) and K/extras/pid_calibrate.py (PIDCalibrate): the constructors of the `verify_heater <name>` sections and the
// `pid_calibrate` section (contract 6.3, F2b 3.3 and 3.4). The periodic check, the fault and the calibration run are shells of plan 4.
#pragma once
#include <string>
#include <ph/kc/config.h>
#include <ph/kc/module.h>

namespace ph::kc {

// verify_heater.py:14-33: registry name `verify_heater <name>`; the checked heater is the second word of the section name
class HeaterCheck : public Module {
public:
    static constexpr const char* kLabel = "HeaterCheck";
    // handlers klippy:connect and klippy:shutdown, then hysteresis, max_error, heating_gain and check_gain_time
    explicit HeaterCheck(Config& config);
    HeaterCheck(const HeaterCheck&) = delete;               // the registered handlers point at this object
    HeaterCheck& operator=(const HeaterCheck&) = delete;
    const char* class_label() const override { return kLabel; }
    void handle_connect();                                   // verify_heater.py:35-37: returns at once in file mode (no heaters lookup, no timer)
    void handle_shutdown();                                  // verify_heater.py:44-47: nothing while no timer exists
    [[noreturn]] void check_event();                         // NotPortedError("HeaterCheck.check_event", 4)
    [[noreturn]] void heater_fault();                        // NotPortedError("HeaterCheck.heater_fault", 4)
    const std::string& heater_name() const { return heater_name_; }
    double hysteresis() const { return hysteresis_; }
    double max_error() const { return max_error_; }
    double heating_gain() const { return heating_gain_; }
    double check_gain_time() const { return check_gain_time_; }

private:
    std::string heater_name_;
    double hysteresis_ = 0.0;
    double max_error_ = 0.0;
    double heating_gain_ = 0.0;
    double check_gain_time_ = 0.0;
    bool have_timer_ = false;   // check_timer is not None: only a live connect creates it (plan 4)
};

// verify_heater.py:92-93 load_config_prefix(config): the table row `verify_heater`
ModulePtr heater_check_load_config_prefix(Printer& printer, Config& config);

// pid_calibrate.py:10-15: registry name `pid_calibrate`; the constructor registers PID_CALIBRATE
class PIDCalibrate : public Module {
public:
    static constexpr const char* kLabel = "PIDCalibrate";
    explicit PIDCalibrate(Config& config);
    PIDCalibrate(const PIDCalibrate&) = delete;
    PIDCalibrate& operator=(const PIDCalibrate&) = delete;
    const char* class_label() const override { return kLabel; }
    [[noreturn]] void cmd_PID_CALIBRATE();                   // NotPortedError("PIDCalibrate.cmd_PID_CALIBRATE", 4)
};

// pid_calibrate.py:144-145 load_config(config): the table row `pid_calibrate`
ModulePtr pid_calibrate_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
