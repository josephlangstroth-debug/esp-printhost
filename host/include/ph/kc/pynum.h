// SPDX-License-Identifier: GPL-3.0-only
// pynum: CPython 3.12.3-exact float and int arithmetic for the kc core (contract section 3.1). Portable to the ESP apart from
// the exceptions (PC only until stage 4). The libm underneath is the vendored set of kc_libm.h: musl v1.2.6 for pow, exp, log and
// kc_fma (contract 3.1), glibc 2.39 for tan and acos (py_tan, py_acos; contract 4.15).
#pragma once
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace ph::kc::pynum {

enum class SumMode { Neumaier312, Naive311 };       // spec 5.7; Neumaier312 is the gate default
enum class LibmVariant { Fma, Sse2 };               // Fma = the reference (glibc 2.39 ifunc on a CPU with FMA)
struct Config {                                     // process-global, set once before use (kc_run option, test fixtures)
    LibmVariant libm = LibmVariant::Fma;
    SumMode sum = SumMode::Neumaier312;
    bool pow2_exact = true;                          // false = the "x**2 as x*x" sensitivity variant (SPEC 5.8.8)
};
Config& config();

// thrown where CPython raises; the message is the text CPython 3.12.3 gives (str(exception))
class PyError : public std::runtime_error {
public:
    enum class Kind { ZeroDivision, Overflow, Value, Unsupported };
    PyError(Kind k, std::string msg);
    Kind kind() const { return kind_; }
private:
    Kind kind_;
};

// float ** float, CPython 3.12 float_pow ladder: special cases first, then libm pow(|x|, y) of the selected variant, negate for an odd
// integer exponent of a negative base. A negative base with a non-integer exponent throws Unsupported (Python returns complex).
// An infinite result from finite input throws Overflow "(34, 'Numerical result out of range')".
double py_pow(double x, double y);
// == py_pow(x, 2.0) bit for bit for every double. Fast path only when 1e-150 <= |x| <= 1e150: r = x*x; Dekker error e; if |e| < 0.45*ulp(r)
// return r (ulp on the side of the error), otherwise py_pow. No fma call. x*x when !config().pow2_exact.
double py_pow2(double x);
double py_math_pow(double x, double y);   // math.pow: ValueError("math domain error"), OverflowError("math range error")
double py_exp(double x);                  // math.exp: libm exp of the selected variant; OverflowError("math range error")
double py_log(double x);                  // math.log(x), one argument; ValueError("math domain error") for x <= 0
double py_sqrt(double x);                 // std::sqrt (correctly rounded); ValueError for x < 0

// sum(list_of_floats) with start = int 0: first element added as 0 + x (-0.0 becomes 0.0), then the exact model of F3 6.1 (Neumaier312) or the
// naive left fold (Naive311). Defined by task P1.5 (src/kc/pynum/sum.cpp).
double py_sum(const double* v, size_t n, SumMode mode);
double py_sum(const double* v, size_t n);                   // uses config().sum
double py_sum(const std::vector<double>& v);
// round(x, ndigits) -> float. Defined by task P1.5 (src/kc/pynum/round.cpp).
double py_round(double x, int ndigits);

double py_div(double a, double b);        // a / b; ZeroDivision "float division by zero" when b == 0
double py_floordiv(double a, double b);   // a // b (port of float_divmod); ZeroDivision when b == 0
double py_mod(double a, double b);        // a % b
double py_min(double a, double b);        // min(a, b): the first argument wins ties; NaN as Python
double py_max(double a, double b);
double py_fma(double x, double y, double z);   // = kc_fma
int64_t py_int(double x);                 // int(x): truncation; OverflowError for inf and for |x| >= 2^63, ValueError for nan
int64_t py_floordiv_i(int64_t a, int64_t b);   // Python integer // and %, floor semantics, ZeroDivision; INT64_MIN // -1 throws Overflow
int64_t py_mod_i(int64_t a, int64_t b);

// ---- plan 3 (contract 4.15, D7, D34; the num track): the trig, angle and isclose functions, defined in src/kc/pynum/trig.cpp (py_tan and
// py_acos: NU.12; py_degrees and py_radians: NU.1) and src/kc/pynum/isclose.cpp (py_isclose: NU.2).
inline constexpr double kPyPi = 3.141592653589793;           // math.pi (0x1.921fb54442d18p+1)
double py_tan(double x); double py_acos(double x);          // D34: only these two; py_sin, py_cos, py_atan are NOT declared (deferred until a reachable call site exists: the only ones are the rapid scan of bed_mesh.py 1177, 1206-1208)
// math.tan, math.acos with the libm of config().libm (Fma is the reference: glibc 2.39's FMA variants); ValueError("math domain error") for acos outside [-1, 1] and for tan of an infinity; nan passes
double py_degrees(double x);   // x * (180.0 / kPyPi): CPython's radToDeg multiplication (one rounding of the constant, one of the product)
double py_radians(double x);   // x * (kPyPi / 180.0)
bool py_isclose(double a, double b, double rel_tol = 1e-09, double abs_tol = 0.0);   // math.isclose: a == b, then infinities, then diff <= abs(rel_tol * b) or diff <= abs(rel_tol * a) or diff <= abs_tol; ValueError("tolerances must be non-negative")

}  // namespace ph::kc::pynum
