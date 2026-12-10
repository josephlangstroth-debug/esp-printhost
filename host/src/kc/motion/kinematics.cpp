// SPDX-License-Identifier: GPL-3.0-only
// CartKinematics (contract 6.2, N.8): K/kinematics/cartesian.py:11-53. See kinematics_impl.h.
#include "kinematics_impl.h"
#include "toolhead_impl.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/printer.h>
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
    if (config.has_section("dual_carriage")) throw NotPortedError("CartKinematics.__init__", 3);   // idex_modes is not built (plan 2 stays out of dual carriages)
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

// ---- plan 3 (contract 4.17, mvk): NotPortedError stubs of T0.7 ----

// K/kinematics/cartesian.py:54-60
std::vector<double> CartKinematics::calc_position(const std::map<std::string, double>&) const { throw NotPortedError("CartKinematics.calc_position", 3); }

// K/kinematics/cartesian.py:67-75
void CartKinematics::set_position(const std::vector<double>&, const std::vector<int>&) { throw NotPortedError("CartKinematics.set_position", 3); }

// K/kinematics/cartesian.py:76-78
void CartKinematics::note_z_not_homed() { throw NotPortedError("CartKinematics.note_z_not_homed", 3); }

// K/kinematics/cartesian.py:101-123
void CartKinematics::check_move(Move&) { throw NotPortedError("CartKinematics.check_move", 3); }

// K/kinematics/cartesian.py:124-130
StatusVal CartKinematics::get_status(double) const { throw NotPortedError("CartKinematics.get_status", 3); }

}  // namespace ph::kc
