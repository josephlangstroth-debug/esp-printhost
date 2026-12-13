// SPDX-License-Identifier: GPL-3.0-only
// Move (contract 4.17, mva): toolhead.py:14-111. MA.6 ports the constructor, limit_speed, limit_next_junction_speed and move_error; MA.7 ports
// calc_junction and set_junction. See move.h.
#include "move.h"
#include "toolhead_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/pynum.h>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

namespace ph::kc {

// K/toolhead.py:15-50
Move::Move(ToolHeadImpl& th, const std::vector<double>& sp, const std::vector<double>& ep, double speed)
    : toolhead(th), start_pos(sp), end_pos(ep) {
    accel = th.max_accel();
    junction_deviation = th.junction_deviation();
    velocity = pynum::py_min(speed, th.max_velocity());
    is_kinematic_move = true;
    axes_d = {ep.at(0) - sp.at(0), ep.at(1) - sp.at(1), ep.at(2) - sp.at(2), ep.at(3) - sp.at(3)};
    move_d = pynum::py_sqrt(pynum::py_sum(std::vector<double>{axes_d[0] * axes_d[0], axes_d[1] * axes_d[1], axes_d[2] * axes_d[2]}));
    double inv_move_d;
    if (move_d < .000000001) {
        // Extrude only move
        end_pos = {sp[0], sp[1], sp[2], ep[3]};
        axes_d[0] = axes_d[1] = axes_d[2] = 0.;
        move_d = std::fabs(axes_d[3]);
        inv_move_d = 0.;
        if (move_d != 0.) inv_move_d = pynum::py_div(1., move_d);   // `if move_d:` (a NaN is true, as here)
        accel = 99999999.9;
        velocity = speed;
        is_kinematic_move = false;
    } else {
        inv_move_d = pynum::py_div(1., move_d);
    }
    axes_r = {axes_d[0] * inv_move_d, axes_d[1] * inv_move_d, axes_d[2] * inv_move_d, axes_d[3] * inv_move_d};
    min_move_t = pynum::py_div(move_d, velocity);
    // Junction speeds are tracked in velocity squared. The delta_v2 is the maximum amount of this squared-velocity that can change in this move.
    max_start_v2 = 0.;
    max_cruise_v2 = pynum::py_pow2(velocity);
    delta_v2 = 2.0 * move_d * accel;
    max_smoothed_v2 = 0.;
    smooth_delta_v2 = 2.0 * move_d * th.max_accel_to_decel();
    next_junction_v2 = 999999999.9;
}

// K/toolhead.py:51-58
void Move::limit_speed(double speed, double new_accel) {
    const double speed2 = pynum::py_pow2(speed);
    if (speed2 < max_cruise_v2) {
        max_cruise_v2 = speed2;
        min_move_t = pynum::py_div(move_d, speed);
    }
    accel = pynum::py_min(accel, new_accel);
    delta_v2 = 2.0 * move_d * accel;
    smooth_delta_v2 = pynum::py_min(smooth_delta_v2, delta_v2);
}

// K/toolhead.py:59-60
void Move::limit_next_junction_speed(double speed) { next_junction_v2 = pynum::py_min(next_junction_v2, pynum::py_pow2(speed)); }

// K/toolhead.py:61-64: Python's text has no length limit, so it is sized by a first snprintf and written into a string of that length (no fixed buffer).
// Python's "%.3f" prints "nan" for every NaN while C prints a sign-bit NaN as "-nan", so each NaN is formatted with its sign bit cleared (end_pos keeps its bits).
CommandError Move::move_error(const char* msg) const {
    static constexpr const char* kFmt = "%s: %.3f %.3f %.3f [%.3f]";
    double ep[4];
    for (size_t i = 0; i < 4; i++) ep[i] = std::isnan(end_pos[i]) ? std::fabs(end_pos[i]) : end_pos[i];
    const int n = std::snprintf(nullptr, 0, kFmt, msg, ep[0], ep[1], ep[2], ep[3]);
    if (n < 0) throw KcError("Move.move_error: snprintf failed");
    std::string m(static_cast<size_t>(n), '\0');
    std::snprintf(m.data(), m.size() + 1, kFmt, msg, ep[0], ep[1], ep[2], ep[3]);
    return CommandError(m);
}

// K/toolhead.py:65-96. Every min of several arguments is a left fold of py_min (Python's min keeps the first minimal argument); the cosine is the three-product
// sum of Python's text, left to right, without sum().
void Move::calc_junction(const Move& prev_move) {
    if (!is_kinematic_move || !prev_move.is_kinematic_move) return;
    // Allow extruder to calculate its maximum junction
    const double extruder_v2 = toolhead.get_extruder().calc_junction(prev_move, *this);
    double new_max_start_v2 = pynum::py_min(pynum::py_min(pynum::py_min(pynum::py_min(extruder_v2, max_cruise_v2), prev_move.max_cruise_v2), prev_move.next_junction_v2),
                                            prev_move.max_start_v2 + prev_move.delta_v2);
    // Find max velocity using "approximated centripetal velocity"
    const std::vector<double>& prev_axes_r = prev_move.axes_r;
    const double junction_cos_theta = -(axes_r[0] * prev_axes_r[0] + axes_r[1] * prev_axes_r[1] + axes_r[2] * prev_axes_r[2]);
    const double sin_theta_d2 = pynum::py_sqrt(pynum::py_max(0.5 * (1.0 - junction_cos_theta), 0.));
    const double cos_theta_d2 = pynum::py_sqrt(pynum::py_max(0.5 * (1.0 + junction_cos_theta), 0.));
    const double one_minus_sin_theta_d2 = 1. - sin_theta_d2;
    if (one_minus_sin_theta_d2 > 0. && cos_theta_d2 > 0.) {
        const double R_jd = pynum::py_div(sin_theta_d2, one_minus_sin_theta_d2);
        const double move_jd_v2 = R_jd * junction_deviation * accel;
        const double pmove_jd_v2 = R_jd * prev_move.junction_deviation * prev_move.accel;
        // Approximated circle must contact moves no further than mid-move
        const double quarter_tan_theta_d2 = pynum::py_div(.25 * sin_theta_d2, cos_theta_d2);
        const double move_centripetal_v2 = delta_v2 * quarter_tan_theta_d2;
        const double pmove_centripetal_v2 = prev_move.delta_v2 * quarter_tan_theta_d2;
        new_max_start_v2 = pynum::py_min(pynum::py_min(pynum::py_min(pynum::py_min(new_max_start_v2, move_jd_v2), pmove_jd_v2), move_centripetal_v2), pmove_centripetal_v2);
    }
    // Apply limits
    max_start_v2 = new_max_start_v2;
    max_smoothed_v2 = pynum::py_min(new_max_start_v2, prev_move.max_smoothed_v2 + prev_move.smooth_delta_v2);
}

// K/toolhead.py:97-111: the members are assigned in Python's order, so an error part-way (a negative v2, a zero cruise_v) leaves the same partial state
void Move::set_junction(double start_v2, double cruise_v2, double end_v2) {
    // Determine accel, cruise, and decel portions of the move distance
    const double half_inv_accel = pynum::py_div(.5, accel);
    const double accel_d = (cruise_v2 - start_v2) * half_inv_accel;
    const double decel_d = (cruise_v2 - end_v2) * half_inv_accel;
    const double cruise_d = move_d - accel_d - decel_d;
    // Determine move velocities
    start_v = pynum::py_sqrt(start_v2);
    cruise_v = pynum::py_sqrt(cruise_v2);
    end_v = pynum::py_sqrt(end_v2);
    // Determine time spent in each portion of move (time is the distance divided by average velocity)
    accel_t = pynum::py_div(accel_d, (start_v + cruise_v) * 0.5);
    cruise_t = pynum::py_div(cruise_d, cruise_v);
    decel_t = pynum::py_div(decel_d, (end_v + cruise_v) * 0.5);
}

}  // namespace ph::kc
