// SPDX-License-Identifier: GPL-3.0-only
// Track num of plan 3 (contract 4.15, D7, D34): py_degrees and py_radians (NU.1, unit prefix pynum_angle_), py_isclose (NU.2, unit prefix pynum_isclose_),
// py_tan and py_acos (NU.12, unit prefix pynum_trig_).
// The vectors under vectors/num/py_degrees.jsonl, py_radians.jsonl and py_isclose.jsonl are made by CPython 3.12.3 (host/tools/kc_num/gen_vectors.py --section pynum).
#include "p1util.h"
#include "numstream.h"   // after p1util.h (p1util.h declares kc_*_fma weak first)
#include <cmath>

using namespace ph::kc::pynum;

KC_TEST(pynum_angle_pins) {
    KC_CHECK_BITS_EQ(kPyPi, 0x1.921fb54442d18p+1);
    KC_CHECK_BITS_EQ(py_degrees(kPyPi), 180.0);          KC_CHECK_BITS_EQ(py_radians(180.0), kPyPi);
    KC_CHECK_BITS_EQ(py_degrees(1.0), 57.29577951308232); KC_CHECK_BITS_EQ(py_radians(1.0), 0.017453292519943295);
    KC_CHECK_BITS_EQ(py_degrees(-0.0), -0.0);            KC_CHECK_BITS_EQ(py_radians(-INFINITY), -INFINITY);
    KC_CHECK_BITS_EQ(py_degrees(1e308), INFINITY);       CHECK(std::isnan(py_degrees(NAN)));
}

KC_TEST(pynum_angle_product_form) {   // contract 4.15: x * (180.0 / kPyPi) and x * (kPyPi / 180.0), 8,000 draws of D0..D3
    p1::XorShift r(20261208);
    for (int i = 0; i < 8000; i++) { const double x = p1::draw(r, i % 4);
        KC_CHECK_BITS_EQ(py_degrees(x), x * (180.0 / kPyPi));  KC_CHECK_BITS_EQ(py_radians(x), x * (kPyPi / 180.0)); }
}

KC_TEST(pynum_angle_vectors) { CHECK(run_vector_file("num/py_degrees.jsonl") >= 3000); CHECK(run_vector_file("num/py_radians.jsonl") >= 3000); }

KC_TEST(pynum_isclose_branches) {
    CHECK(py_isclose(1.0, 1.0));  CHECK(py_isclose(0.0, -0.0));  CHECK(py_isclose(INFINITY, INFINITY));  CHECK(!py_isclose(INFINITY, -INFINITY));
    CHECK(!py_isclose(INFINITY, 1e308));  CHECK(!py_isclose(NAN, NAN));  CHECK(py_isclose(1.0, 1.0 + 1e-10));  CHECK(!py_isclose(1.0, 1.0 + 1e-8));
    CHECK(!py_isclose(0.0, 1e-12));  CHECK(py_isclose(0.0, 1e-12, 1e-9, 1e-9));
    CHECK(!py_isclose(1.0, 2.0, NAN, 0.0));  CHECK(py_isclose(1.0, 1.0, NAN, 0.0));   // a NaN tolerance is not negative; a == b answers first
}
KC_TEST(pynum_isclose_errors) {
    struct Case { double a, b, rel, abs; };
    static const Case cases[] = {{1.0, 1.0, -1e-9, 0.0}, {1.0, 2.0, 1e-9, -1.0}, {1.0, 1.0, -0.5, -0.5}};   // the tolerances are checked before a == b
    for (const Case& c : cases) {
        bool ok = false;
        try { py_isclose(c.a, c.b, c.rel, c.abs); } catch (const PyError& e) { ok = e.kind() == PyError::Kind::Value && std::string(e.what()) == "tolerances must be non-negative"; }
        CHECK(ok); }
}
KC_TEST(pynum_isclose_vectors) { CHECK(run_vector_file("num/py_isclose.jsonl") >= 4000); }

