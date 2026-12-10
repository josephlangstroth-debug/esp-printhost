// SPDX-License-Identifier: GPL-3.0-only
// PrinterProbe (contract 6.2, N.6): extras/probe.py:38-82, 176-372, 488-493, 501-580. The endstop wrapper, the command helper, the offsets helper, the session
// helper and the homing helper (the pin chip `probe`) are built in Klipper's order; the session state, get_probe_params and the two command_error handlers are real
// (H.5, probe_session.cpp), so are _probe and run_probe with the S1 seam (H.6; the probing move forwards to PrinterHoming::probing_move, a shell until H.14),
// QUERY_PROBE, PROBE and run_single_probe (H.7), PROBE_ACCURACY and Z_OFFSET_APPLY_PROBE (H.8), the wrapper's runtime and the four homing handlers of the homing
// helper (H.12); PROBE_CALIBRATE is a shell of plan 4. Private to host/src/kc/motion; tests reach it through this header, so every accessor a test names is
// public here.
#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/chips.h>
#include <ph/kc/config.h>
#include <ph/kc/endstop.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/gcode_macro.h>
#include <ph/kc/units/stepper.h>
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/step.h"
#include "stepper_impl.h"

namespace ph::kc {

class HomingMove;
class PrinterRail;

// K/extras/probe.py:10-14: appended to the text of a probing failure that holds "Timeout during endstop homing" (_probe, :318-322)
inline constexpr const char* HINT_TIMEOUT =
    "\nIf the probe did not move far enough to trigger, then\nconsider reducing the Z axis minimum position so the probe\ncan travel further (the Z minimum position "
    "can be negative).\n";

// K/extras/probe.py:501-559: the endstop of the probe pin, wrapped. Its calls reach the endstop object the pin made; its position is the z_offset.
// Plan 3 (contract 4.12): it is an EndstopObject; get_mcu, add_stepper, get_steppers, home_start, home_wait and query_endstop forward to the inner endstop,
// reached through as_endstop() (no cast); the two templates are handles (contract 4.11), run by _lower_probe and _raise_probe (H.12).
class ProbeEndstopWrapper : public EndstopObject {
public:
    // z_offset, deactivate_on_each_sample, the gcode_macro object (a load_object by ProbeEndstopWrapper.__init__), the two templates, then the endstop of the pin
    explicit ProbeEndstopWrapper(Config& config);
    McuModel& get_mcu() override;                          // probe.py:516: the inner endstop's get_mcu
    void add_stepper(McuStepper& stepper) override;        // probe.py:517: the inner endstop's add_stepper
    std::vector<McuStepper*> get_steppers() const override;   // probe.py:518
    std::optional<double> get_position_endstop() const override;   // probe.py:558-559: z_offset
    std::shared_ptr<Completion> home_start(double print_time, double sample_time, int sample_count, double rest_time, bool triggered = true) override;   // :519
    double home_wait(double home_end_time) override;       // probe.py:520
    int query_endstop(double print_time) override;         // probe.py:521
    EndstopObject& mcu_endstop();                          // the object the pin made (probe.py:513-514)
    bool stow_on_each_sample() const { return stow_on_each_sample_; }
    const std::string& activate_gcode() const { return activate_gcode_->text(); }       // the template text of the option
    const std::string& deactivate_gcode() const { return deactivate_gcode_->text(); }
    enum class Multi { Off, First, On };                   // probe.py:522-523: the multi probes state, the Python strings 'OFF', 'FIRST', 'ON'
    void multi_probe_begin();                              // probe.py:538-541: nothing when stow_on_each_sample, otherwise Multi::First
    void multi_probe_end();                                // probe.py:542-546: nothing when stow_on_each_sample, otherwise _raise_probe() and Multi::Off
    // probe.py:547-549: the homing object's probing_move with this wrapper (PrinterHoming::probing_move)
    std::vector<double> probing_move(const std::vector<double>& pos, double speed);
    void probe_prepare(HomingMove* hmove);                 // probe.py:550-554: _lower_probe() when Off or First, then First goes On (hmove is unused)
    void probe_finish(HomingMove* hmove);                  // probe.py:555-557: _raise_probe() when Off (hmove is unused)

private:
    Printer& printer_;
    double position_endstop_;
    bool stow_on_each_sample_;
    std::shared_ptr<GCodeTemplate> activate_gcode_;
    std::shared_ptr<GCodeTemplate> deactivate_gcode_;
    std::shared_ptr<PinObject> mcu_endstop_;               // the object the pin made; owns endstop_
    EndstopObject* endstop_ = nullptr;                     // mcu_endstop_->as_endstop(), never null after the constructor
    Multi multi_ = Multi::Off;

