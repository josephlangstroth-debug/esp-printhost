// SPDX-License-Identifier: GPL-3.0-only
// CartKinematics::home and home_axis (contract 4.17, hom H.13): K/kinematics/cartesian.py:79-98. The dual carriage branch of home (:95-96) does not arise:
// CartKinematics builds no dual carriage (a config with one is a NotPortedError of plan 5, kinematics_impl.h). See kinematics_impl.h.
#include "kinematics_impl.h"
#include "homing_impl.h"
#include <ph/kc/errors.h>
#include <memory>
#include <utility>
#include <vector>

namespace ph::kc {

// K/kinematics/cartesian.py:79-91
void CartKinematics::home_axis(Homing& homing_state, int axis, PrinterRail& rail) {
    // Determine movement
    const std::pair<double, double> range = rail.get_range();
    const HomingInfo hi = rail.get_homing_info();
    const HomeAxisPositions hp = home_axis_positions(axis, hi, range.first, range.second);
    // Perform homing: home_rails([rail], ...) with the rail's own shared pointer
    std::shared_ptr<PrinterRail> held;
    for (const std::shared_ptr<PrinterRail>& r : rails_)
        if (r.get() == &rail) held = r;
    if (!held) throw KcError("CartKinematics._home_axis: the rail is not one of this kinematics' rails");
    homing_state.home_rails({held}, hp.forcepos, hp.homepos);
}

// K/kinematics/cartesian.py:92-98: Each axis is homed independently and in order
void CartKinematics::home(Homing& homing_state) {
    const std::vector<int> axes = homing_state.get_axes();
    for (int axis : axes) home_axis(homing_state, axis, *rails_.at(static_cast<size_t>(axis)));
}

}  // namespace ph::kc
