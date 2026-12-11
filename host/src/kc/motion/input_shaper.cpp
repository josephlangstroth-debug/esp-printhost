// SPDX-License-Identifier: GPL-3.0-only
// InputShaper (contract 4.17, 6.2, N.11; MD.12): K/extras/input_shaper.py:11-169. See input_shaper_impl.h.
#include "input_shaper_impl.h"
#include "toolhead_impl.h"
#include "ph/gcode_rt/step.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

namespace {

constexpr double kDefaultDampingRatio = 0.1;                                          // K/extras/shaper_defs.py:7
constexpr const char* kShaperTypes[] = {"zv", "mzv", "zvd", "ei", "2hump_ei", "3hump_ei"};   // :95-102 (INPUT_SHAPERS, in this order)
constexpr const char* kSetInputShaperHelp = "Set cartesian parameters for input shaper";   // :159

bool is_shaper_type(const std::string& name) {
    return std::any_of(std::begin(kShaperTypes), std::end(kShaperTypes), [&](const char* t) { return name == t; });
}

// str.lower() for ASCII text
std::string ascii_lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

}  // namespace

// K/extras/input_shaper.py:12-23
InputShaperParams::InputShaperParams(char axis_, Config& config) : axis(axis_) {
    const std::string axis_name(1, axis_);
    const std::string default_type = as_str(config.get("shaper_type", Dflt(PyVal::str("mzv"))));
    shaper_type = as_str(config.get("shaper_type_" + axis_name, Dflt(PyVal::str(default_type))));
    if (!is_shaper_type(shaper_type)) throw ConfigError("Unsupported shaper type: " + shaper_type);
    damping_ratio = as_real(config.getfloat("damping_ratio_" + axis_name, Dflt(PyVal::real(kDefaultDampingRatio)), PyNum::real(0.), PyNum::real(1.)));
    shaper_freq = as_real(config.getfloat("shaper_freq_" + axis_name, Dflt(PyVal::real(0.)), PyNum::real(0.)));
}

// K/extras/input_shaper.py:24-36: each number is assigned as soon as it is read, so a rejected type leaves both changed
void InputShaperParams::update(const ph::gc::GCodeCommand& gcmd) {
    const std::string ax(1, static_cast<char>(axis >= 'a' && axis <= 'z' ? axis - 'a' + 'A' : axis));
    damping_ratio = gcmd.get_float_or("DAMPING_RATIO_" + ax, damping_ratio, 0., 1.);
    shaper_freq = gcmd.get_float_or("SHAPER_FREQ_" + ax, shaper_freq, 0.);
    std::optional<std::string> type = gcmd.get_opt("SHAPER_TYPE");
    if (!type) type = gcmd.get_opt("SHAPER_TYPE_" + ax).value_or(shaper_type);
    const std::string lower = ascii_lower(*type);
    if (!is_shaper_type(lower)) throw CommandError("Unsupported shaper type: " + *type);
    shaper_type = lower;
}

// K/extras/input_shaper.py:37-43
void InputShaperParams::get_shaper(int& n, std::vector<double>& a, std::vector<double>& t) const {
    if (shaper_freq != 0.) throw NotPortedError("InputShaperParams.get_shaper", 5);
    n = 0;
    a.clear();
    t.clear();
}

// K/extras/input_shaper.py:44-48 and 83-86: "%s_%s:%s" % (key, axis, value) over the status dict, joined by spaces. CPython's %.3f and %.6f print every
// NaN as "nan"; C prints a sign-bit NaN (DAMPING_RATIO_X=-nan passes both bounds) as "-nan", so the sign bit of a NaN is cleared first
std::string InputShaperParams::report_text() const {
    const auto unsigned_nan = [](double v) { return std::isnan(v) ? std::fabs(v) : v; };
    char buf[160];
    std::snprintf(buf, sizeof buf, "shaper_freq_%c:%.3f damping_ratio_%c:%.6f", axis, unsigned_nan(shaper_freq), axis, unsigned_nan(damping_ratio));
    return std::string("shaper_type_") + axis + ":" + shaper_type + " " + buf;
}

// K/extras/input_shaper.py:51-55
AxisInputShaper::AxisInputShaper(char axis, Config& config) : axis_(axis), params_(axis, config) { params_.get_shaper(n_, a_, t_); }

// K/extras/input_shaper.py:60-62
void AxisInputShaper::update(const ph::gc::GCodeCommand& gcmd) {
    params_.update(gcmd);
    params_.get_shaper(n_, a_, t_);
}

// K/extras/input_shaper.py:83-86
void AxisInputShaper::report(const ph::gc::GCodeCommand& gcmd) const { gcmd.respond_info(params_.report_text()); }