    // probe.py:524-530: the toolhead position, the deactivate template, then the CommandError "Toolhead moved during probe deactivate_gcode script" when the
    // first three coordinates changed
    void _raise_probe();
    void _lower_probe();                                   // probe.py:531-537: the same with the activate template
};

// K/extras/probe.py:17-30: the mean of each of the three coordinates ("average", any method other than "median"), or the median by z (a stable sort on index 2;
// an odd count returns the middle element itself, an even count the mean of the two middle elements)
std::vector<double> calc_probe_z_average(const std::vector<std::vector<double>>& positions, const std::string& method = "average");

class PrinterProbe;

// K/extras/probe.py:38-62: the five commands, in that order, each with its description. QUERY_PROBE and PROBE are real (H.7), so are PROBE_ACCURACY and
// Z_OFFSET_APPLY_PROBE (H.8); PROBE_CALIBRATE is a shell of plan 4 (contract 7.1: it needs the interactive ManualProbeHelper). The probe is bound after
// construction (bind, called by PrinterProbe's constructor: the helper is a member built before the probe is complete); the registered handlers capture this and
// read the bound probe at call time.
struct ProbeCommandHelper {
    explicit ProbeCommandHelper(Config& config);
    StatusVal get_status(double eventtime) const;   // probe.py:65-68
    void bind(PrinterProbe& probe) { probe_ = &probe; }
    ph::gc::Step cmd_QUERY_PROBE(ph::gc::GCodeCommand& gcmd);            // probe.py:70-77
    ph::gc::Step cmd_PROBE(ph::gc::GCodeCommand& gcmd);                  // probe.py:79-82
    ph::gc::Step cmd_PROBE_ACCURACY(ph::gc::GCodeCommand& gcmd);         // probe.py:113-157: one session of SAMPLES single-sample probes, a retract after each
    ph::gc::Step cmd_Z_OFFSET_APPLY_PROBE(ph::gc::GCodeCommand& gcmd);   // probe.py:159-173: z_offset - homing_origin.z into configfile.set
    std::string name;
    StatusVal last_state = StatusVal::boolean(false);   // probe.py:46: False until QUERY_PROBE stores the Int of query_endstop (:76)
    double last_z_result = 0.;                          // probe.py:50: until PROBE stores its z (:82)
    // probe.py:41: None unless given; PrinterProbe's constructor sets it to forward to its wrapper's query_endstop (:565-566), tests replace it
    std::function<int(double)> query_endstop;

private:
    Printer& printer_;                 // probe.py:39
    PrinterProbe* probe_ = nullptr;    // probe.py:40, set by bind

    PrinterProbe& bound_probe() const;   // the bound probe; KcError when none is bound
};

// K/extras/probe.py:366-372: the xyz offsets of the probe
struct ProbeOffsetsHelper {
    explicit ProbeOffsetsHelper(Config& config);   // x_offset, y_offset, then z_offset again
    double x_offset;
    double y_offset;
    double z_offset;
};

// K/extras/probe.py:176-229: homing via probe:z_virtual_endstop. It is the pin chip named `probe`.
class HomingViaProbeHelper : public PinChip {
public:
    // register_chip("probe", this) with the pins object, then the six event handlers of the helper, all real (the identify handler since N.8, the command_error
    // handler since H.5, the four homing handlers since H.12; they read the event objects of contract 4.10 with a static_cast)
    HomingViaProbeHelper(Config& config, std::shared_ptr<ProbeEndstopWrapper> mcu_probe);
    HomingViaProbeHelper(const HomingViaProbeHelper&) = delete;     // the chip registry keeps its address
    HomingViaProbeHelper& operator=(const HomingViaProbeHelper&) = delete;
    // probe.py:224-229: only the endstop pin z_virtual_endstop without invert or pull-up, and the answer is the wrapper itself
    std::shared_ptr<PinObject> setup_pin(const std::string& pin_type, KcPinParams& params) override;

private:
    std::shared_ptr<ProbeEndstopWrapper> mcu_probe_;
    bool multi_probe_pending_ = false;      // probe.py:180

