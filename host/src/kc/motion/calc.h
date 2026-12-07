// SPDX-License-Identifier: GPL-3.0-only
// Pure constructor-time helpers of the motion track (plan 2, N.1): the step maths of stepper.py, the homing direction rules of the rail,
// the junction deviation of the ToolHead and the extruder defaults. Private to host/src/kc/motion; numerics go through pynum (D40).
#pragma once
#include <cstdint>
#include <string>
#include "ph/kc/pyval.h"

namespace ph::kc::mcalc {

// K/stepper.py:259-266 parse_gear_ratio: `pairs` is a tuple of 2-tuples; result = 1.0, then result *= g1 / g2 pair by pair.
double gear_ratio_product(const PyVal& pairs);
// K/stepper.py:290: full_steps * microsteps (integers) times gearing. Python multiplies exact big integers; a product that does not fit an int64_t (an absurd microsteps or
// full_steps_per_rotation: no real config reaches it) is a ConfigError naming the section and the two options instead of signed overflow (deviation, motion note).
double steps_per_rotation(const std::string& section, int64_t full_steps, int64_t microsteps, double gearing);
// step distance = rotation_dist / steps_per_rot.
double step_dist(double rotation_dist, double steps_per_rot);
// K/stepper.py:342-354: the inferred homing_positive_dir; throws ConfigError "Unable to infer homing_positive_dir in section '<s>'".
bool infer_homing_positive_dir(const std::string& section, double endstop, double pmin, double pmax);
// K/stepper.py:355-361: throws ConfigError "Invalid homing_positive_dir / position_endstop in '<s>'" for the contradicting pairs.
void check_homing_positive_dir(const std::string& section, bool positive, double endstop, double pmin, double pmax);

// K/toolhead.py:615-618 _calc_junction_deviation.
struct JunctionCalc { double junction_deviation, max_accel_to_decel; };
JunctionCalc calc_junction(double square_corner_velocity, double max_accel, double min_cruise_ratio);

// K/kinematics/extruder.py:145-153: the defaults of the absent max_extrude_cross_section and max_extrude_only options.
struct ExtruderBase { double filament_area, def_cross_section, def_extrude_ratio; };
ExtruderBase extruder_base(double nozzle, double filament);

}  // namespace ph::kc::mcalc
