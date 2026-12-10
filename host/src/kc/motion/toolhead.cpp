// SPDX-License-Identifier: GPL-3.0-only
// ToolHeadImpl and LookAheadQueue (contract 6.2, N.8, N.9): K/toolhead.py:117-130, 211-366, 367-384, 458-459, 503-507, 586-675, 676-678.
// See toolhead_impl.h.
#include "toolhead_impl.h"
#include "calc.h"
#include "motion_shell.h"
#include "move.h"
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/step.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_args.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/pynum.h>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

namespace {

constexpr const char* kSetVelocityLimitHelp = "Set printer velocity limits";   // K/toolhead.py:626

// Python's "%.6f" % value: C's %.6f, except that every NaN prints "nan" (C prints a negative NaN as "-nan"); 400 bytes hold the longest finite result
std::string fmt_6f(double value) {
    if (std::isnan(value)) return "nan";
    char buf[400];
    std::snprintf(buf, sizeof buf, "%.6f", value);
    return buf;
}

// K/toolhead.py:291-295: the default modules, in order
constexpr const char* const kDefaultModules[] = {"gcode_move", "homing", "idle_timeout", "statistics", "manual_probe", "tuning_tower"};

}  // namespace

// the release of a queued move (retires plan 2's shell "Move.release"): a Move is owned by the queue and freed here
void MoveDelete::operator()(Move* move) const { delete move; }

// K/toolhead.py:117-121
LookAheadQueue::LookAheadQueue(ToolHeadImpl& toolhead) : toolhead_(toolhead), junction_flush_(LOOKAHEAD_FLUSH_TIME) {}

// K/toolhead.py:123-124
void LookAheadQueue::set_flush_time(double flush_time) { junction_flush_ = flush_time; }

// K/toolhead.py:126-130
Move* LookAheadQueue::get_last() const { return queue_.empty() ? nullptr : queue_.back().get(); }