    void _handle_homing_move_begin(HomingMove* hmove);    // probe.py:201-203: probe_prepare when the move's endstops hold the wrapper
    void _handle_homing_move_end(HomingMove* hmove);      // probe.py:204-206: probe_finish when the move's endstops hold the wrapper
    // probe.py:207-211: multi_probe_begin and the pending flag when an endstop of the rails is the wrapper
    void _handle_home_rails_begin(const std::vector<std::shared_ptr<PrinterRail>>& rails);
    // probe.py:212-216: when the flag is set and an endstop of the rails is the wrapper, the flag is cleared and multi_probe_end runs
    void _handle_home_rails_end(const std::vector<std::shared_ptr<PrinterRail>>& rails);
    void _handle_command_error();           // probe.py:217-222
};

// K/extras/probe.py:290-309: the dict get_probe_params returns, one member per key
struct ProbeParams {
    double probe_speed, lift_speed;
    int samples;
    double sample_retract_dist, samples_tolerance;
    int samples_tolerance_retries;
    std::string samples_result;
};

// K/extras/probe.py:232-365
class ProbeSessionHelper {
public:
    // the dummy command, z_position (untracked read of stepper_z.position_min or printer.minimum_z_position), the homing helper, the sampling options, the
    // command_error handler
    ProbeSessionHelper(Config& config, std::shared_ptr<ProbeEndstopWrapper> mcu_probe);
    ProbeSessionHelper(const ProbeSessionHelper&) = delete;
    ProbeSessionHelper& operator=(const ProbeSessionHelper&) = delete;
    double z_position() const { return z_position_; }
    // probe.py:290-309: the parameters of gcmd over the configured values; null stands for the dummy command (a command with no parameters)
    ProbeParams get_probe_params(const ph::gc::GCodeCommand* gcmd = nullptr) const;
    ProbeSessionHelper& start_probe_session(const ph::gc::GCodeCommand& gcmd);   // probe.py:277-283
    void end_probe_session();                                                    // probe.py:284-289
    std::vector<std::vector<double>> pull_probed_results();                      // probe.py:360-363: the results, and the list is emptied
    bool multi_probe_pending() const { return multi_probe_pending_; }
    const std::vector<std::vector<double>>& results() const { return results_; }
    void push_result_for_test(std::vector<double> epos) { results_.push_back(std::move(epos)); }   // a testing seam (contract Changes 48): run_probe's append (:358)
    // probe.py:331-359: with StartArgs::probe_model set (seam S1, contract 4.14) the results get [x, y, model z] at the toolhead position and nothing
    // else happens; otherwise the session check, get_probe_params and the sampling loop (tolerance, retries, retracts) over _probe, then the result
    void run_probe(const ph::gc::GCodeCommand& gcmd);
    // a testing seam (contract Changes 48): when set, _probe calls it instead of the wrapper's probing_move
    using ProbingFn = std::function<std::vector<double>(const std::vector<double>& pos, double speed)>;
    void set_probing_hook(ProbingFn fn) { probing_hook_ = std::move(fn); }

private:
    Printer& printer_;
    std::shared_ptr<ProbeEndstopWrapper> mcu_probe_;
    ph::gc::GCodeCommand dummy_gcode_cmd_;  // probe.py:236-237: a command with no parameters, as create_gcode_command("", "", {}) makes it
    double z_position_;
    HomingViaProbeHelper homing_helper_;    // declared after z_position_: its constructor runs after that read (probe.py:239-248)
    double speed_;
    double lift_speed_;
    int sample_count_;
    double sample_retract_dist_;
    std::string samples_result_;            // "median" or "average"
    double samples_tolerance_;
    int samples_retries_;
    bool multi_probe_pending_ = false;      // probe.py:263-264: the session state
    std::vector<std::vector<double>> results_;
    ProbingFn probing_hook_;

    void _handle_command_error();                    // probe.py:268-273
    [[noreturn]] void _probe_state_error() const;    // probe.py:274-276
    std::vector<double> _probe(double speed);        // probe.py:310-330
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
    ProbeParams get_probe_params(const ph::gc::GCodeCommand* gcmd = nullptr) const;   // probe.py:570-571: the session helper's
    ProbeSessionHelper& start_probe_session(const ph::gc::GCodeCommand& gcmd);        // probe.py:576-577: the session helper's
    ProbeCommandHelper& cmd_helper() { return cmd_helper_; }
    const std::shared_ptr<ProbeEndstopWrapper>& mcu_probe() const { return mcu_probe_; }
    const ProbeOffsetsHelper& probe_offsets() const { return probe_offsets_; }
    const ProbeSessionHelper& probe_session() const { return probe_session_; }
    ProbeSessionHelper& session() { return probe_session_; }

private:
    std::shared_ptr<ProbeEndstopWrapper> mcu_probe_;   // the members are in the order of probe.py:564-569
    ProbeCommandHelper cmd_helper_;
    ProbeOffsetsHelper probe_offsets_;
    ProbeSessionHelper probe_session_;
};

// K/extras/probe.py:488-493: a session of one run_probe; the first result (its three elements) once the session has ended. No try/finally: a failure leaves the
// session pending for the gcode:command_error handler (:268-273)
std::vector<double> run_single_probe(PrinterProbe& probe, const ph::gc::GCodeCommand& gcmd);

// the table row's load_config (K/extras/probe.py:579-580)
ModulePtr probe_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
