// SPDX-License-Identifier: GPL-3.0-only
// Thermistor numerics of K/extras/thermistor.py (contract 7, F2b 3.5) through pynum: the Steinhart-Hart coefficients, calc_adc, the tuple
// sort of CustomThermistor and the min/max ADC pair of PrinterADCtoTemperature.setup_minmax. calc_temp (runtime) is a plan 4 shell.
#pragma once
#include <array>
#include <functional>
#include <utility>

namespace ph::kc {

class Thermistor {
public:
    Thermistor(double pullup, double inline_resistor);
    // thermistor.py:17-41; the beta fallback of :34-39 calls setup_coefficients_beta and returns (the warning line is not kept)
    void setup_coefficients(double t1, double r1, double t2, double r2, double t3, double r3);
    // thermistor.py:42-48
    void setup_coefficients_beta(double t1, double r1, double beta);
    // thermistor.py:56-69
    double calc_adc(double temp) const;
    // thermistor.py:49-55 (runtime, contract 6.3): a shell until plan 4, throws NotPortedError("Thermistor.calc_temp", 4)
    [[noreturn]] double calc_temp(double adc) const;
    double c1() const { return c1_; }
    double c2() const { return c2_; }
    double c3() const { return c3_; }

private:
    double pullup_;
    double inline_resistor_;
    double c1_ = 0.0, c2_ = 0.0, c3_ = 0.0;
};

using ThermPoint = std::pair<double, double>;   // (temperature, resistance)

// thermistor.py:99 sorted([(t1, r1), (t2, r2), (t3, r3)]): stable, tuples ordered as Python orders them (temperature, then resistance)
std::array<ThermPoint, 3> sorted_points(std::array<ThermPoint, 3> pts);

// adc_temperature.py:34-36: [calc_adc(min_temp), calc_adc(max_temp)] (min first), then sorted() of the two numbers -> (min_adc, max_adc)
std::pair<double, double> adc_minmax(const std::function<double(double)>& calc_adc, double min_temp, double max_temp);

}  // namespace ph::kc
