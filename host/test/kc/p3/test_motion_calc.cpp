// SPDX-License-Identifier: GPL-3.0-only
// Motion N.1: the pure helpers of host/src/kc/motion/calc.h (step maths, homing direction, junction deviation, extruder defaults).
#include "../kctest.h"
#include "../../../src/kc/motion/calc.h"
#include <ph/kc/errors.h>
#include <functional>
#include <stdexcept>
#include <string>

using namespace ph::kc;
using namespace ph::kc::mcalc;

namespace {

// the what() of the std::exception that f throws, "" when none
std::string what_of(const std::function<void()>& f) {
    try { f(); } catch (const std::exception& e) { return e.what(); }
    return std::string();
}

}  // namespace

KC_TEST(motion_calc_step_maths) {   // F2a 4.1, 4.2: x 40/12800, z 4/12800, extruder 5.57/12800; K/stepper.py:262-266 multiplies g1/g2 one pair at a time from 1.
  KC_CHECK_BITS_EQ(gear_ratio_product(PyVal::tuple({})), 1.0);
  KC_CHECK_BITS_EQ(gear_ratio_product(PyVal::tuple({PyVal::tuple({PyVal::real(2.0), PyVal::real(1.0)}), PyVal::tuple({PyVal::real(3.0), PyVal::real(2.0)})})), 3.0);
  KC_CHECK_BITS_EQ(steps_per_rotation("stepper_x", 200, 64, 1.0), 12800.0);
  KC_CHECK_BITS_EQ(steps_per_rotation("stepper_x", 3037000499LL, 3037000499LL, 1.0), static_cast<double>(3037000499LL * 3037000499LL));   // the largest square that still fits an int64_t
  KC_CHECK_EQ(what_of([] { steps_per_rotation("stepper_x", 4611686018427387904LL, 4, 1.0); }), std::string("Option 'full_steps_per_rotation' times option 'microsteps' is too large in section 'stepper_x'"));   // MS-02: 2^62 * 4 overflows (Python: an exact big int, no real config)
  KC_CHECK_BITS_EQ(step_dist(40.0, 12800.0), 0.003125); KC_CHECK_BITS_EQ(step_dist(4.0, 12800.0), 0.0003125); KC_CHECK_BITS_EQ(step_dist(5.57, 12800.0), 0.00043515625);
}
KC_TEST(motion_calc_homing_positive_dir) {   // K/stepper.py:342-361; texts F2a 7.1
  CHECK(!infer_homing_positive_dir("stepper_x", 0.0, 0.0, 180.0)); CHECK(!infer_homing_positive_dir("stepper_z", 0.0, -5.0, 180.0)); CHECK(infer_homing_positive_dir("stepper_x", 180.0, 0.0, 180.0));
  KC_CHECK_EQ(what_of([] { infer_homing_positive_dir("stepper_x", 90.0, 0.0, 180.0); }), std::string("Unable to infer homing_positive_dir in section 'stepper_x'"));
  KC_CHECK_EQ(what_of([] { check_homing_positive_dir("stepper_x", true, 0.0, 0.0, 180.0); }), std::string("Invalid homing_positive_dir / position_endstop in 'stepper_x'"));
  KC_CHECK_EQ(what_of([] { check_homing_positive_dir("stepper_x", false, 180.0, 0.0, 180.0); }), std::string("Invalid homing_positive_dir / position_endstop in 'stepper_x'"));
  KC_CHECK_EQ(what_of([] { check_homing_positive_dir("stepper_x", true, 180.0, 0.0, 180.0); check_homing_positive_dir("stepper_x", false, 0.0, 0.0, 180.0); }), std::string());
}
KC_TEST(motion_calc_junction_deviation) { JunctionCalc j = calc_junction(5.0, 3000.0, 0.5); KC_CHECK_BITS_EQ(j.junction_deviation, 0.0034517796864424596); KC_CHECK_BITS_EQ(j.max_accel_to_decel, 1500.0); }   // F2a 4.9 state dump; scv**2 by py_pow2, math.sqrt(2.) by py_sqrt
KC_TEST(motion_calc_extruder_defaults) { ExtruderBase b = extruder_base(0.4, 1.75);   // F2a 4.10 state dump and trace T#3868-3870: the recorded defaults of the absent options
  KC_CHECK_BITS_EQ(b.filament_area, 2.405281875404685); KC_CHECK_BITS_EQ(b.def_cross_section, 0.6400000000000001); KC_CHECK_BITS_EQ(b.def_extrude_ratio, 0.2660810803691443);
  KC_CHECK_BITS_EQ(200.0 * b.def_extrude_ratio, 53.21621607382886); KC_CHECK_BITS_EQ(3000.0 * b.def_extrude_ratio, 798.2432411074329); }
