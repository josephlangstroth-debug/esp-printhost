// SPDX-License-Identifier: GPL-3.0-only
// Task P1.4: pynum core (py_pow, py_pow2, math functions, arithmetic, int), unit prefix pynum_.
// The vectors under vectors/num/py_*.jsonl are made by CPython 3.12.3 (host/tools/kc_num/gen_vectors.py --section pynum).
#include "p1util.h"
#include <cmath>
#include <cstring>
#include <map>
#include <set>

using namespace ph::kc::pynum;

namespace {

// xorshift64* of contract 4.7: the same generator as the Python side (gen_vectors.py) and kc_num_stream
struct XorShift {
    uint64_t s;
    explicit XorShift(uint64_t seed) : s(seed) {}
    uint64_t next() {
        s ^= s >> 12; s ^= s << 25; s ^= s >> 27;
        return s * 0x2545F4914F6CDD1Dull;
    }
    double u() { return static_cast<double>(next() >> 11) * 0x1p-53; }
};

// D0..D3 of contract 4.7
double draw(XorShift& r, int dist) {
    switch (dist) {
        case 0: return r.u();
        case 1: return r.u() * 1000.0;
        case 2: { double u = r.u(); int k = static_cast<int>(r.next() % 41); return u * std::ldexp(1.0, k - 20); }
        default:
            for (;;) {
                uint64_t b = r.next();
                double x; std::memcpy(&x, &b, sizeof x);
                if (std::isfinite(x)) return x;
            }
    }
}

bool throws_kind(void (*f)(), PyError::Kind k, const char* msg) {
    try { f(); } catch (const PyError& e) { return e.kind() == k && std::string(e.what()) == msg; }
    return false;
}

}  // namespace

KC_TEST(pynum_pow2_feed_rates) {   // F/60 for F = 1..60000
    std::set<int> differs;
    std::vector<uint64_t> want_bits;
    std::map<int, uint64_t> out;
    for (const auto& row : kct::read_jsonl(kct::vector_dir() + "/num/py_pow2_feed_differs.jsonl")) {
        int F = row.at("F").get<int>();
        differs.insert(F);
        out[F] = bits(hx(row.at("out").get<std::string>()));
    }
    for (int Fv = 1; Fv <= 60000; ++Fv) {
        double x = Fv / 60.0;
        uint64_t want = differs.count(Fv) ? out[Fv] : bits(x * x);
        KC_CHECK_EQ(bits(py_pow2(x)), want);
    }
    for (int Fv : {161, 322, 644, 1288, 2576}) {
        double x = Fv / 60.0;
        CHECK(differs.count(Fv));
        CHECK(bits(py_pow2(x)) != bits(x * x));
    }
    CHECK(differs.size() >= 18);   // 18 of the first 30,000 are known (SPEC 5.7)
}

KC_TEST(pynum_pow2_equals_pow_everywhere) {
    CHECK(run_vector_file("num/py_pow2.jsonl") >= 3000);
    size_t bad = 0, thrown = 0;
    for (int dist = 0; dist < 4; ++dist) {
        XorShift rng(1);
        for (int i = 0; i < 1000000; ++i) {
            double x = draw(rng, dist);
            bool pt = false; PyError::Kind pk = PyError::Kind::Value; double want = 0;
            try { want = py_pow(x, 2.0); } catch (const PyError& e) { pt = true; pk = e.kind(); }
            try {
                double got = py_pow2(x);
                if (pt || bits(got) != bits(want)) { if (bad++ < 5) printf("pow2 differs from pow for x = %s\n", kct::show_bits(x).c_str()); }
            } catch (const PyError& e) {
                thrown++;
                if (!pt || e.kind() != pk) { if (bad++ < 5) printf("pow2 throws differently from pow for x = %s\n", kct::show_bits(x).c_str()); }
            }
        }
    }
    KC_CHECK_EQ(bad, 0);
    CHECK(thrown > 0);   // D3 reaches the overflow range, so the throwing path is exercised
}

KC_TEST(pynum_pow2_x_times_x_variant) {
    config().pow2_exact = false;
    KC_CHECK_EQ(bits(py_pow2(161 / 60.0)), bits(161 / 60.0 * (161 / 60.0)));
    config().pow2_exact = true;
    CHECK(bits(py_pow2(161 / 60.0)) != bits(161 / 60.0 * (161 / 60.0)));
}

