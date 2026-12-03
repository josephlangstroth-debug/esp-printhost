// SPDX-License-Identifier: GPL-3.0-only
// pynum core (contract section 3.1, task P1.4): the CPython 3.12.3 float ladder, math functions, arithmetic and int conversion.
// py_sum and py_round are in sum.cpp and round.cpp (task P1.5).
#include <ph/kc/pynum.h>
#include <ph/kc/kc_libm.h>
#include <cmath>
#include <limits>
#include <utility>

namespace ph::kc::pynum {

Config& config() {
    static Config c;
    return c;
}

PyError::PyError(Kind k, std::string msg) : std::runtime_error(std::move(msg)), kind_(k) {}

namespace {

constexpr const char* kErange = "(34, 'Numerical result out of range')";   // OverflowError(errno.ERANGE, strerror) as str() prints it

[[noreturn]] void raise(PyError::Kind k, const char* msg) { throw PyError(k, msg); }

// DOUBLE_IS_ODD_INTEGER of floatobject.c
bool is_odd_integer(double x) { return std::fmod(std::fabs(x), 2.0) == 1.0; }

double libm_pow(double x, double y) {
    return config().libm == LibmVariant::Fma ? kc_pow_fma(x, y) : kc_pow_sse2(x, y);
}
double libm_exp(double x) { return config().libm == LibmVariant::Fma ? kc_exp_fma(x) : kc_exp_sse2(x); }
double libm_log(double x) { return config().libm == LibmVariant::Fma ? kc_log_fma(x) : kc_log_sse2(x); }

// is_error() of mathmodule.c for a result of the given errno-class: EDOM -> ValueError, ERANGE -> OverflowError unless |r| < 1.5 (underflow)
[[noreturn]] void math_domain_error() { raise(PyError::Kind::Value, "math domain error"); }
[[noreturn]] void math_range_error() { raise(PyError::Kind::Overflow, "math range error"); }

}  // namespace

double py_pow(double x, double y) {
    bool negate_result = false;
    if (y == 0.0) return 1.0;                              // v**0 is 1, even 0**0
    if (std::isnan(x)) return x;                           // nan**w = nan, unless w == 0
    if (std::isnan(y)) return x == 1.0 ? 1.0 : y;          // v**nan = nan, unless v == 1
    if (std::isinf(y)) {                                   // 0.0 if |v| < 1; 1.0 if |v| == 1; inf if |v| > 1
        if (std::fabs(x) == 1.0) return 1.0;
        if ((y > 0.0) == (std::fabs(x) > 1.0)) return std::fabs(y);
        return 0.0;
    }
    if (std::isinf(x)) {
        const bool odd = is_odd_integer(y);
        if (y > 0.0) return odd ? x : std::fabs(x);
        return odd ? std::copysign(0.0, x) : 0.0;
    }
    if (x == 0.0) {                                        // 0**w is 0.0 if w positive, error if negative
        const bool odd = is_odd_integer(y);
        if (y < 0.0) raise(PyError::Kind::ZeroDivision, "0.0 cannot be raised to a negative power");
        return odd ? x : 0.0;
    }
    if (x < 0.0) {
        if (y != std::floor(y)) raise(PyError::Kind::Unsupported, "negative number cannot be raised to a fractional power");   // Python: complex
        x = -x;
        negate_result = is_odd_integer(y);
    }
    if (x == 1.0) return negate_result ? -1.0 : 1.0;       // 1**w is 1, (-1)**large_integer ends up here too
    // x is finite, positive, not 1.0; y is finite and nonzero: the platform pow of CPython is the selected variant here
    double r = libm_pow(x, y);
    if (std::isinf(r)) raise(PyError::Kind::Overflow, kErange);   // _Py_ADJUST_ERANGE1: an infinite result of finite input is ERANGE
    return negate_result ? -r : r;
}

double py_pow2(double x) {
    if (!config().pow2_exact) return x * x;
    if (!(std::fabs(x) >= 1e-150 && std::fabs(x) <= 1e150)) return py_pow(x, 2.0);   // Dekker range guard (contract 3.1)
    const double r = x * x;
    const double C = 134217729.0;                          // 2^27 + 1
    const double t = C * x, xh = t - (t - x), xl = x - xh; // Veltkamp split
    const double e = ((xh * xh - r) + 2.0 * xh * xl) + xl * xl;   // exact error of x*x for |x| in [1e-150, 1e150]
    const double ulp = e < 0 ? r - std::nextafter(r, -INFINITY) : std::nextafter(r, INFINITY) - r;   // spacing on the side of the error
    if (std::fabs(e) < 0.45 * ulp) return r;
    return py_pow(x, 2.0);
}

double py_math_pow(double x, double y) {
    double r = 0.0;
    if (!std::isfinite(x) || !std::isfinite(y)) {
        if (std::isnan(x)) {
            r = y == 0.0 ? 1.0 : x;                        // NaN**0 = 1
        } else if (std::isnan(y)) {
            r = x == 1.0 ? 1.0 : y;                        // 1**NaN = 1
        } else if (std::isinf(x)) {
            const bool odd_y = std::isfinite(y) && is_odd_integer(y);
            if (y > 0.0) r = odd_y ? x : std::fabs(x);
            else if (y == 0.0) r = 1.0;
            else r = odd_y ? std::copysign(0.0, x) : 0.0;
        } else {                                           // y is infinite, x finite
            if (std::fabs(x) == 1.0) r = 1.0;
            else if (y > 0.0 && std::fabs(x) > 1.0) r = y;
            else if (y < 0.0 && std::fabs(x) < 1.0) r = -y;   // result is +inf
            else r = 0.0;
        }
        return r;
    }
    r = libm_pow(x, y);                                    // finite ** finite
    if (std::isnan(r)) math_domain_error();                // only (negative)**(finite non-integer)
    if (std::isinf(r)) {
        if (x == 0.0) math_domain_error();                 // (+/-0.)**negative: divide-by-zero
        math_range_error();                                // overflow of x**y with x and y finite
    }
    return r;                                              // an underflow (errno ERANGE, |r| < 1.5) is not an error
}

double py_exp(double x) {
    const double r = libm_exp(x);
    if (std::isinf(r) && std::isfinite(x)) math_range_error();
    return r;                                              // nan only from nan; underflow to 0 is not an error
}

double py_log(double x) {                                  // m_log of mathmodule.c, then math_1 with can_overflow == 0
    if (std::isfinite(x)) {
        if (x > 0.0) return libm_log(x);
        math_domain_error();                               // log(0) = -inf and log(-ve) = nan are both errors
    }
    if (std::isnan(x)) return x;
    if (x > 0.0) return x;                                 // log(inf) = inf
    math_domain_error();                                   // log(-inf)
}

double py_sqrt(double x) {
    const double r = std::sqrt(x);
    if (std::isnan(r) && !std::isnan(x)) math_domain_error();
    return r;
}

double py_div(double a, double b) {
    if (b == 0.0) raise(PyError::Kind::ZeroDivision, "float division by zero");
    return a / b;
}

namespace {
// _float_div_mod of floatobject.c; the divisor is nonzero
void float_divmod(double vx, double wx, double* floordiv, double* mod) {
    *mod = std::fmod(vx, wx);
    double div = (vx - *mod) / wx;                         // fmod is exact, so vx - mod is an exact multiple of wx in the mathematical sense
    if (*mod) {                                            // the remainder takes the sign of the denominator (a nan is "true" here, as in C)
        if ((wx < 0) != (*mod < 0)) { *mod += wx; div -= 1.0; }
    } else {
        *mod = std::copysign(0.0, wx);                     // zero remainder: the sign of the denominator
    }
    if (div) {                                             // snap the quotient to the nearest integral value
        *floordiv = std::floor(div);
        if (div - *floordiv > 0.5) *floordiv += 1.0;
    } else {
        *floordiv = std::copysign(0.0, vx / wx);           // zero with the sign of the true quotient
    }
}
}  // namespace

double py_floordiv(double a, double b) {
    if (b == 0.0) raise(PyError::Kind::ZeroDivision, "float floor division by zero");
    double fd, m;
    float_divmod(a, b, &fd, &m);
    return fd;
}

double py_mod(double a, double b) {
    if (b == 0.0) raise(PyError::Kind::ZeroDivision, "float modulo");
    double fd, m;
    float_divmod(a, b, &fd, &m);
    return m;
}

double py_min(double a, double b) { return b < a ? b : a; }   // min(a, b): b replaces a only when b < a
double py_max(double a, double b) { return b > a ? b : a; }

double py_fma(double x, double y, double z) { return kc_fma(x, y, z); }

int64_t py_int(double x) {
    if (std::isnan(x)) raise(PyError::Kind::Value, "cannot convert float NaN to integer");
    if (std::isinf(x)) raise(PyError::Kind::Overflow, "cannot convert float infinity to integer");
    if (!(std::fabs(x) < 9223372036854775808.0)) raise(PyError::Kind::Overflow, "int too large to convert to int64");   // Python: a big int
    return static_cast<int64_t>(x);                        // truncation toward zero
}

int64_t py_floordiv_i(int64_t a, int64_t b) {
    if (b == 0) raise(PyError::Kind::ZeroDivision, "integer division or modulo by zero");
    if (b == -1) {
        if (a == std::numeric_limits<int64_t>::min()) raise(PyError::Kind::Overflow, "int too large to convert to int64");   // Python: a big int
        return -a;
    }
    int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) q -= 1;      // floor, not truncation
    return q;
}

int64_t py_mod_i(int64_t a, int64_t b) {
    if (b == 0) raise(PyError::Kind::ZeroDivision, "integer modulo by zero");
    if (b == -1) return 0;                                 // also INT64_MIN % -1, which is undefined in C
    int64_t m = a % b;
    if (m != 0 && ((m < 0) != (b < 0))) m += b;            // the sign of the divisor
    return m;
}

}  // namespace ph::kc::pynum
