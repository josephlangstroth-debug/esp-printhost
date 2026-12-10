// SPDX-License-Identifier: GPL-3.0-only
// math.tan, math.acos, math.degrees, math.radians (contract 4.15, D7, D34; num). py_tan and py_acos are still the std::logic_error stubs of T0.7;
// py_degrees and py_radians are NU.1. See pynum.h.
#include <ph/kc/pynum.h>
#include <stdexcept>

namespace ph::kc::pynum {

double py_tan(double) { throw std::logic_error("py_tan: plan 3 track num"); }

double py_acos(double) { throw std::logic_error("py_acos: plan 3 track num"); }

// CPython 3.12.3 mathmodule.c: radToDeg = 180.0 / Py_MATH_PI and degToRad = Py_MATH_PI / 180.0 (one rounding each), then one product; no
// error path (degrees(1e308) is inf, nan passes)
double py_degrees(double x) { return x * (180.0 / kPyPi); }

double py_radians(double x) { return x * (kPyPi / 180.0); }

}  // namespace ph::kc::pynum