// K/toolhead.py:212-295
ToolHeadImpl::ToolHeadImpl(Printer& printer, Config& config) : printer_(printer), lookahead_(*this) {
    for (const ObjectEntry& e : printer.lookup_objects("mcu")) {
        McuModel* mcu = dynamic_cast<McuModel*>(e.obj.get());
        if (!mcu) throw KcError("ToolHead: the object '" + e.name + "' is not an mcu");
        all_mcus_.push_back(mcu);
    }
    if (all_mcus_.empty()) throw KcError("ToolHead: no mcu object");
    lookahead_.set_flush_time(BUFFER_TIME_HIGH);
    // velocity and acceleration control
    max_velocity_ = as_real(config.getfloat("max_velocity", std::nullopt, {}, {}, PyNum::real(0.)));
    max_accel_ = as_real(config.getfloat("max_accel", std::nullopt, {}, {}, PyNum::real(0.)));
    double min_cruise_ratio = 0.5;
    if (is_none(config.getfloat("minimum_cruise_ratio", Dflt(PyVal::none())))) {
        const PyVal req_accel_to_decel = config.getfloat("max_accel_to_decel", Dflt(PyVal::none()), {}, {}, PyNum::real(0.));
        if (!is_none(req_accel_to_decel)) {
            config.deprecate("max_accel_to_decel");
            const double ratio = pynum::py_div(as_real(req_accel_to_decel), max_accel_);
            min_cruise_ratio = 1. - (ratio < 1. ? ratio : 1.);   // 1. - min(1., req_accel_to_decel / max_accel)
        }
    }
    min_cruise_ratio_ = as_real(config.getfloat("minimum_cruise_ratio", Dflt(PyVal::real(min_cruise_ratio)), PyNum::real(0.), {}, {}, PyNum::real(1.)));
    square_corner_velocity_ = as_real(config.getfloat("square_corner_velocity", Dflt(PyVal::real(5.)), PyNum::real(0.)));
    const mcalc::JunctionCalc junction = mcalc::calc_junction(square_corner_velocity_, max_accel_, min_cruise_ratio_);
    junction_deviation_ = junction.junction_deviation;
    max_accel_to_decel_ = junction.max_accel_to_decel;
    // input pause tracking
    can_pause_ = !all_mcus_[0]->is_fileoutput();
    // flush tracking
    flush_timer_ = printer.register_timer(lbl::ToolHeadFlushHandler, [this](double t) { return flush_handler(t); }, kNever);
    // the trapq is a member; the dummy extruder stands in until PrinterExtruder takes its place
    dummy_extruder_ = std::make_unique<DummyExtruder>();
    extruder_ = dummy_extruder_.get();
    // create the kinematics class (toolhead.py:270-281): a ConfigError, a PinError and a NotPortedError pass, anything else is the wrap's ConfigError
    const std::string kin_name = as_str(config.get("kinematics"));
    if (kin_name != "cartesian") throw ConfigError("Error loading kinematics '" + kin_name + "'");   // deviation: only cartesian is built
    try {
        kin_ = std::make_unique<CartKinematics>(*this, config);
    } catch (const ConfigError&) {
        throw;
    } catch (const PinError&) {
        throw;
    } catch (const NotPortedError&) {
        throw;
    } catch (const std::exception&) {
        throw ConfigError("Error loading kinematics '" + kin_name + "'");
    }
    // register commands (toolhead.py:283-288): the bodies (:619-675) run after the cut; only SET_VELOCITY_LIMIT passes a desc
    GCodeDispatch& gcode = printer.gcode();
    // K/toolhead.py:615-618 _calc_junction_deviation, as the constructor computes it
    auto calc_junction_deviation = [this] {
        const mcalc::JunctionCalc j = mcalc::calc_junction(square_corner_velocity_, max_accel_, min_cruise_ratio_);
        junction_deviation_ = j.junction_deviation;
        max_accel_to_decel_ = j.max_accel_to_decel;
    };
    // K/toolhead.py:619-622: P in milliseconds
    gcode.register_command("G4", lbl::ToolHeadCmdG4, [this](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        const double delay = pynum::py_div(gcmd.get_float_or("P", 0., 0.), 1000.);
        dwell(delay);
        return ph::gc::Step::done();
    });
    // K/toolhead.py:623-625
    gcode.register_command("M400", lbl::ToolHeadCmdM400, [this](ph::gc::GCodeCommand&) -> ph::gc::Step {
        wait_moves();
        return ph::gc::Step::done();
    });
    // K/toolhead.py:627-660 (printer.set_rollover_info has no counterpart: no kc channel records the rollover text)
    gcode.register_command("SET_VELOCITY_LIMIT", lbl::ToolHeadCmdSETVELOCITYLIMIT, [this, calc_junction_deviation](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        const std::optional<double> max_velocity = get_float_opt(gcmd, "VELOCITY", std::nullopt, std::nullopt, 0.);
        const std::optional<double> max_accel = get_float_opt(gcmd, "ACCEL", std::nullopt, std::nullopt, 0.);
        const std::optional<double> square_corner_velocity = get_float_opt(gcmd, "SQUARE_CORNER_VELOCITY", 0.);
        std::optional<double> min_cruise_ratio = get_float_opt(gcmd, "MINIMUM_CRUISE_RATIO", 0., std::nullopt, std::nullopt, 1.);
        if (!min_cruise_ratio) {
            const std::optional<double> req_accel_to_decel = get_float_opt(gcmd, "ACCEL_TO_DECEL", std::nullopt, std::nullopt, 0.);
            if (req_accel_to_decel && max_accel)
                min_cruise_ratio = 1. - pynum::py_min(1., pynum::py_div(*req_accel_to_decel, *max_accel));
            else if (req_accel_to_decel && !max_accel)
                min_cruise_ratio = 1. - pynum::py_min(1., pynum::py_div(*req_accel_to_decel, max_accel_));
        }
        if (max_velocity) max_velocity_ = *max_velocity;
        if (max_accel) max_accel_ = *max_accel;
        if (square_corner_velocity) square_corner_velocity_ = *square_corner_velocity;
        if (min_cruise_ratio) min_cruise_ratio_ = *min_cruise_ratio;
        calc_junction_deviation();
        const std::string msg = "max_velocity: " + fmt_6f(max_velocity_) + "\nmax_accel: " + fmt_6f(max_accel_) + "\nminimum_cruise_ratio: " +
                                fmt_6f(min_cruise_ratio_) + "\nsquare_corner_velocity: " + fmt_6f(square_corner_velocity_);
        // respond_info(msg, log=False): the log flag writes no kc channel
        if (!max_velocity && !max_accel && !square_corner_velocity && !min_cruise_ratio) gcmd.respond_info(msg);
        return ph::gc::Step::done();
    }, false, std::string(kSetVelocityLimitHelp));
    // K/toolhead.py:661-675: S, else the minimum of P and T
    gcode.register_command("M204", lbl::ToolHeadCmdM204, [this, calc_junction_deviation](ph::gc::GCodeCommand& gcmd) -> ph::gc::Step {
        std::optional<double> accel = get_float_opt(gcmd, "S", std::nullopt, std::nullopt, 0.);
        if (!accel) {
            const std::optional<double> p = get_float_opt(gcmd, "P", std::nullopt, std::nullopt, 0.);
            const std::optional<double> t = get_float_opt(gcmd, "T", std::nullopt, std::nullopt, 0.);
            if (!p || !t) {
                gcmd.respond_info("Invalid M204 command \"" + gcmd.commandline() + "\"");
                return ph::gc::Step::done();
            }
            accel = pynum::py_min(*p, *t);
        }
        max_accel_ = *accel;
        calc_junction_deviation();
        return ph::gc::Step::done();
    });
    // K/toolhead.py:583-585: a plan 4 shell (D10, Q2)
    printer.register_event_handler("klippy:shutdown", lbl::ToolHeadHandleShutdown, motion_shell_event(lbl::ToolHeadHandleShutdown, 4));
    // load some default modules
    for (const char* module_name : kDefaultModules) printer.load_object(config, module_name, Printer::OnMissing::Raise, lbl::ToolHeadInit);
}

