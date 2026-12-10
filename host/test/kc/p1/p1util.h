// SPDX-License-Identifier: GPL-3.0-only
// Helpers shared by the unit tests of track P1: hex-float input, bit patterns, and the vector-file runner (contract 4.7).
//
// run_vector_file(relpath [, variant]) reads kct::vector_dir() + "/" + relpath as JSON lines (the V1 format of contract 4.7), looks the line's
// "fn" up in vec_call() below, and compares the result with the line: a float "out" by bit pattern (any NaN equals any NaN: the sign of a
// NaN is not part of the contract and CPython's float.hex() prints none), an integer "out" by value, an error line by "err" kind and by "msg"
// (not for a line with "host":true). A mismatch is a failure that names file and line. The return value is the number of lines checked.
// With a variant argument only the lines whose "variant" field equals it are checked and counted (the libm_* files hold both variants).
//
// The dispatch table has no registration call: a task that adds vector files adds the names of its functions to vec_call() in this file
// (P1.4: the py_* functions of its files, in py_call; P1.5: py_sum with the line's "mode" field and py_round). The libm_* entries read the line's
// "variant" field, so the fma variant needs no further entry.
#pragma once
#include "../kctest.h"
#include "../kctest_json.h"
#include <ph/kc/kc_libm.h>
#include <ph/kc/pynum.h>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

// kc_*_fma are defined by libm_fma.c (task P1.3). A weak reference lets this header compile and link before that file exists, and a line of
// variant "fma" then fails by name. A static archive member is pulled in by a strong reference only, so a test that checks the fma variant
// must also call one of the functions directly (libm_fma_discriminators does).
extern "C" {
double kc_pow_fma(double, double) __attribute__((weak));
double kc_exp_fma(double) __attribute__((weak));
double kc_log_fma(double) __attribute__((weak));
}

inline double hx(const std::string& s) { return std::strtod(s.c_str(), nullptr); }   // hex float ("0x1.8p+1"), "inf", "-inf", "nan"
inline uint64_t bits(double d) { return kct::bits_of(d); }

namespace p1 {

// one computed result: a float, an integer or an error (kind and message as CPython prints them)
struct VecResult {
    enum Kind { Float, Int, Error } kind = Float;
    double f = 0;
    int64_t i = 0;
    std::string err, msg;
    static VecResult of(double v) { VecResult r; r.f = v; return r; }
    static VecResult of_int(int64_t v) { VecResult r; r.kind = Int; r.i = v; return r; }
    static VecResult error(const std::string& e, const std::string& m) { VecResult r; r.kind = Error; r.err = e; r.msg = m; return r; }
};

inline double libm_variant_call(const nlohmann::json& line, double (*sse2)(double), double (*fma)(double)) {
    double (*fn)(double) = line.at("variant").get<std::string>() == "fma" ? fma : sse2;
    if (!fn) throw std::runtime_error("the kc_*_fma functions are not linked into this executable");
    return fn(hx(line.at("in").at(0).get<std::string>()));
}

inline const char* py_error_kind(ph::kc::pynum::PyError::Kind k) {
    using K = ph::kc::pynum::PyError::Kind;
    switch (k) {
        case K::ZeroDivision: return "ZeroDivision";
        case K::Overflow: return "Overflow";
        case K::Value: return "Value";
        case K::Unsupported: return "Unsupported";
    }
    return "?";
}

// the py_* functions of ph::kc::pynum (P1.4); a PyError becomes an error result of its kind and message
inline VecResult py_call(const std::string& fn, const nlohmann::json& line) {
    namespace pn = ph::kc::pynum;
    const nlohmann::json& in = line.at("in");
    auto d = [&](size_t i) { return hx(in.at(i).get<std::string>()); };
    auto n = [&](size_t i) { return in.at(i).get<int64_t>(); };
    try {
        if (fn == "py_pow") return VecResult::of(pn::py_pow(d(0), d(1)));
        if (fn == "py_pow2") return VecResult::of(pn::py_pow2(d(0)));
        if (fn == "py_math_pow") return VecResult::of(pn::py_math_pow(d(0), d(1)));
        if (fn == "py_exp") return VecResult::of(pn::py_exp(d(0)));
        if (fn == "py_log") return VecResult::of(pn::py_log(d(0)));
        if (fn == "py_sqrt") return VecResult::of(pn::py_sqrt(d(0)));
        if (fn == "py_degrees") return VecResult::of(pn::py_degrees(d(0)));
        if (fn == "py_radians") return VecResult::of(pn::py_radians(d(0)));
        if (fn == "py_tan") return VecResult::of(pn::py_tan(d(0)));     // plan 3 NU.12
        if (fn == "py_acos") return VecResult::of(pn::py_acos(d(0)));
        if (fn == "py_isclose") return VecResult::of_int(pn::py_isclose(d(0), d(1), d(2), d(3)) ? 1 : 0);
        if (fn == "py_div") return VecResult::of(pn::py_div(d(0), d(1)));
        if (fn == "py_floordiv") return VecResult::of(pn::py_floordiv(d(0), d(1)));
        if (fn == "py_mod") return VecResult::of(pn::py_mod(d(0), d(1)));
        if (fn == "py_min") return VecResult::of(pn::py_min(d(0), d(1)));
        if (fn == "py_max") return VecResult::of(pn::py_max(d(0), d(1)));
        if (fn == "py_int") return VecResult::of_int(pn::py_int(d(0)));
        if (fn == "py_floordiv_i") return VecResult::of_int(pn::py_floordiv_i(n(0), n(1)));
        if (fn == "py_mod_i") return VecResult::of_int(pn::py_mod_i(n(0), n(1)));
        if (fn == "py_round") return VecResult::of(pn::py_round(d(0), static_cast<int>(n(1))));
        if (fn == "py_sum") {   // in[0] is the list; the line's "mode" selects the summation (every line of py_sum.jsonl has one)
            const std::string mode = line.at("mode").get<std::string>();
            if (mode != "neumaier312" && mode != "naive311") throw std::runtime_error("py_sum: unknown mode '" + mode + "'");
            std::vector<double> v;
            for (const auto& e : in.at(0)) v.push_back(hx(e.get<std::string>()));
            return VecResult::of(pn::py_sum(v.data(), v.size(), mode == "naive311" ? pn::SumMode::Naive311 : pn::SumMode::Neumaier312));
        }
    } catch (const pn::PyError& e) {
        return VecResult::error(py_error_kind(e.kind()), e.what());
    }
    throw std::runtime_error("no entry for fn '" + fn + "' in the dispatch table of p1util.h");
}

// The dispatch table, keyed by the "fn" field. Throws std::runtime_error for an unknown fn.
inline VecResult vec_call(const std::string& fn, const nlohmann::json& line) {
    if (fn.compare(0, 3, "py_") == 0) return py_call(fn, line);
    if (fn == "libm_pow") {
        double x = hx(line.at("in").at(0).get<std::string>()), y = hx(line.at("in").at(1).get<std::string>());
        double (*f)(double, double) = line.at("variant").get<std::string>() == "fma" ? kc_pow_fma : kc_pow_sse2;
        if (!f) throw std::runtime_error("the kc_*_fma functions are not linked into this executable");
        return VecResult::of(f(x, y));
    }
    if (fn == "libm_exp") return VecResult::of(libm_variant_call(line, kc_exp_sse2, kc_exp_fma));
    if (fn == "libm_log") return VecResult::of(libm_variant_call(line, kc_log_sse2, kc_log_fma));
    if (fn == "libm_tan") return VecResult::of(libm_variant_call(line, kc_tan_sse2, kc_tan_fma));     // plan 3 NU.8 (the fma twins: NU.10, NU.11)
    if (fn == "libm_acos") return VecResult::of(libm_variant_call(line, kc_acos_sse2, kc_acos_fma));
    throw std::runtime_error("no entry for fn '" + fn + "' in the dispatch table of p1util.h");
}

inline void vec_fail(const std::string& path, size_t lineno, const std::string& why) {
    g_fail++;
    printf("FAIL %s:%zu  %s\n", path.c_str(), lineno, why.c_str());
}

}  // namespace p1

