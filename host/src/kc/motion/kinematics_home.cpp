// SPDX-License-Identifier: GPL-3.0-only
// CartKinematics::home and home_axis (contract 4.17, hom): K/kinematics/cartesian.py:79-98. NotPortedError stubs of T0.7; hom writes the bodies. See
// kinematics_impl.h.
#include "kinematics_impl.h"
#include "homing_impl.h"
#include <ph/kc/errors.h>

namespace ph::kc {

// K/kinematics/cartesian.py:79-91
void CartKinematics::home_axis(Homing&, int, PrinterRail&) { throw NotPortedError("CartKinematics._home_axis", 3); }

// K/kinematics/cartesian.py:92-98
void CartKinematics::home(Homing&) { throw NotPortedError("CartKinematics.home", 3); }

}  // namespace ph::kc
