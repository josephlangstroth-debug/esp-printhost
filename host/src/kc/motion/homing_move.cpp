// SPDX-License-Identifier: GPL-3.0-only
// Homing and HomingMove (contract 4.17, hom): K/extras/homing.py:44-236. NotPortedError stubs of T0.7; hom writes the classes. See homing_impl.h.
#include "homing_impl.h"
#include <ph/kc/errors.h>
#include <vector>

namespace ph::kc {

// K/extras/homing.py:170-171
const std::vector<int>& Homing::get_axes() const { throw NotPortedError("Homing.get_axes", 3); }

}  // namespace ph::kc