KC_TEST(pynum_pow_ladder_vectors) {   // out or err+msg equal; py_pow2.jsonl also holds the sqrt(2^k) neighbours and |x| in 1e-165..1e-150
    CHECK(run_vector_file("num/py_pow.jsonl") >= 3000);
    CHECK(run_vector_file("num/py_pow2.jsonl") >= 3000);
}

KC_TEST(pynum_math_funcs_vectors) {
    for (const char* f : {"py_math_pow", "py_exp", "py_log", "py_sqrt"}) CHECK(run_vector_file(std::string("num/") + f + ".jsonl") >= 1000);
}

KC_TEST(pynum_arith_vectors) {
    for (const char* f : {"py_div", "py_floordiv", "py_mod", "py_min", "py_max", "py_floordiv_i", "py_mod_i"})
        CHECK(run_vector_file(std::string("num/") + f + ".jsonl") >= 500);
    CHECK(run_vector_file("num/py_int.jsonl") >= 200);
}

KC_TEST(pynum_errors) {
    try { py_div(1.0, 0.0); CHECK(false); } catch (const PyError& e) {
        KC_CHECK_EQ(int(e.kind()), int(PyError::Kind::ZeroDivision));
        KC_CHECK_EQ(std::string(e.what()), "float division by zero");
    }
    CHECK(throws_kind([] { py_pow(0.0, -1.0); }, PyError::Kind::ZeroDivision, "0.0 cannot be raised to a negative power"));
    CHECK(throws_kind([] { py_pow(-0.0, -3.0); }, PyError::Kind::ZeroDivision, "0.0 cannot be raised to a negative power"));
    CHECK(throws_kind([] { py_pow(1e200, 2.0); }, PyError::Kind::Overflow, "(34, 'Numerical result out of range')"));
    CHECK(throws_kind([] { py_pow2(1e200); }, PyError::Kind::Overflow, "(34, 'Numerical result out of range')"));
    try { py_pow(-8.0, 1 / 3.); CHECK(false); } catch (const PyError& e) { KC_CHECK_EQ(int(e.kind()), int(PyError::Kind::Unsupported)); }
    CHECK(throws_kind([] { py_log(0.0); }, PyError::Kind::Value, "math domain error"));
    CHECK(throws_kind([] { py_log(-1.0); }, PyError::Kind::Value, "math domain error"));
    CHECK(throws_kind([] { py_exp(1000.0); }, PyError::Kind::Overflow, "math range error"));
    CHECK(throws_kind([] { py_sqrt(-1.0); }, PyError::Kind::Value, "math domain error"));
    CHECK(throws_kind([] { py_math_pow(0.0, -1.0); }, PyError::Kind::Value, "math domain error"));
    CHECK(throws_kind([] { py_math_pow(10.0, 400.0); }, PyError::Kind::Overflow, "math range error"));
    CHECK(throws_kind([] { py_floordiv_i(1, 0); }, PyError::Kind::ZeroDivision, "integer division or modulo by zero"));
    // a finite underflow is not an error
    KC_CHECK_BITS_EQ(py_pow(10.0, -400.0), 0.0);
    KC_CHECK_BITS_EQ(py_exp(-1000.0), 0.0);
}

KC_TEST(pynum_pow_specials) {   // the ladder of float_pow, one case per branch
    KC_CHECK_BITS_EQ(py_pow(0.0, 0.0), 1.0);
    KC_CHECK_BITS_EQ(py_pow(NAN, 0.0), 1.0);
    CHECK(std::isnan(py_pow(NAN, 2.0)));
    KC_CHECK_BITS_EQ(py_pow(1.0, NAN), 1.0);
    CHECK(std::isnan(py_pow(2.0, NAN)));
    KC_CHECK_BITS_EQ(py_pow(-1.0, INFINITY), 1.0);
    KC_CHECK_BITS_EQ(py_pow(2.0, INFINITY), INFINITY);
    KC_CHECK_BITS_EQ(py_pow(0.5, INFINITY), 0.0);
    KC_CHECK_BITS_EQ(py_pow(2.0, -INFINITY), 0.0);
    KC_CHECK_BITS_EQ(py_pow(0.5, -INFINITY), INFINITY);
    KC_CHECK_BITS_EQ(py_pow(-INFINITY, 3.0), -INFINITY);
    KC_CHECK_BITS_EQ(py_pow(-INFINITY, 2.0), INFINITY);
    KC_CHECK_BITS_EQ(py_pow(-INFINITY, -3.0), -0.0);
    KC_CHECK_BITS_EQ(py_pow(-INFINITY, -2.0), 0.0);
    KC_CHECK_BITS_EQ(py_pow(-0.0, 3.0), -0.0);
    KC_CHECK_BITS_EQ(py_pow(-0.0, 2.0), 0.0);
    KC_CHECK_BITS_EQ(py_pow(-1.0, 1e300), 1.0);
    KC_CHECK_BITS_EQ(py_pow(-1.0, 3.0), -1.0);
    KC_CHECK_BITS_EQ(py_pow(-2.0, 3.0), -8.0);
    KC_CHECK_BITS_EQ(py_pow(-2.0, 2.0), 4.0);
    KC_CHECK_BITS_EQ(py_pow(2.0, 10.0), 1024.0);
}

