// SPDX-License-Identifier: GPL-3.0-only
#include "tests.h"

#include "ph/gcode_rt/py_num.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <fstream>
#include <string>

using ph::gc::py_float;
using ph::gc::py_float_repr;
using ph::gc::py_int;

namespace gcrt {

static nlohmann::json load_vectors(const char* name) {
    std::string path = std::string(vector_dir()) + "/" + name;
    std::ifstream f(path);
    if (!f) {
        printf("cannot open %s\n", path.c_str());
        CHECK(false);
        return nlohmann::json::object();
    }
    return nlohmann::json::parse(f);
}

void test_py_num_vectors() {
    auto j = load_vectors("py_num.json");
    CHECK(j["int"].size() > 2000);
    CHECK(j["float"].size() > 2000);
    for (const auto& v : j["int"]) {
        std::string text = v[0];
        int64_t out = 0;
        bool ok = py_int(text, out);
        if (v[1].is_null()) {
            if (ok) printf("int %s accepted, Python raises\n", v[0].dump().c_str());
            CHECK(!ok);
        } else {
            bool same = ok && std::to_string(out) == v[1].get<std::string>();
            if (!same) printf("int %s: expected %s\n", v[0].dump().c_str(), v[1].dump().c_str());
            CHECK(same);
        }
    }
    for (const auto& v : j["float"]) {
        std::string text = v[0];
        double out = 0;
        bool ok = py_float(text, out);
        if (v[1].is_null()) {
            if (ok) printf("float %s accepted, Python raises\n", v[0].dump().c_str());
            CHECK(!ok);
        } else {
            bool same = ok && py_float_repr(out) == v[1].get<std::string>();
            if (!same) printf("float %s: expected %s\n", v[0].dump().c_str(), v[1].dump().c_str());
            CHECK(same);
        }
    }
}

void test_py_float_repr_cases() {
    CHECK(py_float_repr(0.1 + 0.2) == "0.30000000000000004");
    CHECK(py_float_repr(1e16) == "1e+16");
    CHECK(py_float_repr(1e-05) == "1e-05");
    CHECK(py_float_repr(-0.0) == "-0.0");
    CHECK(py_float_repr(100.0) == "100.0");
    CHECK(py_float_repr(1e22) == "1e+22");
    CHECK(py_float_repr(5e-324) == "5e-324");
    CHECK(py_float_repr(1.7976931348623157e308) == "1.7976931348623157e+308");
    CHECK(py_float_repr(1.2345678901234568e17) == "1.2345678901234568e+17");
    CHECK(py_float_repr(INFINITY) == "inf");
    CHECK(py_float_repr(-INFINITY) == "-inf");
    CHECK(py_float_repr(NAN) == "nan");
}

void test_py_num_documented_deviations() {
    int64_t v = 0;
    // Python: int('١٢') == 12 (any Unicode decimal digit); here ASCII digits only
    CHECK(!py_int("\xd9\xa1\xd9\xa2", v));
    // Python strips Unicode whitespace: int('5\xa0') == 5, float('5\xa0') == 5.0; here ASCII only
    double d = 0;
    CHECK(!py_int("5\xc2\xa0", v));
    CHECK(!py_float("5\xc2\xa0", d));
    CHECK(!py_int("\xc2\x85" "5", v));
    // Python: an arbitrary-precision int; here int64 only
    CHECK(!py_int("9223372036854775808", v));
    CHECK(py_int("9223372036854775807", v) && v == INT64_MAX);
    CHECK(py_int("-9223372036854775808", v) && v == INT64_MIN);
}

}  // namespace gcrt
