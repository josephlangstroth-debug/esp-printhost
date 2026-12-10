// SPDX-License-Identifier: GPL-3.0-only
// Move (contract 4.17, mva): toolhead.py:14-111. MA.6 ports the constructor, limit_speed, limit_next_junction_speed and move_error; calc_junction and
// set_junction stay NotPortedError stubs of T0.7 until their task. See move.h.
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

// K/toolhead.py:61-64: Python's text has no length limit, so it is sized by a first snprintf and written into a string of that length (no fixed buffer)
CommandError Move::move_error(const char* msg) const {
    static constexpr const char* kFmt = "%s: %.3f %.3f %.3f [%.3f]";
    const int n = std::snprintf(nullptr, 0, kFmt, msg, end_pos[0], end_pos[1], end_pos[2], end_pos[3]);
    if (n < 0) throw KcError("Move.move_error: snprintf failed");
    std::string m(static_cast<size_t>(n), '\0');
    std::snprintf(m.data(), m.size() + 1, kFmt, msg, end_pos[0], end_pos[1], end_pos[2], end_pos[3]);
    return CommandError(m);
}

// K/toolhead.py:65-96
void Move::calc_junction(const Move&) { throw NotPortedError("Move.calc_junction", 3); }

// K/toolhead.py:97-111
void Move::set_junction(double, double, double) { throw NotPortedError("Move.set_junction", 3); }

}  // namespace ph::kc
