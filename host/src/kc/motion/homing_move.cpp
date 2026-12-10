// SPDX-License-Identifier: GPL-3.0-only
// Homing and HomingMove (contract 4.17, hom): K/extras/homing.py:13-236 and the arithmetic of K/kinematics/cartesian.py:81-90. Plan 3 H.11: the arithmetic,
// multi_complete, StepperPosition, the HomingMove frame and the Homing state; HomingMove::homing_move and Homing::home_rails stay NotPortedError until H.13.
// See homing_impl.h.
#include "homing_impl.h"
#include "toolhead_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/pynum.h>
#include <algorithm>
#include <cstddef>
#include <string>
#include <variant>
#include <vector>

namespace ph::kc {

namespace {

// math.sqrt(sum([d*d for d in axes_d[:3]])) (homing.py:58, 205)
double move_distance(const std::vector<double>& axes_d) {
    std::vector<double> squares;
    for (size_t i = 0; i < std::min<size_t>(3, axes_d.size()); i++) squares.push_back(axes_d[i] * axes_d[i]);
    return pynum::py_sqrt(pynum::py_sum(squares));
}

// [a - b for a, b in zip(av, bv)]
std::vector<double> zip_sub(const std::vector<double>& av, const std::vector<double>& bv) {
    std::vector<double> out;
    for (size_t i = 0; i < std::min(av.size(), bv.size()); i++) out.push_back(av[i] - bv[i]);
    return out;
}

// the truth value of a callback result (None, bool, int, real, str), as Python's `if c.wait()` takes it
bool value_is_true(const Value& v) {
    if (const bool* b = std::get_if<bool>(&v)) return *b;
    if (const int64_t* i = std::get_if<int64_t>(&v)) return *i != 0;
    if (const double* d = std::get_if<double>(&v)) return *d != 0.0;   // NaN is true
    if (const std::string* s = std::get_if<std::string>(&v)) return !s->empty();
    return false;                                                      // None
}

}  // namespace

// ---- the homing arithmetic ----

// K/kinematics/cartesian.py:81-90
HomeAxisPositions home_axis_positions(int axis, const HomingInfo& hi, double position_min, double position_max) {
    HomeAxisPositions out;
    out.homepos.assign(4, std::nullopt);
    out.homepos[axis] = hi.position_endstop;
    out.forcepos = out.homepos;
    if (hi.positive_dir)
        out.forcepos[axis] = *out.forcepos[axis] - 1.5 * (hi.position_endstop - position_min);
    else
        out.forcepos[axis] = *out.forcepos[axis] + 1.5 * (position_max - hi.position_endstop);
    return out;
}

// K/extras/homing.py:204-212
RetractPlan plan_retract(const std::vector<double>& startpos, const std::vector<double>& homepos, double retract_dist) {
    const std::vector<double> axes_d = zip_sub(homepos, startpos);
    const double move_d = move_distance(axes_d);
    const double q = pynum::py_div(retract_dist, move_d);
    const double retract_r = q < 1.0 ? q : 1.0;                        // min(1., q): 1. unless q is smaller
    RetractPlan out;
    for (size_t i = 0; i < std::min(homepos.size(), axes_d.size()); i++) out.retractpos.push_back(homepos[i] - axes_d[i] * retract_r);
    for (size_t i = 0; i < std::min(out.retractpos.size(), axes_d.size()); i++) out.startpos.push_back(out.retractpos[i] - axes_d[i] * retract_r);
    return out;
}

// K/extras/homing.py:55-66
double calc_endstop_rate(const std::vector<double>& startpos, const std::vector<double>& movepos, double speed, const std::vector<double>& steps) {
    const std::vector<double> axes_d = zip_sub(movepos, startpos);
    const double move_d = move_distance(axes_d);
    const double move_t = pynum::py_div(move_d, speed);
    if (steps.empty()) throw KcError("max() arg is an empty sequence");   // an endstop without steppers
    double max_steps = steps[0];                                        // max(): a later item replaces the current one only when it is greater
    for (size_t i = 1; i < steps.size(); i++) {
        if (steps[i] > max_steps) max_steps = steps[i];
    }
    if (max_steps <= 0.) return .001;
    return pynum::py_div(move_t, max_steps);
}

// K/extras/homing.py:13-23
std::shared_ptr<Completion> multi_complete(Printer& printer, const std::vector<std::shared_ptr<Completion>>& completions) {
    if (completions.size() == 1) return completions[0];
    // Build completion that waits for all completions. The Python callback returns the list of the results; Value carries no list (reactor.h) and no reader
    // takes this result (toolhead.py:512-519 tests and waits on the drip completion only), so the callback returns true, the truth value of that list.
    std::shared_ptr<Completion> cp = printer.register_callback([completions](double) -> Value {
        for (const std::shared_ptr<Completion>& c : completions) c->wait();
        return Value{true};
    });
    // If any completion indicates an error, then exit main completion early
    for (const std::shared_ptr<Completion>& c : completions) {
        printer.register_callback([cp, c](double) -> Value {
            if (value_is_true(c->wait())) {
                cp->complete(Value{int64_t(1)});
                return Value{};
            }
            return Value{int64_t(0)};
        });
    }
    return cp;
}

// ---- StepperPosition ----

// K/extras/homing.py:27-33
StepperPosition::StepperPosition(McuStepperImpl* stepper, std::string endstop_name_in) : endstop_name(std::move(endstop_name_in)), stepper_(stepper) {
    stepper_name = stepper_->get_name();
    start_pos = stepper_->get_mcu_position();
    start_cmd_pos_ = stepper_->mcu_to_commanded_position(start_pos);
}

// K/extras/homing.py:34-36
void StepperPosition::note_home_end(double trigger_time) {
    halt_pos = stepper_->get_mcu_position();
    trig_pos = stepper_->get_past_mcu_position(trigger_time);
}

// K/extras/homing.py:37-42: a skew only reaches logging.warning, which no channel records
void StepperPosition::verify_no_probe_skew(const std::vector<double>&) {
    const int64_t new_start_pos = stepper_->get_mcu_position(start_cmd_pos_);
    if (new_start_pos != start_pos) {
        // logging.warning("Stepper '%s' position skew after probe: pos %d now %d", ...): not recorded
    }
}

// ---- HomingMove ----

// K/extras/homing.py:46-52
HomingMove::HomingMove(Printer& printer, std::vector<std::pair<EndstopObject*, std::string>> endstops, ToolHeadImpl* toolhead)
    : printer_(printer), endstops_(std::move(endstops)), toolhead_(toolhead) {
    if (toolhead_ == nullptr) toolhead_ = printer_.lookup_as<ToolHeadImpl>("toolhead").get();
}

// K/extras/homing.py:53-54
std::vector<EndstopObject*> HomingMove::get_mcu_endstops() const {
    std::vector<EndstopObject*> out;
    for (const std::pair<EndstopObject*, std::string>& es : endstops_) out.push_back(es.first);
    return out;
}

// K/extras/homing.py:75-152 (H.13)
std::vector<double> HomingMove::homing_move(const std::vector<double>&, double, bool, bool, bool) { throw NotPortedError("HomingMove.homing_move", 3); }

// K/extras/homing.py:153-159
std::optional<std::string> HomingMove::check_no_movement() const {
    if (printer_.start_args().debuginput) return std::nullopt;
    for (const StepperPosition& sp : stepper_positions_) {
        if (sp.trig_pos.has_value() && sp.start_pos == *sp.trig_pos) return sp.endstop_name;
    }
    return std::nullopt;
}

// ---- Homing ----

// K/extras/homing.py:163-168
Homing::Homing(Printer& printer) : printer_(printer), toolhead_(printer.lookup_as<ToolHeadImpl>("toolhead").get()) {}

// K/extras/homing.py:169-170
void Homing::set_axes(std::vector<int> axes) { changed_axes_ = std::move(axes); }

// K/extras/homing.py:171-172
const std::vector<int>& Homing::get_axes() const { return changed_axes_; }

// K/extras/homing.py:186-236 (H.13)
void Homing::home_rails(const std::vector<std::shared_ptr<PrinterRail>>&, const std::vector<std::optional<double>>&, const std::vector<std::optional<double>>&) {
    throw NotPortedError("Homing.home_rails", 3);
}

// the testing seam of contract Changes 93: H.13's home_rails reads the hook in place of rail.get_endstops() (homing.py:195)
void Homing::set_endstops_hook(HomingEndstopsFn fn) { endstops_hook_ = std::move(fn); }

}  // namespace ph::kc