// NU.12: py_tan and py_acos (contract 4.15): the libm of config().libm, ValueError("math domain error") for acos outside [-1, 1] and for tan of an
// infinity, nan passes. The vectors num/py_tan.jsonl and py_acos.jsonl are made by CPython 3.12.3 on glibc 2.39 with its FMA variants (NU.7).
namespace {
// calc_skew_factor of the real skew_correction module (F4 4), each operation a separate rounding, left to right:
// side = math.sqrt(2*ac*ac + 2*bd*bd - 4*ad*ad) / 2.; math.tan(math.pi/2 - math.acos((ac*ac - side*side - ad*ad) / (2*side*ad)))
double skew_factor(double ac, double bd, double ad) {
    const double side = py_sqrt(2.0 * ac * ac + 2.0 * bd * bd - 4.0 * ad * ad) / 2.0;
    return py_tan(kPyPi / 2.0 - py_acos((ac * ac - side * side - ad * ad) / (2.0 * side * ad)));
}
// true when f throws PyError of kind Value with the text "math domain error"
bool value_error(void (*f)()) {
    try { f(); } catch (const PyError& e) { return e.kind() == PyError::Kind::Value && std::string(e.what()) == "math domain error"; }
    return false;
}
}  // namespace

KC_TEST(pynum_trig_skew_triples) {   // F4 4 (the real module)
    struct { double ac, bd, ad, want; } t[] = {{141.5, 141.2, 100.0, 0.0021223946974441455}, {100.2, 99.9, 70.9, 0.002998535926819172}, {150.0, 140.0, 100.0, 0.06913409073967144}, {141.421356, 141.421356, 100.0, 0.0}};
    for (const auto& c : t) KC_CHECK_BITS_EQ(skew_factor(c.ac, c.bd, c.ad), c.want);
}
KC_TEST(pynum_trig_errors_and_specials) {
    CHECK(value_error([] { py_acos(1.0000000000000002); }));  CHECK(value_error([] { py_acos(-2.0); }));  CHECK(value_error([] { py_acos(INFINITY); }));
    CHECK(value_error([] { py_tan(INFINITY); }));  CHECK(value_error([] { py_tan(-INFINITY); }));   // text "math domain error", kind Value
    CHECK(std::isnan(py_tan(NAN)) && std::isnan(py_acos(NAN)));  KC_CHECK_BITS_EQ(py_acos(1.0), 0.0);  KC_CHECK_BITS_EQ(py_acos(-1.0), kPyPi);  KC_CHECK_BITS_EQ(py_tan(-0.0), -0.0);
}
KC_TEST(pynum_trig_vectors) { CHECK(run_vector_file("num/py_tan.jsonl") >= 3000); CHECK(run_vector_file("num/py_acos.jsonl") >= 3000); }

// For every input of libm_tan.jsonl and libm_acos.jsonl on which glibc's fma and sse2 outputs differ (group_variants of p1util.h, NU.10), py_tan
// and py_acos follow config().libm: Fma gives the fma output, Sse2 the sse2 output (an acos input outside [-1, 1] is skipped). need = SCAN_MIN of
// NU.7 (40), so the test cannot pass without checking an input.
KC_TEST(pynum_trig_libm_variant_follows_config) {
    struct { const char* file; double (*fn)(double); bool acos; size_t need; } specs[] = {{"num/libm_tan.jsonl", py_tan, false, 40}, {"num/libm_acos.jsonl", py_acos, true, 40}};
    for (const auto& s : specs) {
        std::map<std::string, VariantPair> by_input;
        if (!group_variants(s.file, by_input)) KC_SKIP(("missing data file: " + kct::vector_dir() + "/" + s.file).c_str());
        size_t checked = 0;
        p1::ConfigGuard guard;
        for (const auto& kv : by_input) {
            const VariantPair& p = kv.second;
            if (p.fma.empty() || p.sse2.empty()) { CHECK(!"every input has an fma and an sse2 line"); continue; }
            const double x = hx(p.in.at(0).get<std::string>()), want_fma = hx(p.fma), want_sse2 = hx(p.sse2);
            if (bits(want_fma) == bits(want_sse2) || (std::isnan(want_fma) && std::isnan(want_sse2))) continue;
            if (s.acos && !(x >= -1.0 && x <= 1.0)) continue;
            checked++;
            config().libm = LibmVariant::Fma;
            KC_CHECK_BITS_EQ(s.fn(x), want_fma);
            config().libm = LibmVariant::Sse2;
            KC_CHECK_BITS_EQ(s.fn(x), want_sse2);
        }
        printf("pynum_trig_libm_variant_follows_config %s: %zu inputs checked\n", s.file, checked);
        CHECK(checked >= s.need);
    }
}