// The fma and sse2 outputs of each input of a libm_* vector file (plan 3 NU.10; contract Changes 123), keyed by the dump of the line's "in"
// field. False when the file is missing (the caller skips); a pair whose fma or sse2 is empty lacks that line.
struct VariantPair { nlohmann::json in; std::string fma, sse2; };

inline bool group_variants(const std::string& relpath, std::map<std::string, VariantPair>& out) {
    std::ifstream in(kct::vector_dir() + "/" + relpath);
    if (!in) return false;
    std::string text;
    while (std::getline(in, text)) {
        if (text.empty() || text[0] == '#') continue;
        nlohmann::json line = nlohmann::json::parse(text);
        VariantPair& p = out[line.at("in").dump()];
        p.in = line.at("in");
        (line.at("variant").get<std::string>() == "fma" ? p.fma : p.sse2) = line.at("out").get<std::string>();
    }
    return true;
}

inline size_t run_vector_file(const std::string& relpath, const std::string& variant = "") {
    const std::string path = kct::vector_dir() + "/" + relpath;
    std::ifstream in(path);
    if (!in) kct::skip_now(("missing data file: " + path).c_str());
    size_t checked = 0, lineno = 0;
    std::string text;
    while (std::getline(in, text)) {
        lineno++;
        if (!text.empty() && text.back() == '\r') text.pop_back();
        size_t first = text.find_first_not_of(" \t");
        if (first == std::string::npos || text[first] == '#') continue;
        nlohmann::json line = nlohmann::json::parse(text);
        if (!variant.empty() && line.value("variant", std::string()) != variant) continue;
        checked++;
        try {
            p1::VecResult r = p1::vec_call(line.at("fn").get<std::string>(), line);
            if (line.contains("err")) {
                const std::string want = line["err"].get<std::string>();
                if (r.kind != p1::VecResult::Error) p1::vec_fail(path, lineno, "expected error " + want + " but got a value");
                else if (r.err != want) p1::vec_fail(path, lineno, "error kind " + r.err + " != " + want);
                else if (!line.value("host", false) && r.msg != line.value("msg", std::string())) p1::vec_fail(path, lineno, "error message \"" + r.msg + "\" != \"" + line.value("msg", std::string()) + "\"");
                else g_pass++;
            } else if (r.kind == p1::VecResult::Error) {
                p1::vec_fail(path, lineno, "unexpected error " + r.err + ": " + r.msg);
            } else if (line.at("out").is_number_integer()) {
                int64_t want = line["out"].get<int64_t>();
                if (r.kind == p1::VecResult::Int && r.i == want) g_pass++;
                else p1::vec_fail(path, lineno, "integer result != " + std::to_string(want));
            } else {
                double want = hx(line["out"].get<std::string>());
                if (r.kind == p1::VecResult::Float && (bits(r.f) == bits(want) || (std::isnan(r.f) && std::isnan(want)))) g_pass++;
                else p1::vec_fail(path, lineno, "got " + kct::show_bits(r.f) + " want " + kct::show_bits(want) + " for " + text);
            }
        } catch (const std::exception& e) {
            p1::vec_fail(path, lineno, std::string("exception: ") + e.what());
        }
    }
    return checked;
}
