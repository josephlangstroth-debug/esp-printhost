// SPDX-License-Identifier: GPL-3.0-only
// Track num of plan 3 (contract 4.15, D7, D34): py_degrees and py_radians (NU.1, unit prefix pynum_angle_), py_isclose (NU.2, unit prefix pynum_isclose_).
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
