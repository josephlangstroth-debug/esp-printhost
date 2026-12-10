// SPDX-License-Identifier: GPL-3.0-only
// InputShaper and AxisInputShaper (contract 4.17, 6.2, N.11; MD.12): K/extras/input_shaper.py:11-169, shaper_defs.py:8-14. The constructor, the klippy:connect
// handler (_update_input_shaping with the none shaper), the parameter update, the report and SET_INPUT_SHAPER are real; the shaper tables of a non-zero frequency
// stay a shell (plan 5, contract 7.1). Private to host/src/kc/motion; tests reach it through this header, so every accessor a test names is public here.
#pragma once
#include <memory>
#include <string>
#include <vector>
#include "ph/gcode_rt/command.h"
#include <ph/kc/chelper.h>
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include "stepper_impl.h"

namespace ph::kc {

// K/extras/input_shaper.py:12-48 (the status dict is report_text: this tree's InputShaper has no get_status)
struct InputShaperParams {
    // :13-23 in order: shaper_type, shaper_type_<axis> (a type that is not one of the six of shaper_defs.py:8-14 is a ConfigError), damping_ratio_<axis>,
    // shaper_freq_<axis>
    InputShaperParams(char axis, Config& config);
    char axis;
    std::string shaper_type;
    double damping_ratio = 0.;
    double shaper_freq = 0.;
    // :24-36: DAMPING_RATIO_<AXIS> (0 to 1) and SHAPER_FREQ_<AXIS> (at least 0) are assigned first, then the type: SHAPER_TYPE, else SHAPER_TYPE_<AXIS>, else the
    // current one; a type that is not one of the six (compared lower-cased) is the CommandError "Unsupported shaper type: <as given>" with the two numbers
    // already changed; the stored type is lower-cased
    void update(const ph::gc::GCodeCommand& gcmd);
    // :37-43: the none shaper (n = 0, empty A and T) for a zero frequency; the shaper tables of a frequency are plan 5's (NotPortedError "InputShaperParams.get_shaper")
    void get_shaper(int& n, std::vector<double>& a, std::vector<double>& t) const;
    // :44-48 and :83-86: "shaper_type_<a>:<type> shaper_freq_<a>:%.3f damping_ratio_<a>:%.6f" (the text of AxisInputShaper.report)
    std::string report_text() const;
};

// K/extras/input_shaper.py:50-87
class AxisInputShaper {
public:
    AxisInputShaper(char axis, Config& config);                           // :51-55: the params, then get_shaper
    std::string get_name() const { return std::string("shaper_") + axis_; }   // :56-57
    char axis() const { return axis_; }
    const InputShaperParams& params() const { return params_; }
    int n() const { return n_; }
    const std::vector<double>& a() const { return a_; }
    const std::vector<double>& t() const { return t_; }
    // :64-71: input_shaper_set_shaper_params; a failure disables the shaping of this axis and sets the none shaper once more. True when the first call succeeded.
    bool set_shaper_kinematics(chelper::StepperKinematics& sk);
    void update(const ph::gc::GCodeCommand& gcmd);                        // :60-62: the params update, then get_shaper
    void report(const ph::gc::GCodeCommand& gcmd) const;                  // :83-86: respond_info of params().report_text()

private:
    void disable_shaping();                                               // :72-76: the parameters are saved first when shaping was on

    char axis_;
    InputShaperParams params_;
    int n_ = 0;
    std::vector<double> a_;
    std::vector<double> t_;
    bool has_saved_ = false;                                              // :55 saved = None
    int saved_n_ = 0;
    std::vector<double> saved_a_;
    std::vector<double> saved_t_;
};

// K/extras/input_shaper.py:88-166
class InputShaper : public Module {
public:
    static constexpr const char* kLabel = "InputShaper";
    // :89-101 in order: the klippy:connect handler, the X shaper and the Y shaper (eight reads), then SET_INPUT_SHAPER
    explicit InputShaper(Config& config);
    InputShaper(const InputShaper&) = delete;                             // the connect handler holds `this`
    InputShaper& operator=(const InputShaper&) = delete;
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return false; }                // this tree's InputShaper has no get_status (F2a 4.13)

    const std::vector<AxisInputShaper>& get_shapers() const { return shapers_; }   // :102-103
    std::vector<AxisInputShaper>& shapers() { return shapers_; }
    // :104-107: the klippy:connect handler. flush_step_generation, then every stepper of the kinematics that has a trapq gets the shaper wrapper (a failed
    // input_shaper_set_sk puts the original back and skips the stepper), the shaper parameters and the scan time note. A failed shaper is a ConfigError.
    void connect();
    size_t wrapper_count() const { return input_shaper_sks_.size(); }
    size_t original_count() const { return orig_sks_.size(); }
    // :160-166: with any parameter every shaper is updated and the shaping reapplied; then the report of x, then y
    void cmd_SET_INPUT_SHAPER(ph::gc::GCodeCommand& gcmd);
    // :126-150: a failed shaper is a CommandError when as_command_error (SET_INPUT_SHAPER), else a ConfigError (the connect handler)
    void update_input_shaping(bool as_command_error);

private:
    chelper::StepperKinematics* get_input_shaper_stepper_kinematics(McuStepperImpl& stepper);   // :108-125

    Printer& printer_;
    std::vector<AxisInputShaper> shapers_;
    std::vector<chelper::StepperKinematics*> input_shaper_sks_;           // owned by the steppers for good (set_stepper_kinematics keeps them)
    std::vector<chelper::StepperKinematics*> orig_sks_;
};

// the table row's load_config (K/extras/input_shaper.py:168-169)
ModulePtr input_shaper_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