// K/toolhead.py:297-326
void ToolHeadImpl::advance_flush_time(double flush_time) {
    flush_time = pynum::py_max(flush_time, last_flush_time_);
    // generate steps via itersolve
    const double sg_flush_want = pynum::py_min(flush_time + STEPCOMPRESS_FLUSH_TIME, print_time_ - kin_flush_delay_);
    const double sg_flush_time = pynum::py_max(sg_flush_want, flush_time);
    // the list is read by index: a generator may not append, but the Python loop would see it
    for (size_t i = 0; i < step_generators_.size(); i++) step_generators_[i](sg_flush_time);
    min_restart_time_ = pynum::py_max(min_restart_time_, sg_flush_time);
    // free trapq entries that are no longer needed
    double clear_history_time = clear_history_time_;
    if (!can_pause_) clear_history_time = flush_time - MOVE_HISTORY_EXPIRE;
    const double free_time = sg_flush_time - kin_flush_delay_;
    trapq_.finalize_moves(free_time, clear_history_time);
    extruder_->update_move_time(free_time, clear_history_time);
    // flush stepcompress and mcu steppersync
    for (McuModel* m : all_mcus_) m->flush_moves(flush_time, clear_history_time);
    last_flush_time_ = flush_time;
}

// K/toolhead.py:327-336
void ToolHeadImpl::calc_print_time() {
    const double curtime = printer_.reactor().monotonic();
    const double est_print_time = all_mcus_[0]->estimated_print_time(curtime);
    double kin_time = pynum::py_max(est_print_time + MIN_KIN_TIME, min_restart_time_);
    kin_time += kin_flush_delay_;
    const double min_print_time = pynum::py_max(est_print_time + BUFFER_TIME_START, kin_time);
    if (min_print_time > print_time_) {
        print_time_ = min_print_time;
        EventArgs args;
        args.values = {Value(curtime), Value(est_print_time), Value(print_time_)};
        printer_.send_event("toolhead:sync_print_time", args);
    }
}

// K/toolhead.py:367-373
void ToolHeadImpl::flush_lookahead() {
    // transit from "NeedPrime"/"Priming"/"Drip"/main state to "NeedPrime"
    lookahead_.flush();
    special_queuing_state_ = "NeedPrime";
    need_check_pause_ = -1.;
    lookahead_.set_flush_time(BUFFER_TIME_HIGH);
    check_stall_time_ = 0.;
}

