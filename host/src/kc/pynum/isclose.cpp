// SPDX-License-Identifier: GPL-3.0-only
// math.isclose (contract 4.15; num). See pynum.h.
#include <ph/kc/pynum.h>
#include <cmath>

namespace ph::kc::pynum {

// CPython 3.12.3 mathmodule.c math_isclose_impl, in its order: the tolerance check first (a NaN tolerance is not negative), then a == b,
// then an infinity on either side, then the three comparisons against fabs(b - a)
bool py_isclose(double a, double b, double rel_tol, double abs_tol) {
    if (rel_tol < 0.0 || abs_tol < 0.0) throw PyError(PyError::Kind::Value, "tolerances must be non-negative");
    if (a == b) return true;
    if (std::isinf(a) || std::isinf(b)) return false;
    const double diff = std::fabs(b - a);
    return diff <= std::fabs(rel_tol * b) || diff <= std::fabs(rel_tol * a) || diff <= abs_tol;
}

}  // namespace ph::kc::pynum
