// SPDX-License-Identifier: GPL-3.0-only
// PrinterProbe (contract 6.2, N.6): extras/probe.py:38-62, 176-267, 366-372, 501-580, constructor path only. The endstop wrapper, the command helper, the offsets
// helper, the session helper and the homing helper (the pin chip `probe`) are built in Klipper's order; every command body and every event handler runs after the
// cut and is a shell (D2). Private to host/src/kc/motion; tests reach it through this header, so every accessor a test names is public here.
#pragma once
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <ph/kc/chips.h>
#include <ph/kc/config.h>
#include <ph/kc/endstop.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/stepper.h>
#include "stepper_impl.h"

namespace ph::kc {

class McuEndstop;

// K/extras/probe.py:501-523: the endstop of the probe pin, wrapped. Its calls reach the McuEndstop it owns; its position is the z_offset.
// Plan 3 (contract 4.12, T0.7): it is an EndstopObject; get_mcu, add_stepper and get_steppers forward to the inner endstop, home_start, home_wait and
// query_endstop are NotPortedError("ProbeEndstopWrapper.<fn>", 3) until hom.
class ProbeEndstopWrapper : public EndstopObject {
public:
    // z_offset, deactivate_on_each_sample, the gcode_macro object (a load_object by ProbeEndstopWrapper.__init__), the two templates, then the endstop of the pin
    explicit ProbeEndstopWrapper(Config& config);
    McuModel& get_mcu() override;                          // probe.py:516: the inner endstop's get_mcu
    void add_stepper(McuStepper& stepper) override;        // probe.py:517: the inner endstop's add_stepper
    std::vector<McuStepper*> get_steppers() const override;   // probe.py:518
    std::optional<double> get_position_endstop() const override;   // probe.py:558-559: z_offset
    std::shared_ptr<Completion> home_start(double print_time, double sample_time, int sample_count, double rest_time, bool triggered = true) override;
    double home_wait(double home_end_time) override;
    int query_endstop(double print_time) override;
    McuEndstop& mcu_endstop();                             // the object the pin made (probe.py:513-514)
    bool stow_on_each_sample() const { return stow_on_each_sample_; }
    const std::string& activate_gcode() const { return activate_gcode_; }       // the template text of the option
    const std::string& deactivate_gcode() const { return deactivate_gcode_; }

private:
    double position_endstop_;
    bool stow_on_each_sample_;
    std::string activate_gcode_;
    std::string deactivate_gcode_;
    std::shared_ptr<PinObject> mcu_endstop_;               // an McuEndstop
};

// K/extras/probe.py:17-30: the mean of each of the three coordinates ("average", any method other than "median"), or the median by z (a stable sort on index 2;
// an odd count returns the middle element itself, an even count the mean of the two middle elements)
std::vector<double> calc_probe_z_average(const std::vector<std::vector<double>>& positions, const std::string& method = "average");

// K/extras/probe.py:38-62: the five commands, in that order, each with its description. The bodies are shells of plan 3.
struct ProbeCommandHelper {
    explicit ProbeCommandHelper(Config& config);
    StatusVal get_status(double eventtime) const;   // probe.py:65-68
    std::string name;
    StatusVal last_state = StatusVal::boolean(false);   // probe.py:46: False until QUERY_PROBE stores the Int of query_endstop (:76)
    double last_z_result = 0.;                          // probe.py:50: until PROBE stores its z (:82)
};

// K/extras/probe.py:366-372: the xyz offsets of the probe
struct ProbeOffsetsHelper {
    explicit ProbeOffsetsHelper(Config& config);   // x_offset, y_offset, then z_offset again
    double x_offset;
    double y_offset;
    double z_offset;
};

// K/extras/probe.py:176-222: homing via probe:z_virtual_endstop. It is the pin chip named `probe`.
class HomingViaProbeHelper : public PinChip {
public:
    // register_chip("probe", this) with the pins object, then the six event handlers of the helper (all shells of plan 3 except the identify handler of N.8)
    HomingViaProbeHelper(Config& config, std::shared_ptr<ProbeEndstopWrapper> mcu_probe);
    HomingViaProbeHelper(const HomingViaProbeHelper&) = delete;     // the chip registry keeps its address
    HomingViaProbeHelper& operator=(const HomingViaProbeHelper&) = delete;
    // probe.py:224-229: only the endstop pin z_virtual_endstop without invert or pull-up, and the answer is the wrapper itself
    std::shared_ptr<PinObject> setup_pin(const std::string& pin_type, KcPinParams& params) override;

private:
    std::shared_ptr<ProbeEndstopWrapper> mcu_probe_;
};

// K/extras/probe.py:232-267
class ProbeSessionHelper {
public:
    // z_position (untracked read of stepper_z.position_min or printer.minimum_z_position), the homing helper, the sampling options, the command_error handler
    ProbeSessionHelper(Config& config, std::shared_ptr<ProbeEndstopWrapper> mcu_probe);
    ProbeSessionHelper(const ProbeSessionHelper&) = delete;
    ProbeSessionHelper& operator=(const ProbeSessionHelper&) = delete;
    double z_position() const { return z_position_; }

private:
    double z_position_;
    HomingViaProbeHelper homing_helper_;    // declared after z_position_: its constructor runs after that read (probe.py:239-248)
    double speed_;
    double lift_speed_;
    int sample_count_;
    double sample_retract_dist_;
    std::string samples_result_;            // "median" or "average"
    double samples_tolerance_;
    int samples_retries_;
};

// K/extras/probe.py:562-569
class PrinterProbe : public Module {
public:
    static constexpr const char* kLabel = "PrinterProbe";
    explicit PrinterProbe(Config& config);
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    StatusVal get_status(double eventtime) override;   // probe.py:574-575: the command helper's
    std::vector<double> get_offsets() const;         // probe.py:572-573: x_offset, y_offset, z_offset of the offsets helper (:371-372)
    ProbeCommandHelper& cmd_helper() { return cmd_helper_; }
    const std::shared_ptr<ProbeEndstopWrapper>& mcu_probe() const { return mcu_probe_; }
    const ProbeOffsetsHelper& probe_offsets() const { return probe_offsets_; }
    const ProbeSessionHelper& probe_session() const { return probe_session_; }

private:
    std::shared_ptr<ProbeEndstopWrapper> mcu_probe_;   // the members are in the order of probe.py:564-569
    ProbeCommandHelper cmd_helper_;
    ProbeOffsetsHelper probe_offsets_;
    ProbeSessionHelper probe_session_;
};

// the table row's load_config (K/extras/probe.py:579-580)
ModulePtr probe_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