// K/toolhead.py:374-377
void ToolHeadImpl::flush_step_generation() {
    flush_lookahead();
    advance_flush_time(step_gen_time_);
    min_restart_time_ = pynum::py_max(min_restart_time_, print_time_);
}

// K/toolhead.py:378-384
double ToolHeadImpl::get_last_move_time() {
    if (!special_queuing_state_.empty()) {
        flush_lookahead();
        calc_print_time();
    } else {
        lookahead_.flush();
    }
    return print_time_;
}

// K/toolhead.py:592-599
void ToolHeadImpl::note_step_generation_scan_time(double delay, double old_delay) {
    flush_step_generation();
    if (old_delay != 0.) {   // `if old_delay:`
        auto it = std::find(kin_flush_times_.begin(), kin_flush_times_.end(), old_delay);
        if (it == kin_flush_times_.end()) throw KcError("ValueError: " + std::to_string(old_delay) + " is not in list");   // list.index
        kin_flush_times_.erase(it);
    }
    if (delay != 0.) kin_flush_times_.push_back(delay);
    std::vector<double> all = kin_flush_times_;   // max(self.kin_flush_times + [SDS_CHECK_TIME])
    all.push_back(SDS_CHECK_TIME);
    double new_delay = all[0];
    for (size_t i = 1; i < all.size(); i++) new_delay = pynum::py_max(new_delay, all[i]);
    kin_flush_delay_ = new_delay;
}

// K/toolhead.py:600-605: with an empty queue the callback runs at once with the last move time, otherwise _process_moves calls it with the end of the last move
void ToolHeadImpl::register_lookahead_callback(std::function<void(double)> cb) {
    Move* last_move = lookahead_.get_last();
    if (last_move == nullptr) {
        cb(get_last_move_time());
        return;
    }
    last_move->timing_callbacks.push_back(std::move(cb));
}

// K/toolhead.py:590-591
void ToolHeadImpl::register_step_generator(std::function<void(double)> sg) { step_generators_.push_back(std::move(sg)); }

// K/toolhead.py:458-459
std::vector<double> ToolHeadImpl::get_position() { return commanded_pos_; }

// K/toolhead.py:472-483: the checks run before any state change; the kinematics' check_move is mvk's
void ToolHeadImpl::move(const std::vector<double>& newpos, double speed) {
    std::unique_ptr<Move, MoveDelete> move(new Move(*this, commanded_pos_, newpos, speed));
    if (move->move_d == 0.) return;   // `if not move.move_d:`
    if (move->is_kinematic_move) kin_->check_move(*move);
    if (move->axes_d[3] != 0.) extruder_->check_move(*move);   // `if move.axes_d[3]:`
    commanded_pos_ = move->end_pos;
    lookahead_.add_move(std::move(move));
    if (print_time_ > need_check_pause_) check_pause();
}

// K/toolhead.py:503-505
void ToolHeadImpl::set_extruder(MotionExtruder& extruder, double extrude_pos) {
    extruder_ = &extruder;
    commanded_pos_[3] = extrude_pos;
}

// K/toolhead.py:676-678
void toolhead_add_printer_objects(Printer& printer, Config& config) {
    Config section = config.getsection("printer");
    printer.add_object("toolhead", std::make_shared<ToolHeadImpl>(printer, section), lbl::AddPrinterObjects);
}

// ---- plan 3 (contract 4.11, 4.17; mva): NotPortedError stubs of T0.7 ----

// K/toolhead.py:491-494
void ToolHeadImpl::dwell(double delay) {
    const double next_print_time = get_last_move_time() + pynum::py_max(0., delay);
    advance_move_time(next_print_time);
    check_pause();
}

// K/toolhead.py:495-502: file output never pauses (can_pause_ is false), so the loop's only reachable exit is the break
void ToolHeadImpl::wait_moves() {
    flush_lookahead();
    const double eventtime = printer_.reactor().monotonic();
    while (special_queuing_state_.empty() || print_time_ >= all_mcus_[0]->estimated_print_time(eventtime)) {
        if (!can_pause_) break;
        throw NotPortedError("ToolHead.wait_moves: pause", 5);   // reactor.pause(eventtime + 0.100): live input only (contract Changes 31)
    }
}

