// SPDX-License-Identifier: GPL-3.0-only
// io_thermistor_* and io_ntcmath_* (contract 7, F2b 6.1): the thermistor numerics of K/extras/thermistor.py through pynum, the owner pairs
// by the arithmetic of mcu.py:520-525 applied to adc_minmax, the beta path, the tuple sort and the division errors.
#include "../kctest.h"
#include "../../../src/kc/io/thermistor.h"
#include <ph/kc/pynum.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>

using namespace ph::kc;

namespace {

// data of temperature_sensors.cfg:56-72
Thermistor epcos() {
    Thermistor t(4700.0, 0.0);
    t.setup_coefficients(25.0, 100000.0, 150.0, 1641.9, 250.0, 226.15);
    return t;
}
Thermistor atc() {
    Thermistor t(4700.0, 0.0);
    t.setup_coefficients(25.0, 100000.0, 160.0, 1074.0, 300.0, 82.78);
    return t;
}

}  // namespace

KC_TEST(io_thermistor_coefficients_epcos) { Thermistor t = epcos();
  KC_CHECK_BITS_EQ(t.c1(), 0x1.7a9b7ea4659f5p-11); KC_CHECK_BITS_EQ(t.c2(), 0x1.c697aa0bbff68p-13); KC_CHECK_BITS_EQ(t.c3(), 0x1.7f83547a7bb4ap-24); }
KC_TEST(io_thermistor_coefficients_atc) { Thermistor t = atc();
  KC_CHECK_BITS_EQ(t.c1(), 0x1.a13dc57955b30p-11); KC_CHECK_BITS_EQ(t.c2(), 0x1.bff8472c64e91p-13); KC_CHECK_BITS_EQ(t.c3(), 0x1.16715e1b87774p-24); }
KC_TEST(io_thermistor_calc_adc_values) {   // the five values of the contract 7 table
  KC_CHECK_BITS_EQ(epcos().calc_adc(0.0),   0x1.f8d8034d3f359p-1); KC_CHECK_BITS_EQ(epcos().calc_adc(130.0), 0x1.77435f999a5e2p-2);
  KC_CHECK_BITS_EQ(epcos().calc_adc(260.0), 0x1.42bc73d9edf83p-5); KC_CHECK_BITS_EQ(atc().calc_adc(0.0),    0x1.f94f108463276p-1);
  KC_CHECK_BITS_EQ(atc().calc_adc(290.0),   0x1.461da82760c49p-6); }
KC_TEST(io_thermistor_pairs) {   // mcu.py:520-525 with sample_count 8 and ADC_MAX 4095: max_adc = 32760.0; the formula is copied here (McuAdc itself is the mcu track's mcu_adc_thermistor_clamps; I.6 checks the sensor's floats)
  const double max_adc = 8 * 4095.0;
  Thermistor te = epcos(), ta = atc(); std::function<double(double)> fe = [&](double t) { return te.calc_adc(t); }, fa = [&](double t) { return ta.calc_adc(t); };   // the callable that PrinterADCtoTemperature::setup_minmax passes (I.6)
  struct P { bool is_atc; double tmin, tmax; int64_t lo, hi; };
  for (P p : {P{false, 0.0, 130.0, 12005, 32303}, P{true, 0.0, 290.0, 652, 32332}, P{false, 0.0, 260.0, 1290, 32303}}) {
    auto [a, b] = adc_minmax(p.is_atc ? fa : fe, p.tmin, p.tmax);
    int64_t lo = std::max<int64_t>(0, std::min<int64_t>(0xffff, ph::kc::pynum::py_int(a * max_adc)));   // named locals: std::max returns a reference to a temporary
    int64_t hi = std::max<int64_t>(0, std::min<int64_t>(0xffff, ph::kc::pynum::py_int(std::ceil(b * max_adc))));
    KC_CHECK_EQ(lo, p.lo); KC_CHECK_EQ(hi, p.hi); }
  auto [a, b] = adc_minmax(fe, 0.0, 130.0);   // F2b 3.13 intermediates: product before int and before ceil
  KC_CHECK_BITS_EQ(a * max_adc, 12005.489936119076); KC_CHECK_BITS_EQ(b * max_adc, 32302.115039980134);
  auto [c, d] = adc_minmax(fa, 0.0, 290.0);
  KC_CHECK_BITS_EQ(c * max_adc, 652.0724578938944); KC_CHECK_BITS_EQ(d * max_adc, 32331.87067930221); }
KC_TEST(io_ntcmath_beta_path) { Thermistor t(4700.0, 0.0); t.setup_coefficients_beta(25.0, 100000.0, 3974.0);   // the Honeywell default sensor
  KC_CHECK_BITS_EQ(t.c3(), 0.0); KC_CHECK_BITS_EQ(t.c2(), 1.0 / 3974.0);
  double inv_t1 = 1.0 / (25.0 - -273.15); KC_CHECK_BITS_EQ(t.c1(), inv_t1 - t.c2() * ph::kc::pynum::py_log(100000.0));
  NEAR(t.calc_adc(25.0), 100000.0 / (4700.0 + 100000.0), 1e-9);
  KC_CHECK_BITS_EQ(epcos().calc_adc(-273.15), 1.0); KC_CHECK_BITS_EQ(epcos().calc_adc(-300.0), 1.0);   // thermistor.py:58-59
  Thermistor f(4700.0, 0.0); f.setup_coefficients(25.0, 100000.0, 150.0, 1500.0, 250.0, 335.0);   // thermistor.py:34-39: these points give c3 < 0, so the fallback runs with beta = ln_r13 / inv_t13 and returns
  KC_CHECK_BITS_EQ(f.c3(), 0.0); KC_CHECK_BITS_EQ(f.c2(), 0x1.096c41eacf5a1p-12); }   // c2 = 1. / beta: measured by the beta-fallback oracle job s2-p3-io-beta-oracle
KC_TEST(io_ntcmath_sorted_points) { using P = ThermPoint;
  auto s = sorted_points({P{300.0, 82.78}, P{25.0, 100000.0}, P{160.0, 1074.0}});
  CHECK(s[0] == P(25.0, 100000.0) && s[1] == P(160.0, 1074.0) && s[2] == P(300.0, 82.78));
  auto u = sorted_points({P{25.0, 9.0}, P{25.0, 3.0}, P{10.0, 1.0}}); CHECK(u[0] == P(10.0, 1.0) && u[1] == P(25.0, 3.0) && u[2] == P(25.0, 9.0)); }
KC_TEST(io_ntcmath_division_errors) { Thermistor t(4700.0, 0.0);
  try { t.setup_coefficients(25.0, 1.0, 150.0, 1.0, 250.0, 2.0); CHECK(false); }   // ln_r12 == 0 : Python ZeroDivisionError
  catch (const ph::kc::pynum::PyError& e) { KC_CHECK_EQ(int(e.kind()), int(ph::kc::pynum::PyError::Kind::ZeroDivision)); KC_CHECK_EQ(std::string(e.what()), "float division by zero"); } }
