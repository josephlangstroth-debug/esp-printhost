// SPDX-License-Identifier: GPL-3.0-only
// Homing and HomingMove (contract 4.17, hom): K/extras/homing.py:13-236 and the arithmetic of K/kinematics/cartesian.py:81-90. Plan 3 H.11: the arithmetic,
// multi_complete, StepperPosition, the HomingMove frame and the Homing state; H.13: HomingMove::calc_toolhead_pos and homing_move, Homing::home_rails and
// its trigger and adjustment maps. See homing_impl.h.
#include "homing_impl.h"
#include "kinematics_impl.h"
#include "toolhead_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/pynum.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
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

// K/extras/homing.py:67-74
std::vector<double> HomingMove::calc_toolhead_pos(std::map<std::string, double> kin_spos, const std::map<std::string, int64_t>& offsets) {
    CartKinematics& kin = toolhead_->get_kinematics();
    for (const std::shared_ptr<McuStepperImpl>& stepper : kin.get_steppers()) {
        const std::string sname = stepper->get_name();
        const auto off = offsets.find(sname);
        const int64_t steps = off == offsets.end() ? 0 : off->second;   // offsets.get(sname, 0)
        kin_spos[sname] += static_cast<double>(steps) * stepper->step_dist();
    }
    const std::vector<double> thpos = toolhead_->get_position();
    std::vector<double> out = kin.calc_position(kin_spos);
    out.resize(3);                                                       // list(kin.calc_position(kin_spos))[:3]
    for (size_t i = 3; i < thpos.size(); i++) out.push_back(thpos[i]);   // + thpos[3:]
    return out;
}

