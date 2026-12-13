// SPDX-License-Identifier: GPL-3.0-only
// ToolHeadImpl (contract 4.17, 6.2, N.8, N.9): K/toolhead.py:211-295, 297-335, 367-384, 458-459, 503-505, 586-605, 615-618, 676-678. The constructor, the
// accessors, get_position, set_extruder, the flush chain and the step-generator and look-ahead registrations run in the config phase and are real; move,
// _flush_handler, _handle_shutdown and the four command bodies run after the cut and are shells (D2). Private to host/src/kc/motion; tests reach it
// through this header, so every accessor a test names is public here.
// Plan 3 (contract 4.17, mva): the run-phase declarations; every new function is a NotPortedError stub of T0.7 until its owner implements it (the DummyExtruder
// overrides are defined in extruder.cpp, mve's file; the LookAheadQueue additions in lookahead.cpp).
#pragma once
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/chelper.h>
#include <ph/kc/config.h>
#include <ph/kc/errors.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/reactor.h>
#include <ph/kc/units/gcode_move.h>
#include <ph/kc/units/toolhead.h>
#include "kinematics_impl.h"

namespace ph::kc {

// K/toolhead.py:113, 193-206 (the constants the config phase uses; the BGFLUSH, MOVE_BATCH, DRIP and BUFFER_TIME_LOW ones belong to plan 3)
inline constexpr double LOOKAHEAD_FLUSH_TIME = 0.250;
inline constexpr double BUFFER_TIME_HIGH = 2.0;
inline constexpr double BUFFER_TIME_START = 0.250;
inline constexpr double MIN_KIN_TIME = 0.100;
inline constexpr double STEPCOMPRESS_FLUSH_TIME = 0.050;
inline constexpr double SDS_CHECK_TIME = 0.001;   // step+dir+step filter in stepcompress.c
inline constexpr double MOVE_HISTORY_EXPIRE = 30.;
inline constexpr double BUFFER_TIME_LOW = 1.0, BGFLUSH_LOW_TIME = 0.200, BGFLUSH_BATCH_TIME = 0.200, BGFLUSH_EXTRA_TIME = 0.250, MOVE_BATCH_TIME = 0.500, DRIP_SEGMENT_TIME = 0.050, DRIP_TIME = 0.100;   // toolhead.py:193-206 (plan 3)

// K/toolhead.py:14: the move of the look-ahead queue, defined in move.h (mva MA.6); the queue owns its moves through MoveDelete.
struct Move;
struct MoveDelete {
    void operator()(Move*) const;   // delete move (toolhead.cpp)
};

class ToolHeadImpl;

// K/toolhead.py:117-175: the queue (N.8: construction, set_flush_time, junction_flush; N.9: flush and get_last of an empty queue; add_move and reset are plan 3)
class LookAheadQueue {
public:
    explicit LookAheadQueue(ToolHeadImpl& toolhead);
    LookAheadQueue(const LookAheadQueue&) = delete;
    LookAheadQueue& operator=(const LookAheadQueue&) = delete;
    void set_flush_time(double flush_time);       // toolhead.py:123-124
    Move* get_last() const;                       // :126-130: the last move, null when the queue is empty
    void flush(bool lazy = false);                // :131-182: replaces the shell for a non-empty queue (plan 3); _process_moves of the flushed prefix
    double junction_flush() const { return junction_flush_; }
    // ---- plan 3 (contract 4.17, mva; lookahead.cpp) ----
    void reset();                                              // :122-124
    void add_move(std::unique_ptr<Move, MoveDelete> move);     // :183-191
    bool empty() const;
    // :131-173 (contract Changes 27, a helper 4.17 does not name): resets junction_flush, runs the backward pass and its set_junction calls; returns the
    // number of moves a flush processes (0 when `update_flush_count or not flush_count`); flush(lazy) is plan(lazy) then process_moves of that prefix
    std::size_t plan(bool lazy);

private:
    ToolHeadImpl& toolhead_;
    std::vector<std::unique_ptr<Move, MoveDelete>> queue_;
    double junction_flush_;                       // LOOKAHEAD_FLUSH_TIME
};

// The one type of toolhead.extruder: the dummy of K/kinematics/extruder.py:287-303 and the PrinterExtruder of N.10 (toolhead_impl.h cannot include extruder_impl.h)
class MotionExtruder {
public:
    virtual ~MotionExtruder() = default;
    virtual void update_move_time(double flush_time, double clear_history_time) = 0;   // extruder.py:290-291 and :99-100
    // plan 3 (contract 4.17): the four below are NON-pure with a throwing default (the declaration rule of 4.11); `PrinterExtruder` and `DummyExtruder` override all four
    virtual void check_move(Move&) { throw NotPortedError("MotionExtruder.check_move", 3); }                           // extruder.py:204-230 / DummyExtruder :290-291 (raises move.move_error("Extrude when no extruder present"))
    virtual double calc_junction(const Move&, const Move&) { throw NotPortedError("MotionExtruder.calc_junction", 3); }   // :231-235 / dummy :296-297 (move.max_cruise_v2)
    virtual void move(double, Move&) { throw NotPortedError("MotionExtruder.move", 3); }                              // :236-250 / dummy: not reachable (the dummy's check_move raises first), a KcError
    virtual const std::string& get_name() const { throw NotPortedError("MotionExtruder.get_name", 3); }                // :196-197 / dummy "" (a reference to a function-local static empty string)
};

// K/kinematics/extruder.py:287-303: the extruder of a toolhead that has none. Plan 3 (contract 4.17): the four overrides are DEFINED in extruder.cpp (mve's file)
class DummyExtruder : public MotionExtruder {
public:
    void update_move_time(double, double) override {}
    void check_move(Move& move) override;
    double calc_junction(const Move& prev_move, const Move& move) override;
    void move(double print_time, Move& move) override;
    const std::string& get_name() const override;
};

class ToolHeadImpl : public ToolHead, public MoveTransform {
public:
    // toolhead.py:212-295 in order: all_mcus, the look-ahead queue, the reads, the junction deviation, can_pause, the flush timer (wake NEVER), the trapq, the
    // dummy extruder, the kinematics (inside the wrap of contract 4.1), G4 M400 SET_VELOCITY_LIMIT M204, the shutdown handler, the six default modules
    ToolHeadImpl(Printer& printer, Config& config);
    ToolHeadImpl(const ToolHeadImpl&) = delete;
    ToolHeadImpl& operator=(const ToolHeadImpl&) = delete;

    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }

    // ---- ToolHead (contract 4.17) ----
    void flush_step_generation() override;                                              // toolhead.py:374-377
    void note_step_generation_scan_time(double delay, double old_delay = 0.) override;  // :592-599
    double get_last_move_time() override;                                               // :378-384
    void register_lookahead_callback(std::function<void(double print_time)> cb) override;   // :600-605
    void register_step_generator(std::function<void(double flush_time)> sg) override;   // :590-591: real (CartKinematics calls it at construction)
    // ---- ToolHead, plan 3 (contract 4.11, 4.17; mva): NotPortedError("ToolHead.<fn>", 3) stubs of T0.7 until mva ----
    void dwell(double delay) override;                                                  // :491-494
    void wait_moves() override;                                                         // :495-502
    void set_position(const std::vector<double>& newpos, const std::vector<int>& homing_axes = {}) override;   // :460-467
    void manual_move(const std::vector<std::optional<double>>& coord, double speed) override;                  // :484-490
    void drip_move(const std::vector<double>& newpos, double speed, std::shared_ptr<Completion> drip_completion) override;   // :525-551
    void note_mcu_movequeue_activity(double mq_time, bool set_step_gen_time = false) override;                 // :606-612
    BusyInfo check_busy(double eventtime) override;                                     // :565-568
    double get_print_time() const override;                                             // the attribute toolhead.print_time
    std::vector<double> get_commanded_pos() const override;                             // the attribute toolhead.commanded_pos
    std::string get_extruder_name() override;                                           // toolhead.get_extruder().get_name()
    void limit_next_junction_speed(double speed);                                       // :468-471
    StatusVal get_status(double eventtime) override;                                    // :569-582: status_with(kin_->get_status(eventtime), eventtime)
    StatusVal status_with(StatusVal kin_status, double eventtime) const;                // :571-582: the toolhead's nine keys set on the kinematics' dict (Changes 28)

    // ---- MoveTransform (and ToolHead::get_position: one override serves both) ----
    std::vector<double> get_position() override;                                        // toolhead.py:458-459: the commanded position
    void move(const std::vector<double>& newpos, double speed) override;                // :472-483; a shell until mva: NotPortedError("ToolHead.move", 3)