// K/extras/input_shaper.py:63-71
bool AxisInputShaper::set_shaper_kinematics(chelper::StepperKinematics& sk) {
    const bool success = sk.set_shaper_params(axis_, n_, a_.data(), t_.data()) == 0;
    if (!success) {
        disable_shaping();
        sk.set_shaper_params(axis_, n_, a_.data(), t_.data());
    }
    return success;
}

// K/extras/input_shaper.py:72-76
void AxisInputShaper::disable_shaping() {
    if (!has_saved_ && n_ != 0) {
        has_saved_ = true;
        saved_n_ = n_;
        saved_a_ = a_;
        saved_t_ = t_;
    }
    n_ = 0;
    a_.clear();
    t_.clear();
}

// K/extras/input_shaper.py:89-101
InputShaper::InputShaper(Config& config) : printer_(config.get_printer()) {
    printer_.register_event_handler("klippy:connect", lbl::InputShaperConnect, [this](const EventArgs&) { connect(); });
    shapers_.reserve(2);
    shapers_.emplace_back('x', config);
    shapers_.emplace_back('y', config);
    printer_.gcode().register_command("SET_INPUT_SHAPER", lbl::InputShaperCmdSETINPUTSHAPER,
                                      [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
                                          cmd_SET_INPUT_SHAPER(gcmd);
                                          return ph::gc::Step::done();
                                      },
                                      false, std::string(kSetInputShaperHelp));
}

// K/extras/input_shaper.py:104-107 (the toolhead lookup writes no row; the error type of the update is the config error)
void InputShaper::connect() { update_input_shaping(false); }

// K/extras/input_shaper.py:108-125
chelper::StepperKinematics* InputShaper::get_input_shaper_stepper_kinematics(McuStepperImpl& stepper) {
    // Lookup stepper kinematics
    chelper::StepperKinematics* sk = stepper.get_stepper_kinematics();
    if (std::find(orig_sks_.begin(), orig_sks_.end(), sk) != orig_sks_.end()) return nullptr;   // already processed this stepper kinematics unsuccessfully
    if (std::find(input_shaper_sks_.begin(), input_shaper_sks_.end(), sk) != input_shaper_sks_.end()) return sk;
    orig_sks_.push_back(sk);
    auto owned = std::make_unique<chelper::StepperKinematics>(chelper::StepperKinematics::input_shaper());
    chelper::StepperKinematics* is_sk = owned.get();
    stepper.set_stepper_kinematics(std::move(owned));
    const int res = is_sk->set_sk(*sk);
    if (res < 0) {
        stepper.set_stepper_kinematics(sk);
        return nullptr;
    }
    input_shaper_sks_.push_back(is_sk);
    return is_sk;
}

// K/extras/input_shaper.py:126-150
void InputShaper::update_input_shaping(bool as_command_error) {
    std::shared_ptr<ToolHeadImpl> toolhead = printer_.lookup_as<ToolHeadImpl>("toolhead");
    toolhead->flush_step_generation();
    std::vector<const AxisInputShaper*> failed_shapers;
    for (const std::shared_ptr<McuStepperImpl>& s : toolhead->get_kinematics().get_steppers()) {
        if (s->get_trapq() == nullptr) continue;
        chelper::StepperKinematics* is_sk = get_input_shaper_stepper_kinematics(*s);
        if (is_sk == nullptr) continue;
        const double old_delay = is_sk->step_generation_window();
        for (AxisInputShaper& shaper : shapers_) {
            if (std::find(failed_shapers.begin(), failed_shapers.end(), &shaper) != failed_shapers.end()) continue;
            if (!shaper.set_shaper_kinematics(*is_sk)) failed_shapers.push_back(&shaper);
        }
        const double new_delay = is_sk->step_generation_window();
        if (old_delay != new_delay) toolhead->note_step_generation_scan_time(new_delay, old_delay);
    }
    if (!failed_shapers.empty()) {
        std::string names;
        for (const AxisInputShaper* s : failed_shapers) names += (names.empty() ? "" : ", ") + s->get_name();
        const std::string text = "Failed to configure shaper(s) " + names + " with given parameters";
        if (as_command_error) throw CommandError(text);
        throw ConfigError(text);
    }
}

// K/extras/input_shaper.py:160-166 (get_command_parameters() is the parameter dict)
void InputShaper::cmd_SET_INPUT_SHAPER(ph::gc::GCodeCommand& gcmd) {
    if (gcmd.params().size() != 0) {
        for (AxisInputShaper& shaper : shapers_) shaper.update(gcmd);
        update_input_shaping(true);
    }
    for (const AxisInputShaper& shaper : shapers_) shaper.report(gcmd);
}

// K/extras/input_shaper.py:168-169
ModulePtr input_shaper_load_config(Printer&, Config& config) { return std::make_shared<InputShaper>(config); }

}  // namespace ph::kc