// K/extras/homing.py:75-152
std::vector<double> HomingMove::homing_move(const std::vector<double>& movepos, double speed, bool probe_pos, bool triggered, bool check_triggered) {
    // Notify start of homing/probing move
    printer_.send_event("homing:homing_move_begin", EventArgs{{}, this, nullptr});
    // Note start location
    toolhead_->flush_step_generation();
    CartKinematics& kin = toolhead_->get_kinematics();
    std::map<std::string, double> kin_spos;
    for (const std::shared_ptr<McuStepperImpl>& s : kin.get_steppers()) kin_spos[s->get_name()] = s->get_commanded_position();
    std::vector<StepperPosition> positions;   // every stepper of an endstop is an McuStepperImpl (rail.cpp endstop_add_stepper)
    for (const std::pair<EndstopObject*, std::string>& es : endstops_)
        for (McuStepper* s : es.first->get_steppers()) positions.emplace_back(static_cast<McuStepperImpl*>(s), es.second);
    stepper_positions_ = std::move(positions);
    // Start endstop checking
    const double print_time = toolhead_->get_last_move_time();
    std::vector<std::shared_ptr<Completion>> endstop_triggers;
    for (const std::pair<EndstopObject*, std::string>& es : endstops_) {
        // _calc_endstop_rate (:55-66): the step counts of the endstop's steppers between the toolhead position and movepos, in get_steppers() order
        const std::vector<double> startpos = toolhead_->get_position();
        std::vector<double> steps;
        for (McuStepper* ms : es.first->get_steppers()) {
            McuStepperImpl* s = static_cast<McuStepperImpl*>(ms);
            const double from = s->calc_position_from_coord(startpos);
            const double to = s->calc_position_from_coord(movepos);
            steps.push_back(pynum::py_div(std::fabs(from - to), s->step_dist()));
        }
        const double rest_time = calc_endstop_rate(startpos, movepos, speed, steps);
        endstop_triggers.push_back(es.first->home_start(print_time, ENDSTOP_SAMPLE_TIME, ENDSTOP_SAMPLE_COUNT, rest_time, triggered));
    }
    std::shared_ptr<Completion> all_endstop_trigger = multi_complete(printer_, endstop_triggers);
    toolhead_->dwell(HOMING_START_DELAY);
    // Issue move
    std::optional<std::string> error;
    try {
        toolhead_->drip_move(movepos, speed, all_endstop_trigger);
    } catch (const std::exception&) {   // except self.printer.command_error (D9: both types, one body)
        const std::optional<std::string> t = command_error_text(std::current_exception());
        if (!t) throw;
        error = "Error during homing move: " + *t;
    }
    // Wait for endstops to trigger
    std::map<std::string, double> trigger_times;
    const double move_end_print_time = toolhead_->get_last_move_time();
    for (const std::pair<EndstopObject*, std::string>& es : endstops_) {
        double trigger_time = 0.;
        try {
            trigger_time = es.first->home_wait(move_end_print_time);
        } catch (const std::exception&) {   // except self.printer.command_error (D9)
            const std::optional<std::string> t = command_error_text(std::current_exception());
            if (!t) throw;
            if (!error) error = "Error during homing " + es.second + ": " + *t;
            continue;
        }
        if (trigger_time > 0.)
            trigger_times[es.second] = trigger_time;
        else if (check_triggered && !error)
            error = "No trigger on " + es.second + " after full movement";
    }
    // Determine stepper halt positions
    toolhead_->flush_step_generation();
    for (StepperPosition& sp : stepper_positions_) {
        const auto tt = trigger_times.find(sp.endstop_name);
        sp.note_home_end(tt == trigger_times.end() ? move_end_print_time : tt->second);
    }
    std::vector<double> haltpos, trigpos;
    if (probe_pos) {
        std::map<std::string, int64_t> halt_steps, trig_steps;
        for (const StepperPosition& sp : stepper_positions_) halt_steps[sp.stepper_name] = *sp.halt_pos - sp.start_pos;
        for (const StepperPosition& sp : stepper_positions_) trig_steps[sp.stepper_name] = *sp.trig_pos - sp.start_pos;
        haltpos = trigpos = calc_toolhead_pos(kin_spos, trig_steps);
        if (trig_steps != halt_steps) haltpos = calc_toolhead_pos(kin_spos, halt_steps);
        toolhead_->set_position(haltpos);
        for (StepperPosition& sp : stepper_positions_) sp.verify_no_probe_skew(haltpos);
    } else {
        haltpos = trigpos = movepos;
        std::map<std::string, int64_t> over_steps;
        for (const StepperPosition& sp : stepper_positions_) over_steps[sp.stepper_name] = *sp.halt_pos - *sp.trig_pos;
        bool any_over = false;   // any(over_steps.values())
        for (const std::pair<const std::string, int64_t>& o : over_steps) any_over = any_over || o.second != 0;
        if (any_over) {
            toolhead_->set_position(movepos);
            std::map<std::string, double> halt_kin_spos;
            for (const std::shared_ptr<McuStepperImpl>& s : kin.get_steppers()) halt_kin_spos[s->get_name()] = s->get_commanded_position();
            haltpos = calc_toolhead_pos(halt_kin_spos, over_steps);
        }
        toolhead_->set_position(haltpos);
    }
    // Signal homing/probing move complete
    try {
        printer_.send_event("homing:homing_move_end", EventArgs{{}, this, nullptr});
    } catch (const std::exception&) {   // except self.printer.command_error (D9)
        const std::optional<std::string> t = command_error_text(std::current_exception());
        if (!t) throw;
        if (!error) error = *t;
    }
    if (error) throw CommandError(*error);
    return trigpos;
}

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

// K/extras/homing.py:173-174
int64_t Homing::get_trigger_position(const std::string& stepper_name) const { return trigger_mcu_pos_.at(stepper_name); }

// K/extras/homing.py:175-176
void Homing::set_stepper_adjustment(const std::string& stepper_name, double adjustment) { adjust_pos_[stepper_name] = adjustment; }

// K/extras/homing.py:177-183: Fill in any None entries in 'coord' with current toolhead position
std::vector<double> Homing::fill_coord(const std::vector<std::optional<double>>& coord) const {
    std::vector<double> thcoord = toolhead_->get_position();
    for (size_t i = 0; i < coord.size(); i++)
        if (coord[i]) thcoord.at(i) = *coord[i];
    return thcoord;
}

