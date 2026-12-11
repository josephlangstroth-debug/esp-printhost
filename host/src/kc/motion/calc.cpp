// SPDX-License-Identifier: GPL-3.0-only
#include "calc.h"
#include <ph/kc/errors.h>
#include <ph/kc/pynum.h>

namespace ph::kc::mcalc {

double gear_ratio_product(const PyVal& pairs) {
    double result = 1.0;
    for (const PyVal& pair : as_list(pairs)) {
        const std::vector<PyVal>& gg = as_list(pair);
        if (gg.size() != 2) throw KcError("gear_ratio pair needs two elements");
        double g1 = as_real(gg[0]), g2 = as_real(gg[1]);
        result *= pynum::py_div(g1, g2);
    }
    return result;
}

double steps_per_rotation(const std::string& section, int64_t full_steps, int64_t microsteps, double gearing) {
    int64_t product;
    if (__builtin_mul_overflow(full_steps, microsteps, &product))   // Python holds the exact big integer; a signed overflow here would be undefined behaviour (early review MS-02)
        throw ConfigError("Option 'full_steps_per_rotation' times option 'microsteps' is too large in section '" + section + "'");
    return static_cast<double>(product) * gearing;
}

double step_dist(double rotation_dist, double steps_per_rot) { return pynum::py_div(rotation_dist, steps_per_rot); }

bool infer_homing_positive_dir(const std::string& section, double endstop, double pmin, double pmax) {
    double axis_len = pmax - pmin;
    if (endstop <= pmin + axis_len / 4.) return false;
    if (endstop >= pmax - axis_len / 4.) return true;
    throw ConfigError("Unable to infer homing_positive_dir in section '" + section + "'");
}

void check_homing_positive_dir(const std::string& section, bool positive, double endstop, double pmin, double pmax) {
    if ((positive && endstop == pmin) || (!positive && endstop == pmax))
        throw ConfigError("Invalid homing_positive_dir / position_endstop in '" + section + "'");
}

JunctionCalc calc_junction(double square_corner_velocity, double max_accel, double min_cruise_ratio) {
    double scv2 = pynum::py_pow2(square_corner_velocity);
    JunctionCalc j;
    j.junction_deviation = scv2 * (pynum::py_sqrt(2.) - 1.) / max_accel;
    j.max_accel_to_decel = max_accel * (1. - min_cruise_ratio);
    return j;
}

ExtruderBase extruder_base(double nozzle, double filament) {
    ExtruderBase b;
    b.filament_area = 3.141592653589793 * pynum::py_pow2(filament * .5);
    b.def_cross_section = 4. * pynum::py_pow2(nozzle);
    b.def_extrude_ratio = pynum::py_div(b.def_cross_section, b.filament_area);   // K/kinematics/extruder.py:150: ZeroDivisionError when filament_area underflows to 0.0
    return b;
}

}  // namespace ph::kc::mcalc