// K/toolhead.py:460-467
void ToolHeadImpl::set_position(const std::vector<double>& newpos, const std::vector<int>& homing_axes) {
    flush_step_generation();
    trapq_.set_position(print_time_, newpos[0], newpos[1], newpos[2]);
    commanded_pos_ = newpos;   // self.commanded_pos[:] = newpos
    kin_->set_position(newpos, homing_axes);
    printer_.send_event("toolhead:set_position");
}

// K/toolhead.py:484-490: the entries of coord that are not None replace the commanded values (curpos[i] = coord[i]: at() raises as the list's IndexError)
void ToolHeadImpl::manual_move(const std::vector<std::optional<double>>& coord, double speed) {
    std::vector<double> curpos = commanded_pos_;
    for (size_t i = 0; i < coord.size(); i++)
        if (coord[i].has_value()) curpos.at(i) = *coord[i];
    move(curpos, speed);
    printer_.send_event("toolhead:manual_move");
}

// K/toolhead.py:525-551: a DripModeEndSignal of _update_drip_move_time passes through process_moves and LookAheadQueue::flush (whose erase of the prefix
// comes after the call), so the queue still holds the move and reset() clears it
void ToolHeadImpl::drip_move(const std::vector<double>& newpos, double speed, std::shared_ptr<Completion> drip_completion) {
    dwell(kin_flush_delay_);
    // transition from "NeedPrime"/"Priming"/main state to "Drip" state
    lookahead_.flush();
    special_queuing_state_ = "Drip";
    need_check_pause_ = kNever;
    printer_.update_timer(flush_timer_, kNever);
    do_kick_flush_timer_ = false;
    lookahead_.set_flush_time(BUFFER_TIME_HIGH);
    check_stall_time_ = 0.;
    drip_completion_ = std::move(drip_completion);
    // submit move
    try {
        move(newpos, speed);
    } catch (const CommandError&) {   // except self.printer.command_error
        printer_.update_timer(flush_timer_, kNow);
        flush_step_generation();
        throw;
    }
    // transmit move in "drip" mode
    try {
        lookahead_.flush();
    } catch (const DripModeEndSignal&) {
        lookahead_.reset();
        trapq_.finalize_moves(kNever, 0.);
    }
    // exit "Drip" state
    printer_.update_timer(flush_timer_, kNow);
    flush_step_generation();
}

// K/toolhead.py:606-612
void ToolHeadImpl::note_mcu_movequeue_activity(double mq_time, bool set_step_gen_time) {
    need_flush_time_ = pynum::py_max(need_flush_time_, mq_time);
    if (set_step_gen_time) step_gen_time_ = pynum::py_max(step_gen_time_, mq_time);
    if (do_kick_flush_timer_) {
        do_kick_flush_timer_ = false;
        printer_.update_timer(flush_timer_, kNow);
    }
}

// K/toolhead.py:565-568
ToolHead::BusyInfo ToolHeadImpl::check_busy(double eventtime) {
    const double est_print_time = all_mcus_[0]->estimated_print_time(eventtime);
    const bool lookahead_empty = lookahead_.empty();
    return BusyInfo{print_time_, est_print_time, lookahead_empty};
}

// the attribute toolhead.print_time
double ToolHeadImpl::get_print_time() const { return print_time_; }

// the attribute toolhead.commanded_pos
std::vector<double> ToolHeadImpl::get_commanded_pos() const { return commanded_pos_; }

// toolhead.get_extruder().get_name()
std::string ToolHeadImpl::get_extruder_name() { return extruder_->get_name(); }

// K/toolhead.py:468-471
void ToolHeadImpl::limit_next_junction_speed(double speed) {
    Move* last_move = lookahead_.get_last();
    if (last_move != nullptr) last_move->limit_next_junction_speed(speed);
}

// K/toolhead.py:569-582: res = dict(self.kin.get_status(eventtime)); res.update({...})
StatusVal ToolHeadImpl::get_status(double eventtime) { return status_with(kin_->get_status(eventtime), eventtime); }

