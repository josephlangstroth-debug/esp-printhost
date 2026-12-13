// SPDX-License-Identifier: GPL-3.0-only
// py_round (task P1.5; part of ph_kc_pynum, declared in ph/kc/pynum.h): float.__round__(x, ndigits) of CPython 3.12.3 (Objects/floatobject.c,
// double___round___impl and double_round, the correctly rounded variant).
//
// CPython takes _Py_dg_dtoa(x, mode 3, ndigits), which is the exact binary value of x rounded half-even at ndigits decimals, builds the string
// "<sign>0<digits>e<exp>" and converts it back with the correctly rounding _Py_dg_strtod. The same two steps here:
//   0 <= ndigits <= 323: std::to_chars(fixed, ndigits) is printf("%.*f") (exact value, half-even on an exact tie), then strtod;
//   ndigits < 0: the exact decimal expansion (to_chars fixed with 1074 decimals is exact for every double), rounded half-even by hand on the digit
//                string at the 10^-ndigits place, then strtod of "<digits>e<k>".
// strtod is the C library's, correctly rounded in glibc and in musl; the program never calls setlocale, so the decimal point is '.'.
#include <ph/kc/pynum.h>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <string>

namespace ph::kc::pynum {

namespace {

constexpr int kNdigitsMax = 323;     // (DBL_MANT_DIG - DBL_MIN_EXP) * 0.30103, truncated: above it x rounds to itself
constexpr int kNdigitsMin = -308;    // -(DBL_MAX_EXP + 1) * 0.30103, truncated: below it x rounds to +-0.0

// to_chars(fixed, precision) of a finite non-negative double; at most 309 integer digits, the point and 1074 decimals
std::string fixed_digits(double a, int precision) {
    char buf[1500];
    std::to_chars_result r = std::to_chars(buf, buf + sizeof buf, a, std::chars_format::fixed, precision);
    if (r.ec != std::errc()) throw PyError(PyError::Kind::Value, "round: cannot format the value");
    return std::string(buf, r.ptr);
}

// decimal increment of a digit string of '0'..'9' ("" is 0): "199" -> "200", "999" -> "1000"
void increment(std::string& s) {
    size_t i = s.size();
    while (i > 0) {
        if (s[--i] == '9') { s[i] = '0'; continue; }
        s[i]++;
        return;
    }
    s.insert(s.begin(), '1');
}

// round |a| (finite) to a multiple of 10^k, k >= 1, half-even on the exact value; returns the value of "<digits>e<k>"
double round_to_tens(double a, int k) {
    const std::string full = fixed_digits(a, 1074);              // exact: integer digits, '.', 1074 decimals
    const size_t dot = full.find('.');
    std::string ip = full.substr(0, dot);
    const std::string frac = full.substr(dot + 1);
    if (ip.size() < static_cast<size_t>(k)) ip.insert(0, static_cast<size_t>(k) - ip.size(), '0');
    std::string head = ip.substr(0, ip.size() - static_cast<size_t>(k));            // the kept digits (possibly none)
    const std::string dropped = ip.substr(ip.size() - static_cast<size_t>(k));       // k digits that go
    // compare dropped.frac with exactly one half unit, "5" followed by zeros
    int cmp = 0;
    if (dropped[0] != '5') cmp = dropped[0] > '5' ? 1 : -1;
    for (size_t i = 1; cmp == 0 && i < dropped.size(); ++i) if (dropped[i] != '0') cmp = 1;
    for (size_t i = 0; cmp == 0 && i < frac.size(); ++i) if (frac[i] != '0') cmp = 1;
    bool up = cmp > 0;
    if (cmp == 0) up = !head.empty() && ((head.back() - '0') & 1);                   // exact tie: to even
    if (up) increment(head);
    size_t nz = head.find_first_not_of('0');
    if (nz == std::string::npos) return 0.0;
    head.erase(0, nz);
    return std::strtod((head + "e" + std::to_string(k)).c_str(), nullptr);
}

}  // namespace

double py_round(double x, int ndigits) {
    if (!std::isfinite(x)) return x;                              // nan and infinities round to themselves
    if (ndigits > kNdigitsMax) return x;
    if (ndigits < kNdigitsMin) return 0.0 * x;                    // +-0.0 with the sign of x
    const double a = std::fabs(x);
    double r;
    if (ndigits >= 0) r = std::strtod(fixed_digits(a, ndigits).c_str(), nullptr);
    else r = round_to_tens(a, -ndigits);
    if (std::isinf(r)) throw PyError(PyError::Kind::Overflow, "rounded value too large to represent");   // ERANGE with |r| >= 1
    return std::copysign(r, x);                                   // dtoa reports the sign of x even when no digit is left
}

}  // namespace ph::kc::pynum
