// SPDX-License-Identifier: GPL-3.0-only
// ToolHeadImpl (contract 4.17, 6.2, N.8, N.9): K/toolhead.py:211-295, 297-335, 367-384, 458-459, 503-505, 586-605, 615-618, 676-678. The constructor, the
// accessors, get_position, set_extruder, the flush chain and the step-generator and look-ahead registrations run in the config phase and are real; move,
// _flush_handler, _handle_shutdown and the four command bodies run after the cut and are shells (D2). Private to host/src/kc/motion; tests reach it
// through this header, so every accessor a test names is public here.
#pragma once
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/chelper.h>
#include <ph/kc/config.h>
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

// K/toolhead.py:14: the move of the look-ahead queue; plan 3 defines it. Only the pointer type exists here: the queue stays empty and the deleter never runs.
struct Move;
struct MoveDelete {
    void operator()(Move*) const;   // a shell: NotPortedError("Move.release", 3)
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
    void flush(bool lazy = false);                // :131-179: an empty queue only; a non-empty one is NotPortedError("LookAheadQueue.flush: plan 3")
    double junction_flush() const { return junction_flush_; }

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
};

// K/kinematics/extruder.py:287-291: the extruder of a toolhead that has none (check_move, calc_junction and the getters belong to plan 3)
class DummyExtruder : public MotionExtruder {
public:
    void update_move_time(double, double) override {}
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

    // ---- MoveTransform ----
    std::vector<double> get_position() override;                                        // toolhead.py:458-459: the commanded position
    void move(const std::vector<double>& newpos, double speed) override;                // a shell: NotPortedError("ToolHead.move", 3)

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

private:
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

    // the private chain of the flush (K/toolhead.py:297-335, 367-373)
    void advance_flush_time(double flush_time);       // _advance_flush_time
    void calc_print_time();                           // _calc_print_time
    void flush_lookahead();                           // _flush_lookahead
};

// the late hook `toolhead` (toolhead.py:676-678; klippy.py:124-125): ToolHead(config.getsection("printer")), add_object("toolhead", ...)
void toolhead_add_printer_objects(Printer& printer, Config& config);

}  // namespace ph::kc
