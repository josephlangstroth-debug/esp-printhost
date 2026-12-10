// SPDX-License-Identifier: GPL-3.0-only
// math.tan, math.acos, math.degrees, math.radians (contract 4.15, D7, D34; num). py_tan and py_acos are NU.12 (the vendored glibc 2.39 tan and acos
// of kc_libm.h, NU.8-NU.11); py_degrees and py_radians are NU.1. See pynum.h.
#include <ph/kc/kc_libm.h>
#include <ph/kc/pynum.h>
#include <cmath>

namespace ph::kc::pynum {

// CPython 3.12.3 mathmodule.c math_1: a NaN result from a non-NaN input is ValueError("math domain error"). glibc's tan gives NaN only for an
// infinity (and nan), its acos only outside [-1, 1] (and nan), so the checks come before the call; a nan input passes through.
double py_tan(double x) {
    if (std::isinf(x)) throw PyError(PyError::Kind::Value, "math domain error");
    return config().libm == LibmVariant::Fma ? kc_tan_fma(x) : kc_tan_sse2(x);
}

double py_acos(double x) {
    if (std::fabs(x) > 1.0) throw PyError(PyError::Kind::Value, "math domain error");
    return config().libm == LibmVariant::Fma ? kc_acos_fma(x) : kc_acos_sse2(x);
}

// CPython 3.12.3 mathmodule.c: radToDeg = 180.0 / Py_MATH_PI and degToRad = Py_MATH_PI / 180.0 (one rounding each), then one product; no
// error path (degrees(1e308) is inf, nan passes)
double py_degrees(double x) { return x * (180.0 / kPyPi); }

double py_radians(double x) { return x * (kPyPi / 180.0); }

}  // namespace ph::kc::pynum