KC_TEST(pynum_int_boundaries) {
    KC_CHECK_EQ(py_int(0.5), 0);
    KC_CHECK_EQ(py_int(-0.5), 0);
    KC_CHECK_EQ(py_int(2.9999999999999996), 2);
    KC_CHECK_EQ(py_int(-2.5), -2);
    KC_CHECK_EQ(py_int(0x1p62), int64_t(1) << 62);
    // |x| >= 2^63 and inf throw Overflow, nan Value
    CHECK(throws_kind([] { py_int(0x1p63); }, PyError::Kind::Overflow, "int too large to convert to int64"));
    CHECK(throws_kind([] { py_int(-0x1p63); }, PyError::Kind::Overflow, "int too large to convert to int64"));
    CHECK(throws_kind([] { py_int(INFINITY); }, PyError::Kind::Overflow, "cannot convert float infinity to integer"));
    CHECK(throws_kind([] { py_int(NAN); }, PyError::Kind::Value, "cannot convert float NaN to integer"));
    CHECK(run_vector_file("num/py_int_clock.jsonl") >= 8000);
    CHECK(run_vector_file("num/py_int_round.jsonl") >= 7);   // the print_time_to_clock, seconds_to_clock and int(x+.5) families of contract 4.7
}

KC_TEST(pynum_min_max_nan) {
    CHECK(std::isnan(py_min(NAN, 1.0)));
    KC_CHECK_BITS_EQ(py_min(1.0, NAN), 1.0);
    KC_CHECK_BITS_EQ(py_min(0.0, -0.0), 0.0);
    KC_CHECK_BITS_EQ(py_max(0.0, -0.0), 0.0);
    KC_CHECK_BITS_EQ(py_min(-0.0, 0.0), -0.0);
    CHECK(std::isnan(py_max(NAN, 1.0)));
    KC_CHECK_BITS_EQ(py_max(1.0, NAN), 1.0);
}

KC_TEST(pynum_floordiv_mod_known) {
    KC_CHECK_BITS_EQ(py_floordiv(5.0, 0.3), 16.0);
    KC_CHECK_BITS_EQ(py_floordiv(-5.0, 0.3), -17.0);
    KC_CHECK_BITS_EQ(py_mod(5.0, 0.3), 0.20000000000000018);
    KC_CHECK_BITS_EQ(py_mod(-5.0, 3.0), 1.0);
    KC_CHECK_BITS_EQ(py_mod(5.0, -3.0), -1.0);
    KC_CHECK_BITS_EQ(py_mod(-6.0, 3.0), 0.0);     // a zero remainder takes the sign of the divisor
    KC_CHECK_BITS_EQ(py_mod(6.0, -3.0), -0.0);
    KC_CHECK_BITS_EQ(py_floordiv(-0.0, 3.0), -0.0);
}

KC_TEST(pynum_int_floor_semantics) {
    KC_CHECK_EQ(py_floordiv_i(7, 2), 3);
    KC_CHECK_EQ(py_floordiv_i(-7, 2), -4);
    KC_CHECK_EQ(py_floordiv_i(7, -2), -4);
    KC_CHECK_EQ(py_floordiv_i(-7, -2), 3);
    KC_CHECK_EQ(py_mod_i(-7, 2), 1);
    KC_CHECK_EQ(py_mod_i(7, -2), -1);
    KC_CHECK_EQ(py_mod_i(INT64_MIN, -1), 0);
    CHECK(throws_kind([] { py_floordiv_i(INT64_MIN, -1); }, PyError::Kind::Overflow, "int too large to convert to int64"));
}