    // ---- accessors ----
    double max_velocity() const { return max_velocity_; }
    double max_accel() const { return max_accel_; }
    double junction_deviation() const { return junction_deviation_; }
    double max_accel_to_decel() const { return max_accel_to_decel_; }
    double min_cruise_ratio() const { return min_cruise_ratio_; }
    double square_corner_velocity() const { return square_corner_velocity_; }
    double kin_flush_delay() const { return kin_flush_delay_; }
    const std::vector<double>& kin_flush_times() const { return kin_flush_times_; }
    double print_time() const { return print_time_; }
    const std::string& special_queuing_state() const { return special_queuing_state_; }
    bool can_pause() const { return can_pause_; }
    size_t step_generator_count() const { return step_generators_.size(); }
    const std::vector<McuModel*>& all_mcus() const { return all_mcus_; }
    LookAheadQueue& lookahead() { return lookahead_; }
    CartKinematics& get_kinematics() { return *kin_; }                                  // toolhead.py:586-587
    chelper::Trapq* get_trapq() { return &trapq_; }                                     // :588-589
    std::pair<double, double> get_max_velocity() const { return {max_velocity_, max_accel_}; }   // :613-614: (max_velocity, max_accel)
    MotionExtruder& get_extruder() { return *extruder_; }                               // :506-507
    void set_extruder(MotionExtruder& extruder, double extrude_pos);                    // :503-505: stores the extruder and sets commanded_pos[3]
    // the flush chain's state (contract 4.17, Changes 28; mva MA.1)
    double need_check_pause() const { return need_check_pause_; }
    double check_stall_time() const { return check_stall_time_; }
    int print_stall() const { return print_stall_; }
    double last_flush_time() const { return last_flush_time_; }
    double min_restart_time() const { return min_restart_time_; }
    double need_flush_time() const { return need_flush_time_; }
    double step_gen_time() const { return step_gen_time_; }
    bool do_kick_flush_timer() const { return do_kick_flush_timer_; }
    const TimerPtr& flush_timer() const { return flush_timer_; }
    const TimerPtr& priming_timer() const { return priming_timer_; }

private:
    friend class LookAheadQueue;                     // flush calls process_moves (contract Changes 28)
    Printer& printer_;
    std::vector<McuModel*> all_mcus_;                // not owned: the registry holds them
    LookAheadQueue lookahead_;
    std::vector<double> commanded_pos_{0., 0., 0., 0.};
    double max_velocity_ = 0.;
    double max_accel_ = 0.;
    double min_cruise_ratio_ = 0.5;
    double square_corner_velocity_ = 0.;
    double junction_deviation_ = 0.;
    double max_accel_to_decel_ = 0.;
    double check_stall_time_ = 0.;
    int print_stall_ = 0;
    bool can_pause_ = true;
    double need_check_pause_ = -1.;
    double print_time_ = 0.;
    std::string special_queuing_state_ = "NeedPrime";
    TimerPtr flush_timer_;
    TimerPtr priming_timer_;                         // null until the first priming (MA.3 registers and resets it)
    bool do_kick_flush_timer_ = true;
    double last_flush_time_ = 0.;
    double min_restart_time_ = 0.;
    double need_flush_time_ = 0.;
    double step_gen_time_ = 0.;
    double clear_history_time_ = 0.;
    double kin_flush_delay_ = SDS_CHECK_TIME;
    std::vector<double> kin_flush_times_;
    chelper::Trapq trapq_;                           // declared before everything that references it: the kinematics and their steppers die first
    std::vector<std::function<void(double)>> step_generators_;
    std::unique_ptr<DummyExtruder> dummy_extruder_;
    MotionExtruder* extruder_ = nullptr;             // the dummy until set_extruder; not owned otherwise
    std::unique_ptr<CartKinematics> kin_;
    std::shared_ptr<Completion> drip_completion_;    // toolhead.drip_completion: set by drip_move, read by update_drip_move_time (contract Changes 28)

    // the private chain of the flush (K/toolhead.py:297-335, 367-373)
    void advance_flush_time(double flush_time);       // _advance_flush_time
    void calc_print_time();                           // _calc_print_time
    void flush_lookahead();                           // _flush_lookahead
    // the private chain of the run phase (plan 3, contract 4.17; mva): NotPortedError("ToolHead.<_fn>", 3) stubs of T0.7
    void advance_move_time(double next_print_time);   // _advance_move_time (:317-326)
    void process_moves(const std::vector<Move*>& moves);   // _process_moves (:337-366)
    void check_pause();                               // _check_pause (:385-416)
    double priming_handler(double eventtime);         // _priming_handler (:417-427)
    double flush_handler(double eventtime);           // _flush_handler (:428-456)
    void update_drip_move_time(double next_print_time);   // _update_drip_move_time (:509-523)
};

// the late hook `toolhead` (toolhead.py:676-678; klippy.py:124-125): ToolHead(config.getsection("printer")), add_object("toolhead", ...)
void toolhead_add_printer_objects(Printer& printer, Config& config);

}  // namespace ph::kc
