// SPDX-License-Identifier: GPL-3.0-only
// math.tan, math.acos, math.degrees, math.radians (contract 4.15, D7, D34; num). std::logic_error stubs of T0.7; the num track writes them. See pynum.h.
#include <ph/kc/pynum.h>
#include <stdexcept>

namespace ph::kc::pynum {

double py_tan(double) { throw std::logic_error("py_tan: plan 3 track num"); }

double py_acos(double) { throw std::logic_error("py_acos: plan 3 track num"); }

double py_degrees(double) { throw std::logic_error("py_degrees: plan 3 track num"); }

double py_radians(double) { throw std::logic_error("py_radians: plan 3 track num"); }

}  // namespace ph::kc::pynum
