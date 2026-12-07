// SPDX-License-Identifier: GPL-3.0-only
// Port of K/extras/thermistor.py (Thermistor.setup_coefficients, setup_coefficients_beta, calc_adc) and of the sorts at thermistor.py:99 and
// adc_temperature.py:36. Every division goes through py_div (a zero divisor is Python's ZeroDivisionError), every real power, root, logarithm and
// exponential through pynum, in the left-to-right operation order of the Python (F2b 3.5).
#include "thermistor.h"
#include <ph/kc/errors.h>
#include <ph/kc/pynum.h>
#include <algorithm>

namespace ph::kc {

namespace {
constexpr double kKelvinToCelsius = -273.15;   // thermistor.py:9

// Python orders two tuples at the first index whose items are not ==, by < there (all items equal: not less)
bool point_less(const ThermPoint& a, const ThermPoint& b) {
    if (!(a.first == b.first)) return a.first < b.first;
    if (!(a.second == b.second)) return a.second < b.second;
    return false;
}
}  // namespace

Thermistor::Thermistor(double pullup, double inline_resistor) : pullup_(pullup), inline_resistor_(inline_resistor) {}

void Thermistor::setup_coefficients(double t1, double r1, double t2, double r2, double t3, double r3) {
    using namespace pynum;
    double inv_t1 = py_div(1.0, t1 - kKelvinToCelsius);
    double inv_t2 = py_div(1.0, t2 - kKelvinToCelsius);
    double inv_t3 = py_div(1.0, t3 - kKelvinToCelsius);
    double ln_r1 = py_log(r1);
    double ln_r2 = py_log(r2);
    double ln_r3 = py_log(r3);
    double ln3_r1 = py_pow(ln_r1, 3.0), ln3_r2 = py_pow(ln_r2, 3.0), ln3_r3 = py_pow(ln_r3, 3.0);

    double inv_t12 = inv_t1 - inv_t2, inv_t13 = inv_t1 - inv_t3;
    double ln_r12 = ln_r1 - ln_r2, ln_r13 = ln_r1 - ln_r3;
    double ln3_r12 = ln3_r1 - ln3_r2, ln3_r13 = ln3_r1 - ln3_r3;

    // thermistor.py:32-33: a * b / c is (a * b) / c; the numerator is evaluated before the denominator
    double num = inv_t12 - py_div(inv_t13 * ln_r12, ln_r13);
    double den = ln3_r12 - py_div(ln3_r13 * ln_r12, ln_r13);
    c3_ = py_div(num, den);
    if (c3_ <= 0.0) {
        double beta = py_div(ln_r13, inv_t13);
        setup_coefficients_beta(t1, r1, beta);
        return;
    }
    c2_ = py_div(inv_t12 - c3_ * ln3_r12, ln_r12);
    c1_ = inv_t1 - c2_ * ln_r1 - c3_ * ln3_r1;
}

void Thermistor::setup_coefficients_beta(double t1, double r1, double beta) {
    using namespace pynum;
    double inv_t1 = py_div(1.0, t1 - kKelvinToCelsius);
    double ln_r1 = py_log(r1);
    c3_ = 0.0;
    c2_ = py_div(1.0, beta);
    c1_ = inv_t1 - c2_ * ln_r1;
}

double Thermistor::calc_adc(double temp) const {
    using namespace pynum;
    if (temp <= kKelvinToCelsius) return 1.0;
    double inv_t = py_div(1.0, temp - kKelvinToCelsius);
    double ln_r;
    if (c3_ != 0.0) {   // `if self.c3:` is the truthiness of a real, non-zero (NaN is true)
        // Cardano's formula
        double y = py_div(c1_ - inv_t, 2.0 * c3_);
        double q3 = py_pow(py_div(c2_, 3.0 * c3_), 3.0);
        double y2 = py_pow2(y);
        double x = py_sqrt(q3 + y2);
        double third = py_div(1.0, 3.0);
        double p1 = py_math_pow(x - y, third);   // two calls, in this order
        double p2 = py_math_pow(x + y, third);
        ln_r = p1 - p2;
    } else {
        ln_r = py_div(inv_t - c1_, c2_);
    }
    double r = py_exp(ln_r) + inline_resistor_;
    return py_div(r, pullup_ + r);
}

double Thermistor::calc_temp(double) const { throw NotPortedError("Thermistor.calc_temp", 4); }

std::array<ThermPoint, 3> sorted_points(std::array<ThermPoint, 3> pts) {
    std::stable_sort(pts.begin(), pts.end(), point_less);
    return pts;
}

std::pair<double, double> adc_minmax(const std::function<double(double)>& calc_adc, double min_temp, double max_temp) {
    double a = calc_adc(min_temp);   // list comprehension order: min first
    double b = calc_adc(max_temp);
    if (b < a) std::swap(a, b);      // sorted() of two numbers: swapped only when the second is less than the first
    return {a, b};
}

}  // namespace ph::kc