// K/toolhead.py:570-581: the nine keys in update() order; set() keeps the place of a key the kinematics already hold, as dict.update does
StatusVal ToolHeadImpl::status_with(StatusVal kin_status, double eventtime) const {
    const double print_time = print_time_;
    const double estimated_print_time = all_mcus_[0]->estimated_print_time(eventtime);
    StatusVal res = std::move(kin_status);
    res.set("print_time", StatusVal::real(print_time))
        .set("stalls", StatusVal::integer(print_stall_))
        .set("estimated_print_time", StatusVal::real(estimated_print_time))
        .set("extruder", StatusVal::str(extruder_->get_name()))
        .set("position", StatusVal::coord(commanded_pos_[0], commanded_pos_[1], commanded_pos_[2], commanded_pos_[3]))
        .set("max_velocity", StatusVal::real(max_velocity_))
        .set("max_accel", StatusVal::real(max_accel_))
        .set("minimum_cruise_ratio", StatusVal::real(min_cruise_ratio_))
        .set("square_corner_velocity", StatusVal::real(square_corner_velocity_));
    return res;
}

// K/toolhead.py:317-326
void ToolHeadImpl::advance_move_time(double next_print_time) {
    const double pt_delay = kin_flush_delay_ + STEPCOMPRESS_FLUSH_TIME;
    double flush_time = pynum::py_max(last_flush_time_, print_time_ - pt_delay);
    print_time_ = pynum::py_max(print_time_, next_print_time);
    const double want_flush_time = pynum::py_max(flush_time, print_time_ - pt_delay);
    while (true) {
        flush_time = pynum::py_min(flush_time + MOVE_BATCH_TIME, want_flush_time);
        advance_flush_time(flush_time);
        if (flush_time >= want_flush_time) break;
    }
}

// K/toolhead.py:337-366
void ToolHeadImpl::process_moves(const std::vector<Move*>& moves) {
    // resync print_time if necessary
    if (!special_queuing_state_.empty()) {
        if (special_queuing_state_ != "Drip") {
            // transition from "NeedPrime"/"Priming" state to main state
            special_queuing_state_.clear();
            need_check_pause_ = -1.;
        }
        calc_print_time();
    }
    // queue moves into trapezoid motion queue (trapq)
    double next_move_time = print_time_;
    for (Move* move : moves) {
        if (move->is_kinematic_move)
            trapq_.append(next_move_time, move->accel_t, move->cruise_t, move->decel_t, move->start_pos[0], move->start_pos[1], move->start_pos[2], move->axes_r[0],
                          move->axes_r[1], move->axes_r[2], move->start_v, move->cruise_v, move->accel);
        if (move->axes_d[3] != 0.) extruder_->move(next_move_time, *move);   // `if move.axes_d[3]:`
        next_move_time = next_move_time + move->accel_t + move->cruise_t + move->decel_t;
        // read by index and called through a copy: a callback may append to the list (the Python loop would see the new entry)
        for (size_t k = 0; k < move->timing_callbacks.size(); k++) {
            const std::function<void(double)> cb = move->timing_callbacks[k];
            cb(next_move_time);
        }
    }
    // generate steps for moves
    if (!special_queuing_state_.empty()) update_drip_move_time(next_move_time);
    note_mcu_movequeue_activity(next_move_time + kin_flush_delay_, true);
    advance_move_time(next_move_time);
}

// K/toolhead.py:385-416
void ToolHeadImpl::check_pause() {
    const double eventtime = printer_.reactor().monotonic();
    const double est_print_time = all_mcus_[0]->estimated_print_time(eventtime);
    const double buffer_time = print_time_ - est_print_time;
    if (!special_queuing_state_.empty()) {
        if (check_stall_time_ != 0.) {   // `if self.check_stall_time:`
            // was in "NeedPrime" state and got there from idle input
            if (est_print_time < check_stall_time_) print_stall_ += 1;
            check_stall_time_ = 0.;
        }
        // transition from "NeedPrime"/"Priming" state to "Priming" state
        special_queuing_state_ = "Priming";
        need_check_pause_ = -1.;
        if (!priming_timer_) priming_timer_ = printer_.register_timer(lbl::ToolHeadPrimingHandler, [this](double t) { return priming_handler(t); });
        const double wtime = eventtime + pynum::py_max(0.100, buffer_time - BUFFER_TIME_LOW);
        printer_.update_timer(priming_timer_, wtime);
    }
    // check if there are lots of queued moves and pause if so
    while (true) {
        const double pause_time = buffer_time - BUFFER_TIME_HIGH;
        if (pause_time <= 0.) break;
        if (!can_pause_) {
            need_check_pause_ = kNever;
            return;
        }
        throw NotPortedError("ToolHead._check_pause: pause", 5);   // reactor.pause(eventtime + min(1., pause_time)): live input only (contract Changes 31)
    }
    // in main state - defer pause checking until needed
    if (special_queuing_state_.empty()) need_check_pause_ = est_print_time + BUFFER_TIME_HIGH + 0.100;
}

