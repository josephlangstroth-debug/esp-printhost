// SPDX-License-Identifier: GPL-3.0-only
// CartKinematics (contract 6.2, N.8): K/kinematics/cartesian.py:11-53. See kinematics_impl.h.
#include "kinematics_impl.h"
#include "move.h"
#include "toolhead_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/printer.h>
#include <ph/kc/pynum.h>
#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

// K/kinematics/cartesian.py:12-50
CartKinematics::CartKinematics(ToolHeadImpl& toolhead, Config& config) {
    Printer& printer = config.get_printer();
    // setup axis rails
    for (const char* axis : {"stepper_x", "stepper_y", "stepper_z"}) {
        Config section = config.getsection(axis);
        rails_.push_back(lookup_multi_rail(section));
    }
    // the itersolve of every stepper, after all three rails exist
    const char axes[] = {'x', 'y', 'z'};
    for (size_t i = 0; i < rails_.size(); i++) rails_[i]->setup_itersolve_cartesian(axes[i]);
    std::vector<std::pair<double, double>> ranges;
    for (const auto& rail : rails_) ranges.push_back(rail->get_range());
    axes_min_ = {ranges[0].first, ranges[1].first, ranges[2].first, 0.};
    axes_max_ = {ranges[0].second, ranges[1].second, ranges[2].second, 0.};
    if (config.has_section("dual_carriage")) throw NotPortedError("CartKinematics.__init__", 5);   // idex_modes is not built (plan 5; plan 3 stays out of dual carriages)
    for (const std::shared_ptr<McuStepperImpl>& s : get_steppers()) {
        s->set_trapq(toolhead.get_trapq());
        McuStepperImpl* raw = s.get();   // the rails, which own the steppers, live as long as the toolhead that keeps the generator
        toolhead.register_step_generator([raw](double flush_time) { raw->generate_steps(flush_time); });
    }
    // _motor_off (cartesian.py:99-100): the limits go back to (1.0, -1.0) on every axis; the print_time argument is not read
    printer.register_event_handler("stepper_enable:motor_off", lbl::CartKinematicsMotorOff, [this](const EventArgs&) { limits_.assign(3, {1.0, -1.0}); });
    // setup boundary checks
    const std::pair<double, double> limits = toolhead.get_max_velocity();
    max_z_velocity_ = as_real(config.getfloat("max_z_velocity", Dflt(PyVal::real(limits.first)), {}, PyNum::real(limits.first), PyNum::real(0.)));
    max_z_accel_ = as_real(config.getfloat("max_z_accel", Dflt(PyVal::real(limits.second)), {}, PyNum::real(limits.second), PyNum::real(0.)));
}

// K/kinematics/cartesian.py:52-53
std::vector<std::shared_ptr<McuStepperImpl>> CartKinematics::get_steppers() const {
    std::vector<std::shared_ptr<McuStepperImpl>> out;
    for (const auto& rail : rails_)
        for (const auto& s : rail->get_steppers()) out.push_back(s);
    return out;
}

// ---- plan 3 (contract 4.17, mvk) ----

// K/kinematics/cartesian.py:54-60 (no dual carriage is built, so the rails are self.rails); a missing name is the Python KeyError: std::out_of_range of map::at
std::vector<double> CartKinematics::calc_position(const std::map<std::string, double>& stepper_positions) const {
    std::vector<double> out;
    for (const auto& rail : rails_) out.push_back(stepper_positions.at(rail->get_name()));
    return out;
}

// K/kinematics/cartesian.py:67-75
void CartKinematics::set_position(const std::vector<double>& newpos, const std::vector<int>& homing_axes) {
    for (const auto& rail : rails_) rail->set_position(newpos);
    for (int axis : homing_axes) limits_.at(axis) = rails_.at(axis)->get_range();
}

// K/kinematics/cartesian.py:76-78: helper for Safe Z Home
void CartKinematics::note_z_not_homed() { limits_[2] = {1.0, -1.0}; }

// K/kinematics/cartesian.py:101-109: `if move.axes_d[i]` is a test against zero (a NaN is true, as `!= 0.` is); move_error builds the text, this throws it
void CartKinematics::check_endstops(Move& move) const {
    const std::vector<double>& end_pos = move.end_pos;
    for (size_t i = 0; i < 3; i++) {
        if (move.axes_d[i] != 0. && (end_pos[i] < limits_[i].first || end_pos[i] > limits_[i].second)) {
            if (limits_[i].first > limits_[i].second) throw move.move_error("Must home axis first");
            throw move.move_error();
        }
    }
}

// K/kinematics/cartesian.py:110-123
void CartKinematics::check_move(Move& move) {
    const double xpos = move.end_pos[0], ypos = move.end_pos[1];
    if (xpos < limits_[0].first || xpos > limits_[0].second || ypos < limits_[1].first || ypos > limits_[1].second) check_endstops(move);
    if (move.axes_d[2] == 0.) {
        // Normal XY move - use defaults
        return;
    }
    // Move with Z - update velocity and accel for slower Z axis
    check_endstops(move);
    const double z_ratio = pynum::py_div(move.move_d, std::fabs(move.axes_d[2]));
    move.limit_speed(max_z_velocity_ * z_ratio, max_z_accel_ * z_ratio);
}

// K/kinematics/cartesian.py:124-130: homed_axes holds the letters of the axes whose limits pair has l <= h, in x, y, z order; the two coords keep e as a real
StatusVal CartKinematics::get_status(double) const {
    std::string axes;
    const char names[] = {'x', 'y', 'z'};
    for (size_t i = 0; i < 3; i++)
        if (limits_[i].first <= limits_[i].second) axes += names[i];
    StatusVal st = StatusVal::dict();
    st.set("homed_axes", StatusVal::str(axes));
    st.set("axis_minimum", StatusVal::coord(axes_min_[0], axes_min_[1], axes_min_[2], axes_min_[3]));
    st.set("axis_maximum", StatusVal::coord(axes_max_[0], axes_max_[1], axes_max_[2], axes_max_[3]));
    return st;
}

}  // namespace ph::kc
