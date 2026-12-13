// SPDX-License-Identifier: GPL-3.0-only
// py_sum (task P1.5; part of ph_kc_pynum, declared in ph/kc/pynum.h): sum(list_of_floats) with the int start 0 of CPython.
//
// Neumaier312 is the float loop of CPython 3.12.3 builtin_sum_impl (Python/bltinmodule.c): the first element is added to the int 0 (so -0.0 becomes
// 0.0, and an empty list gives 0), then every further float x gives t = f + x and the compensation c += (f - t) + x when |f| >= |x| and
// c += (x - t) + f otherwise; at the end c is added only when it is nonzero and finite, so an infinite or overflowed sum is not turned into a NaN.
// Naive311 is the plain left fold of CPython 3.11, f += x from the same 0.0 + first start. Both are the doubles-only restriction of the executable
// model host/tools/kc_num/seed/py/sum_model.py (which also covers int and float-subclass items, never seen by the kc core).
// Needs -ffp-contract=off and no fast-math (every kc target has them): the expressions below must round exactly as written.
#include <ph/kc/pynum.h>
#include <cmath>

namespace ph::kc::pynum {

double py_sum(const double* v, size_t n, SumMode mode) {
    if (n == 0) return 0.0;                      // sum([]) is the int 0
    double f = 0.0 + v[0];                       // int 0 + float: the start value
    if (mode == SumMode::Naive311) {
        for (size_t i = 1; i < n; ++i) f += v[i];
        return f;
    }
    double c = 0.0;
    for (size_t i = 1; i < n; ++i) {
        const double x = v[i];
        const double t = f + x;
        if (std::fabs(f) >= std::fabs(x)) c += (f - t) + x;   // a NaN operand makes the comparison false: the else branch, as in C
        else c += (x - t) + f;
        f = t;
    }
    if (c != 0.0 && std::isfinite(c)) f += c;    // "if (c && Py_IS_FINITE(c))": a non-finite compensation is dropped
    return f;
}

double py_sum(const double* v, size_t n) { return py_sum(v, n, config().sum); }

double py_sum(const std::vector<double>& v) { return py_sum(v.data(), v.size(), config().sum); }

}  // namespace ph::kc::pynum
