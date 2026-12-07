// SPDX-License-Identifier: GPL-3.0-only
// InputShaper and AxisInputShaper (contract 4.17, 6.2, N.11): K/extras/input_shaper.py:11-169, shaper_defs.py:8-14. The constructor and the klippy:connect handler
// (_update_input_shaping with the none shaper) run in the config phase and are real; the shaper tables of a non-zero frequency and SET_INPUT_SHAPER run after the
// cut and are shells (D2). Private to host/src/kc/motion; tests reach it through this header, so every accessor a test names is public here.
#pragma once
#include <memory>
#include <string>
#include <vector>
#include <ph/kc/chelper.h>
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include "stepper_impl.h"

namespace ph::kc {

// K/extras/input_shaper.py:12-43 (the update and status members belong to plan 3)
struct InputShaperParams {
    // :13-23 in order: shaper_type, shaper_type_<axis> (a type that is not one of the six of shaper_defs.py:8-14 is a ConfigError), damping_ratio_<axis>,
    // shaper_freq_<axis>
    InputShaperParams(char axis, Config& config);
    char axis;
    std::string shaper_type;
    double damping_ratio = 0.;
    double shaper_freq = 0.;
    // :37-43: the none shaper (n = 0, empty A and T) for a zero frequency; the shaper tables of a frequency are plan 3's (NotPortedError "InputShaperParams.get_shaper")
    void get_shaper(int& n, std::vector<double>& a, std::vector<double>& t) const;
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
    // :104-107: the klippy:connect handler. flush_step_generation, then every stepper of the kinematics that has a trapq gets the shaper wrapper (a failed
    // input_shaper_set_sk puts the original back and skips the stepper), the shaper parameters and the scan time note. A failed shaper is a ConfigError.
    void connect();
    size_t wrapper_count() const { return input_shaper_sks_.size(); }
    size_t original_count() const { return orig_sks_.size(); }

private:
    chelper::StepperKinematics* get_input_shaper_stepper_kinematics(McuStepperImpl& stepper);   // :108-125
    void update_input_shaping();                                          // :126-150 (the connect-time error type)

    Printer& printer_;
    std::vector<AxisInputShaper> shapers_;
    std::vector<chelper::StepperKinematics*> input_shaper_sks_;           // owned by the steppers for good (set_stepper_kinematics keeps them)
    std::vector<chelper::StepperKinematics*> orig_sks_;
};

// the table row's load_config (K/extras/input_shaper.py:168-169)
ModulePtr input_shaper_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
