// SPDX-License-Identifier: GPL-3.0-only
// Move (contract 4.17, mva): toolhead.py:14-111. Public data members named as the Python attributes; a Move holds the toolhead it was made for. T0.7 lands the
// declaration; every function is a NotPortedError("Move.<fn>", 3) stub of move.cpp until mva implements it. Private to host/src/kc/motion.
#pragma once
#include <functional>
#include <vector>
#include <ph/kc/errors.h>

namespace ph::kc {

class ToolHeadImpl;

struct Move {
    Move(ToolHeadImpl& toolhead, const std::vector<double>& start_pos, const std::vector<double>& end_pos, double speed);   // :15-50
    ToolHeadImpl& toolhead;
    std::vector<double> start_pos, end_pos, axes_d, axes_r;   // four elements each
    double accel, junction_deviation, velocity, move_d, min_move_t;
    bool is_kinematic_move;
    double max_start_v2, max_cruise_v2, delta_v2, max_smoothed_v2, smooth_delta_v2, next_junction_v2;
    double accel_t = 0., cruise_t = 0., decel_t = 0., start_v = 0., cruise_v = 0., end_v = 0.;
    std::vector<std::function<void(double)>> timing_callbacks;
    void limit_speed(double speed, double accel);              // :51-58
    void limit_next_junction_speed(double speed);              // :59-60
    ph::kc::CommandError move_error(const char* msg = "Move out of range") const;   // :61-64, "%s: %.3f %.3f %.3f [%.3f]" of end_pos; the caller throws it
    void calc_junction(const Move& prev_move);                 // :65-96 (calls toolhead.get_extruder().calc_junction)
    void set_junction(double start_v2, double cruise_v2, double end_v2);   // :97-111
};

}  // namespace ph::kc
