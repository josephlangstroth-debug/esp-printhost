// SPDX-License-Identifier: GPL-3.0-only
// K/extras/heaters.py Heater, ControlBangBang and ControlPID, and K/extras/heater_bed.py PrinterHeaterBed (contract 4.17, 6.3; F2b 3.1 and 3.2). The constructors
// are real (every read, registration and load of the config phase); set_pwm, temperature_callback, check_busy, the shutdown handler, the command body and the
// control updates run after the cut and are shells of plan 4 (D2).
#pragma once
#include <memory>
#include <string>
#include <ph/kc/config.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/module.h>
#include <ph/kc/status.h>
#include <ph/kc/units/heaters.h>
#include "sensors.h"

namespace ph::kc {

// heaters.py:129-142 (ControlBangBang) and :150-165 (ControlPID): what the constructors read; the updates and check_busy are plan 4's
class HeaterControl {
public:
    virtual ~HeaterControl() = default;
    [[noreturn]] virtual void temperature_update() = 0;
    [[noreturn]] virtual void check_busy() = 0;
};

class ControlBangBang : public HeaterControl {
public:
    // heaters.py:129-133: heater_max_power from the heater, max_delta (default 2.0, above 0.)
    ControlBangBang(Config& config, double heater_max_power);
    [[noreturn]] void temperature_update() override;   // NotPortedError("ControlBangBang.temperature_update", 4)
    [[noreturn]] void check_busy() override;           // NotPortedError("ControlBangBang.check_busy", 4)
    double heater_max_power() const { return heater_max_power_; }
    double max_delta() const { return max_delta_; }

private:
    double heater_max_power_;
    double max_delta_;
};

class ControlPID : public HeaterControl {
public:
    // heaters.py:150-161: pid_Kp, pid_Ki and pid_Kd (required, each divided by 255.), min_deriv_time = the heater's smooth_time, temp_integ_max = max_power / Ki when Ki is not 0.
    ControlPID(Config& config, double heater_max_power, double smooth_time);
    [[noreturn]] void temperature_update() override;   // NotPortedError("ControlPID.temperature_update", 4)
    [[noreturn]] void check_busy() override;           // NotPortedError("ControlPID.check_busy", 4)
    double heater_max_power() const { return heater_max_power_; }
    double kp() const { return kp_; }
    double ki() const { return ki_; }
    double kd() const { return kd_; }
    double min_deriv_time() const { return min_deriv_time_; }
    double temp_integ_max() const { return temp_integ_max_; }

private:
    double heater_max_power_;
    double kp_ = 0.0, ki_ = 0.0, kd_ = 0.0;
    double min_deriv_time_;
    double temp_integ_max_ = 0.0;
};

// heaters.py:19-66: the object that PrinterHeaters::setup_heater returns
class HeaterUnit : public Heater {
public:
    // The reads and registrations of Heater.__init__ in the order of F2b 3.1: min_temp, max_temp, the sensor's setup_minmax and setup_callback, pwm_delay,
    // min_extrude_temp, max_power, smooth_time, the control (key recorded, then its own reads), heater_pin, the pwm pin with pwm_cycle_time and max duration,
    // verify_heater <short name> and pid_calibrate (both by Heater.__init__), SET_HEATER_TEMPERATURE and the klippy:shutdown handler
    HeaterUnit(Config& config, std::shared_ptr<TempSensor> sensor);
    HeaterUnit(const HeaterUnit&) = delete;                 // the sensor callback and the registered handlers point at this object
    HeaterUnit& operator=(const HeaterUnit&) = delete;
    std::string get_name() const override { return name_; }
    const std::string& short_name() const { return short_name_; }
    double min_temp() const { return min_temp_; }
    double max_temp() const { return max_temp_; }
    double get_pwm_delay() const { return pwm_delay_; }
    double min_extrude_temp() const { return min_extrude_temp_; }
    bool can_extrude() const override { return can_extrude_; }
    // heaters.py:104-110 (contract 4.11): a non-zero value outside [min_temp, max_temp] is CommandError("Requested temperature (%.1f) out of range (%.1f:%.1f)"),
    // else target_temp = degrees (0 skips the check)
    void set_temp(double degrees) override;
    double get_max_power() const { return max_power_; }
    double get_smooth_time() const { return smooth_time_; }
    const std::string& control_key() const { return control_key_; }                  // "watermark" or "pid"
    const ControlBangBang* bang_bang() const { return bang_bang_.get(); }            // nullptr unless the control is watermark
    const ControlPID* pid() const { return pid_.get(); }                             // nullptr unless the control is pid
    McuPwm& mcu_pwm() { return *mcu_pwm_; }

    // heaters.py:139-145 (contract 4.11, 7.3): {temperature: round(smoothed_temp, 2), target: target_temp, power: last_pwm_value}, three reals in this order;
    // the round is computed at the call and reads only this heater's state
    StatusVal get_status(double eventtime) override;
    // the two fields that plan 4's temperature_callback and set_pwm assign under the lock
    void set_smoothed_and_pwm(double smoothed_temp, double last_pwm_value);

    // shells of plan 4
    [[noreturn]] void set_pwm();                            // NotPortedError("Heater.set_pwm", 4)
    [[noreturn]] void temperature_callback();               // NotPortedError("Heater.temperature_callback", 4)
    [[noreturn]] void check_busy();                         // NotPortedError("Heater.check_busy", 4)
    [[noreturn]] void handle_shutdown();                    // NotPortedError("Heater._handle_shutdown", 4)
    [[noreturn]] void cmd_SET_HEATER_TEMPERATURE();         // NotPortedError("Heater.cmd_SET_HEATER_TEMPERATURE", 4)

private:
    std::string name_, short_name_;
    std::shared_ptr<TempSensor> sensor_;
    double min_temp_ = 0.0, max_temp_ = 0.0, pwm_delay_ = 0.0, min_extrude_temp_ = 0.0;
    bool can_extrude_ = false;
    double max_power_ = 0.0, smooth_time_ = 0.0;
    double target_temp_ = 0., smoothed_temp_ = 0., last_pwm_value_ = 0.;   // heaters.py:42 and :45, all 0.
    std::string control_key_;
    std::unique_ptr<ControlBangBang> bang_bang_;
    std::unique_ptr<ControlPID> pid_;
    std::shared_ptr<McuPwm> mcu_pwm_;
};

// heater_bed.py:8-17: registry name `heater_bed`; get_status is the heater's (heater_bed.py:12)
class PrinterHeaterBed : public Module {
public:
    static constexpr const char* kLabel = "PrinterHeaterBed";
    // load_object heaters (by PrinterHeaterBed.__init__), setup_heater(config, "B"), then the commands M140 and M190
    explicit PrinterHeaterBed(Config& config);
    PrinterHeaterBed(const PrinterHeaterBed&) = delete;     // the registered commands point at this object
    PrinterHeaterBed& operator=(const PrinterHeaterBed&) = delete;
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    std::shared_ptr<Heater> heater() const { return heater_; }
    [[noreturn]] void cmd_M140();                           // NotPortedError("PrinterHeaterBed.cmd_M140", 4)
    [[noreturn]] void cmd_M190();                           // NotPortedError("PrinterHeaterBed.cmd_M190", 4)

private:
    std::shared_ptr<Heater> heater_;
};

// heater_bed.py:19-20 load_config(config): the table row `heater_bed`
ModulePtr heater_bed_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
