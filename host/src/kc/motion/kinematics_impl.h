// SPDX-License-Identifier: GPL-3.0-only
// CartKinematics (contract 6.2, N.8): K/kinematics/cartesian.py:11-51. The constructor runs in the config phase and is real: the three rails, their itersolve
// setup, the axis limits, the trapq and step generator of every stepper, the motor_off handler and the z limits. The dual carriage is not built (a config that has
// one is a NotPortedError of plan 5). _motor_off (the stepper_enable:motor_off handler) is real since plan 3 (mvk); check_move and home run after the cut. Private to
// host/src/kc/motion; tests reach it through this header, so every accessor a test names is public here.
#pragma once
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/config.h>
#include <ph/kc/status.h>
#include "rail_impl.h"
#include "stepper_impl.h"

namespace ph::kc {

class ToolHeadImpl;
class Homing;
struct Move;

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

    // ---- plan 3 (contract 4.17; mvk, the two home functions hom in kinematics_home.cpp): calc_position, set_position, note_z_not_homed and get_status are real (mvk MK.7), check_move is real (mvk MK.8); the home functions are NotPortedError("CartKinematics.<fn>", 3) stubs of T0.7 ----
    std::vector<double> calc_position(const std::map<std::string, double>& stepper_positions) const;   // cartesian.py:54-60, three elements
    void set_position(const std::vector<double>& newpos, const std::vector<int>& homing_axes);          // :67-75 (mvk)
    void note_z_not_homed();                                                                            // :76-78 (mvk)
    void check_move(Move& move);                                                                        // :101-123 (mvk): _check_endstops then the z limit
    StatusVal get_status(double eventtime) const;                                                       // :124-130: {homed_axes, axis_minimum, axis_maximum} (the toolhead adds the rest)
    void home_axis(Homing& homing_state, int axis, PrinterRail& rail);                                  // :79-91 (hom, kinematics_home.cpp)
    void home(Homing& homing_state);                                                                    // :92-98 (hom)

private:
    std::vector<std::shared_ptr<PrinterRail>> rails_;
    std::vector<double> axes_min_;
    std::vector<double> axes_max_;
    double max_z_velocity_ = 0.;
    double max_z_accel_ = 0.;
    std::vector<std::pair<double, double>> limits_ = {{1.0, -1.0}, {1.0, -1.0}, {1.0, -1.0}};   // cartesian.py:51; _motor_off resets it (:99-100)

    void check_endstops(Move& move) const;   // _check_endstops (cartesian.py:101-109): only the axes the move changes
};

}  // namespace ph::kc
