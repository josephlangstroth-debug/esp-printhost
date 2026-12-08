// SPDX-License-Identifier: GPL-3.0-only
// CartKinematics (contract 6.2, N.8): K/kinematics/cartesian.py:11-51. The constructor runs in the config phase and is real: the three rails, their itersolve
// setup, the axis limits, the trapq and step generator of every stepper, the motor_off handler and the z limits. The dual carriage is not built (a config that has
// one is a NotPortedError). _motor_off, check_move and home run after the cut and are shells (D2). Private to host/src/kc/motion; tests reach it through this
// header, so every accessor a test names is public here.
#pragma once
#include <memory>
#include <vector>
#include <ph/kc/config.h>
#include "rail_impl.h"
#include "stepper_impl.h"

namespace ph::kc {

class ToolHeadImpl;

class CartKinematics {
public:
    // the rails of stepper_x, stepper_y, stepper_z (lookup_multi_rail), setup_itersolve per rail, axes_min and axes_max, the dual_carriage query, set_trapq and
    // register_step_generator per stepper, the stepper_enable:motor_off handler, then max_z_velocity and max_z_accel (cartesian.py:12-50)
    CartKinematics(ToolHeadImpl& toolhead, Config& config);
    CartKinematics(const CartKinematics&) = delete;
    CartKinematics& operator=(const CartKinematics&) = delete;

    std::vector<std::shared_ptr<McuStepperImpl>> get_steppers() const;                // the steppers of the rails in order (cartesian.py:52-53)
    const std::vector<std::shared_ptr<PrinterRail>>& rails() const { return rails_; }
    const std::vector<double>& axes_min() const { return axes_min_; }                  // Coord(x, y, z, e=0.)
    const std::vector<double>& axes_max() const { return axes_max_; }
    double max_z_velocity() const { return max_z_velocity_; }
    double max_z_accel() const { return max_z_accel_; }

private:
    std::vector<std::shared_ptr<PrinterRail>> rails_;
    std::vector<double> axes_min_;
    std::vector<double> axes_max_;
    double max_z_velocity_ = 0.;
    double max_z_accel_ = 0.;
};

}  // namespace ph::kc