// K/extras/homing.py:186-236
void Homing::home_rails(const std::vector<std::shared_ptr<PrinterRail>>& rails, const std::vector<std::optional<double>>& forcepos,
                        const std::vector<std::optional<double>>& movepos) {
    void* rails_arg = const_cast<void*>(static_cast<const void*>(&rails));   // object2 of the two home_rails events (contract 4.10), read only by the handlers
    // Notify of upcoming homing operation
    printer_.send_event("homing:home_rails_begin", EventArgs{{}, this, rails_arg});
    // Alter kinematics class to think printer is at forcepos
    std::vector<int> homing_axes;
    for (int axis = 0; axis < 3; axis++)
        if (forcepos.at(static_cast<size_t>(axis)).has_value()) homing_axes.push_back(axis);
    std::vector<double> startpos = fill_coord(forcepos);
    std::vector<double> homepos = fill_coord(movepos);
    toolhead_->set_position(startpos, homing_axes);
    // Perform first home
    std::vector<std::pair<EndstopObject*, std::string>> endstops;
    if (endstops_hook_) {
        endstops = endstops_hook_();
    } else {
        for (const std::shared_ptr<PrinterRail>& rail : rails)
            for (const std::pair<std::shared_ptr<PinObject>, std::string>& es : rail->get_endstops()) {
                EndstopObject* e = es.first->as_endstop();
                if (e == nullptr) throw KcError("Homing.home_rails: an endstop of rail '" + rail->get_name() + "' is not an endstop object");
                endstops.emplace_back(e, es.second);
            }
    }
    const HomingInfo hi = rails.at(0)->get_homing_info();
    std::unique_ptr<HomingMove> hmove = std::make_unique<HomingMove>(printer_, endstops);
    hmove->homing_move(homepos, hi.speed);
    // Perform second home
    if (hi.retract_dist != 0.) {   // a real is true when non-zero (NaN included)
        // Retract
        startpos = fill_coord(forcepos);
        homepos = fill_coord(movepos);
        const RetractPlan plan = plan_retract(startpos, homepos, hi.retract_dist);   // :204-208, 211-212
        toolhead_->move(plan.retractpos, hi.retract_speed);
        // Home again
        toolhead_->set_position(plan.startpos);
        hmove = std::make_unique<HomingMove>(printer_, endstops);
        hmove->homing_move(homepos, hi.second_homing_speed);
        if (hmove->check_no_movement().has_value())
            throw CommandError("Endstop " + *hmove->check_no_movement() + " still triggered after retract");
    }
    // Signal home operation complete
    toolhead_->flush_step_generation();
    trigger_mcu_pos_.clear();
    for (const StepperPosition& sp : hmove->stepper_positions()) trigger_mcu_pos_[sp.stepper_name] = *sp.trig_pos;
    adjust_pos_.clear();
    printer_.send_event("homing:home_rails_end", EventArgs{{}, this, rails_arg});
    bool any_adjust = false;   // any(self.adjust_pos.values()): only a home_rails_end handler that calls set_stepper_adjustment fills it
    for (const std::pair<const std::string, double>& a : adjust_pos_) any_adjust = any_adjust || a.second != 0.;
    if (any_adjust) {
        // Apply any homing offsets
        CartKinematics& kin = toolhead_->get_kinematics();
        std::vector<double> hpos = toolhead_->get_position();
        std::map<std::string, double> kin_spos;
        for (const std::shared_ptr<McuStepperImpl>& s : kin.get_steppers()) {
            const std::string name = s->get_name();
            const auto adj = adjust_pos_.find(name);
            kin_spos[name] = s->get_commanded_position() + (adj == adjust_pos_.end() ? 0. : adj->second);
        }
        const std::vector<double> newpos = kin.calc_position(kin_spos);
        for (int axis : homing_axes) hpos.at(static_cast<size_t>(axis)) = newpos.at(static_cast<size_t>(axis));
        toolhead_->set_position(hpos);
    }
}

// the testing seam of contract Changes 93: H.13's home_rails reads the hook in place of rail.get_endstops() (homing.py:195)
void Homing::set_endstops_hook(HomingEndstopsFn fn) { endstops_hook_ = std::move(fn); }

}  // namespace ph::kc
