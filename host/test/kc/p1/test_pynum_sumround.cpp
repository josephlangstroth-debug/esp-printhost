// SPDX-License-Identifier: GPL-3.0-only
// Task P1.5: py_sum (Neumaier 3.12 and naive 3.11) and py_round, unit prefix pynum_.
// The vectors under vectors/num/py_sum.jsonl and py_round.jsonl are made by CPython 3.12.3 (host/tools/kc_num/gen_vectors.py --section sum|round);
// the naive311 lines of py_sum come from a left fold over the same lists.
#include "p1util.h"
#include <cmath>
#include <vector>

using namespace ph::kc::pynum;

KC_TEST(pynum_sum_known) {
    using SM = SumMode;
    auto S = [&](std::vector<double> v, SM m) { return py_sum(v.data(), v.size(), m); };
    KC_CHECK_BITS_EQ(S({1e100, 1.0, -1e100}, SM::Neumaier312), 1.0);
    KC_CHECK_BITS_EQ(S({1e100, 1.0, -1e100}, SM::Naive311), 0.0);
    KC_CHECK_BITS_EQ(S(std::vector<double>(10, 0.1), SM::Neumaier312), 1.0);
    KC_CHECK_BITS_EQ(S(std::vector<double>(10, 0.1), SM::Naive311), 0.9999999999999999);
    KC_CHECK_BITS_EQ(S({0.1, 0.2, 0.3}, SM::Neumaier312), 0.6);
    KC_CHECK_BITS_EQ(S({0.1, 0.2, 0.3}, SM::Naive311), 0.6000000000000001);
    KC_CHECK_BITS_EQ(S({-0.0}, SM::Neumaier312), 0.0);          // int 0 + -0.0 is +0.0
    KC_CHECK_BITS_EQ(S({-0.0, -0.0}, SM::Neumaier312), 0.0);
    KC_CHECK_BITS_EQ(S({}, SM::Neumaier312), 0.0);
    KC_CHECK_BITS_EQ(S({1e308, 1e308, -1e308}, SM::Neumaier312), INFINITY);   // a non-finite compensation is dropped
    CHECK(std::isnan(S({INFINITY, 1.0, -INFINITY}, SM::Neumaier312)));
    // the same cases through the naive fold: the empty list, the start value, the overflow
    KC_CHECK_BITS_EQ(S({}, SM::Naive311), 0.0);
    KC_CHECK_BITS_EQ(S({-0.0}, SM::Naive311), 0.0);
    KC_CHECK_BITS_EQ(S({1e308, 1e308, -1e308}, SM::Naive311), INFINITY);
    CHECK(std::isnan(S({INFINITY, 1.0, -INFINITY}, SM::Naive311)));
}

KC_TEST(pynum_sum_default_mode) {
    const Config saved = config();
    const std::vector<double> v{0.1, 0.2, 0.3};
    config().sum = SumMode::Naive311;
    KC_CHECK_BITS_EQ(py_sum(v), 0.6000000000000001);
    KC_CHECK_BITS_EQ(py_sum(v.data(), v.size()), 0.6000000000000001);
    config().sum = SumMode::Neumaier312;
    KC_CHECK_BITS_EQ(py_sum(v), 0.6);
    KC_CHECK_BITS_EQ(py_sum(v.data(), v.size()), 0.6);
    config() = saved;
}

KC_TEST(pynum_sum_vectors) {
    CHECK(run_vector_file("num/py_sum.jsonl") >= 6000);
    // every line names its mode, and the file holds at least 3000 lines of each
    size_t neumaier = 0, naive = 0;
    for (const auto& row : kct::read_jsonl(kct::vector_dir() + "/num/py_sum.jsonl")) {
        const std::string mode = row.at("mode").get<std::string>();
        if (mode == "neumaier312") ++neumaier;
        else if (mode == "naive311") ++naive;
        else { g_fail++; printf("FAIL py_sum.jsonl: unknown mode '%s'\n", mode.c_str()); }
    }
    CHECK(neumaier >= 3000);
    CHECK(naive >= 3000);
}

KC_TEST(pynum_round_known) {   // CPython 3.12.3 results
    struct { double x; int n; double want; } t[] = {
        {2.675, 2, 2.67}, {0.125, 2, 0.12}, {1.005, 2, 1.0}, {0.15, 1, 0.1}, {0.25, 1, 0.2}, {0.35, 1, 0.3}, {2.5e-05, 5, 3e-05},
        {-0.001, 2, -0.0}, {-0.0, 2, -0.0}, {123456.789, -2, 123500.0}, {1e-323, 323, 1e-323}, {1.5, 324, 1.5}, {5e307, -308, 1e308},
        {4e307, -308, 0.0}, {1e308, -309, 0.0}, {2.5, 0, 2.0}};
    for (auto& c : t) KC_CHECK_BITS_EQ(py_round(c.x, c.n), c.want);
    // exact ties on the negative side go to even, and the neighbours of a tie decide by their side
    KC_CHECK_BITS_EQ(py_round(25.0, -1), 20.0);
    KC_CHECK_BITS_EQ(py_round(35.0, -1), 40.0);
    KC_CHECK_BITS_EQ(py_round(std::nextafter(25.0, 0.0), -1), 20.0);
    KC_CHECK_BITS_EQ(py_round(std::nextafter(25.0, 100.0), -1), 30.0);
    KC_CHECK_BITS_EQ(py_round(-1.5, 0), -2.0);
    KC_CHECK_BITS_EQ(py_round(-0.4, 0), -0.0);
    KC_CHECK_BITS_EQ(py_round(-4.0, -1), -0.0);
    // inf and nan are returned as they are, a huge ndigits returns x, a very negative one the zero of x's sign
    KC_CHECK_BITS_EQ(py_round(INFINITY, 2), INFINITY);
    KC_CHECK_BITS_EQ(py_round(-INFINITY, -400), -INFINITY);
    CHECK(std::isnan(py_round(NAN, 2)));
    KC_CHECK_BITS_EQ(py_round(-1e300, -400), -0.0);
    KC_CHECK_BITS_EQ(py_round(-1e300, 1000), -1e300);
    // 1.5e308 rounds to 2e308 at -308: OverflowError
    bool thrown = false;
    try { py_round(1.5e308, -308); }
    catch (const PyError& e) {
        thrown = e.kind() == PyError::Kind::Overflow && std::string(e.what()) == "rounded value too large to represent";
    }
    CHECK(thrown);
}

KC_TEST(pynum_round_vectors) { CHECK(run_vector_file("num/py_round.jsonl") >= 3000); }