// K/toolhead.py:417-427
double ToolHeadImpl::priming_handler(double) {
    const TimerPtr keep = priming_timer_;   // the timer owns this callable: keep it alive while the member is reset
    printer_.unregister_timer(priming_timer_);
    priming_timer_ = nullptr;
    try {
        if (special_queuing_state_ == "Priming") {
            flush_lookahead();
            check_stall_time_ = print_time_;
        }
    } catch (const NotPortedError&) {
        throw;
    } catch (const std::exception&) {
        printer_.invoke_shutdown("Exception in priming_handler");
    }
    return kNever;
}

// K/toolhead.py:428-456
double ToolHeadImpl::flush_handler(double eventtime) {
    try {
        const double est_print_time = all_mcus_[0]->estimated_print_time(eventtime);
        if (special_queuing_state_.empty()) {
            // in "main" state - flush lookahead if buffer runs low
            const double print_time = print_time_;
            const double buffer_time = print_time - est_print_time;
            if (buffer_time > BUFFER_TIME_LOW) {
                // running normally - reschedule check
                return eventtime + buffer_time - BUFFER_TIME_LOW;
            }
            // under ran low buffer mark - flush lookahead queue
            flush_lookahead();
            if (print_time != print_time_) check_stall_time_ = print_time_;
        }
        // in "NeedPrime"/"Priming" state - flush queues if needed
        for (;;) {
            const double end_flush = need_flush_time_ + BGFLUSH_EXTRA_TIME;
            if (last_flush_time_ >= end_flush) {
                do_kick_flush_timer_ = true;
                return kNever;
            }
            const double buffer_time = last_flush_time_ - est_print_time;
            if (buffer_time > BGFLUSH_LOW_TIME) return eventtime + buffer_time - BGFLUSH_LOW_TIME;
            const double ftime = est_print_time + BGFLUSH_LOW_TIME + BGFLUSH_BATCH_TIME;
            advance_flush_time(pynum::py_min(end_flush, ftime));
        }
    } catch (const NotPortedError&) {
        throw;
    } catch (const std::exception&) {
        printer_.invoke_shutdown("Exception in flush_handler");
    }
    return kNever;
}

// K/toolhead.py:509-523: one flush group per DRIP_SEGMENT_TIME segment; file output never pauses (can_pause_ is false), so the wait branch is a plan 5 shell
void ToolHeadImpl::update_drip_move_time(double next_print_time) {
    const double flush_delay = DRIP_TIME + STEPCOMPRESS_FLUSH_TIME + kin_flush_delay_;
    while (print_time_ < next_print_time) {
        if (drip_completion_->test()) throw DripModeEndSignal();
        const double curtime = printer_.reactor().monotonic();
        const double est_print_time = all_mcus_[0]->estimated_print_time(curtime);
        const double wait_time = print_time_ - est_print_time - flush_delay;
        if (wait_time > 0. && can_pause_) {
            // pause before sending more steps: drip_completion.wait(curtime + wait_time), live input only (contract Changes 31)
            throw NotPortedError("ToolHead._update_drip_move_time: pause", 5);
        }
        const double npt = pynum::py_min(print_time_ + DRIP_SEGMENT_TIME, next_print_time);
        note_mcu_movequeue_activity(npt + kin_flush_delay_, true);
        advance_move_time(npt);
    }
}

}  // namespace ph::kc
