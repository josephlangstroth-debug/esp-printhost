// SPDX-License-Identifier: GPL-3.0-only
// Task P1.2: the vendored musl libm (kc_fma and the SSE2 variants of pow, exp, log), unit prefix libm_. Plan 3 NU.8, NU.10: glibc tan and acos.
#include "p1util.h"
#include <cmath>
#include <fstream>
#include <map>

extern "C" {
#include <ph/kc/kc_libm.h>
}

KC_TEST(libm_fma_exact_cases) {
    KC_CHECK_BITS_EQ(kc_fma(1.0 + 0x1p-27, 1.0 - 0x1p-27, -1.0), -0x1p-54);            // unfused gives 0.0
    KC_CHECK_EQ(bits(kc_fma(0x1p-1022, 0.5, 0x1p-1074)), 0x0008000000000001ull);
    CHECK(std::isnan(kc_fma(INFINITY, 0.0, 1.0)));  KC_CHECK_BITS_EQ(kc_fma(-0.0, 1.0, -0.0), -0.0);
}

KC_TEST(libm_sse2_specials) {   // pow, exp, log of the musl algorithm
    KC_CHECK_BITS_EQ(kc_pow_sse2(1.0, NAN), 1.0); KC_CHECK_BITS_EQ(kc_pow_sse2(NAN, 0.0), 1.0);
    KC_CHECK_BITS_EQ(kc_pow_sse2(0.0, -1.0), INFINITY); KC_CHECK_BITS_EQ(kc_pow_sse2(-0.0, -3.0), -INFINITY);
    CHECK(std::isnan(kc_pow_sse2(-8.0, 1.0/3.0))); KC_CHECK_BITS_EQ(kc_exp_sse2(-INFINITY), 0.0);
    KC_CHECK_BITS_EQ(kc_exp_sse2(710.0), INFINITY); KC_CHECK_BITS_EQ(kc_log_sse2(0.0), -INFINITY);
    KC_CHECK_BITS_EQ(kc_log_sse2(1.0), 0.0); CHECK(std::isnan(kc_log_sse2(-1.0)));
}

// every line of vectors/num/libm_{pow,exp,log}.jsonl with "variant":"sse2" (made by glibc 2.39 with the FMA and AVX2 variants disabled)
KC_TEST(libm_sse2_vectors) {
    static const char* const files[] = {"num/libm_pow.jsonl", "num/libm_exp.jsonl", "num/libm_log.jsonl"};
    for (const char* f : files) {
        size_t n = run_vector_file(f, "sse2");
        printf("libm_sse2_vectors %s: %zu lines checked\n", f, n);
        CHECK(n >= 500);
    }
}

// Task P1.3: the FMA variants. Every "variant":"fma" line (made by glibc 2.39's default selection on a CPU with FMA).
KC_TEST(libm_fma_vectors) {
    static const char* const files[] = {"num/libm_pow.jsonl", "num/libm_exp.jsonl", "num/libm_log.jsonl"};
    for (const char* f : files) {
        size_t n = run_vector_file(f, "fma");
        printf("libm_fma_vectors %s: %zu lines checked\n", f, n);
        CHECK(n >= 500);
    }
}

// The inputs on which glibc's FMA and SSE2 variants give different results: kc_*_fma must reproduce the first and not the second, so a
// kc_*_fma that is secretly the SSE2 algorithm cannot pass. p1util.h declares kc_pow_fma, kc_exp_fma and kc_log_fma weak (P1.2 linked before
// libm_fma.c existed), and a weak reference does not pull an archive member into the executable: p1.cmake forces the three symbols in with
// --undefined, and a missing definition is a failed test here, not a null call. kc_tan_fma and kc_acos_fma (kc_libm.h) are strong references.
static double fma_call(const std::string& fn, const nlohmann::json& in) {
    double x = hx(in.at(0).get<std::string>());
    if (fn == "libm_tan") return kc_tan_fma(x);     // plan 3 NU.10
    if (fn == "libm_acos") return kc_acos_fma(x);   // plan 3 NU.11
    if (!kc_pow_fma || !kc_exp_fma || !kc_log_fma) throw std::runtime_error("the kc_*_fma functions are not linked into this executable");
    if (fn == "libm_pow") return kc_pow_fma(x, hx(in.at(1).get<std::string>()));
    if (fn == "libm_exp") return kc_exp_fma(x);
    return kc_log_fma(x);
}

// one vector file per Spec: its fn, and the least number of inputs on which glibc's two variants must differ
struct Spec { const char* file; const char* fn; size_t need; };

static void discriminate(const Spec* specs, size_t n) {
    for (size_t k = 0; k < n; k++) {
        const Spec& s = specs[k];
        std::map<std::string, VariantPair> by_input;
        if (!group_variants(s.file, by_input)) KC_SKIP(("missing data file: " + kct::vector_dir() + "/" + s.file).c_str());
        size_t differing = 0;
        for (const auto& kv : by_input) {
            const VariantPair& p = kv.second;
            if (p.fma.empty() || p.sse2.empty()) { CHECK(!"every input has an fma and an sse2 line"); continue; }
            double want = hx(p.fma), other = hx(p.sse2);
            if (bits(want) == bits(other) || (std::isnan(want) && std::isnan(other))) continue;
            differing++;
            double got = fma_call(s.fn, p.in);
            if (bits(got) != bits(want) && !(std::isnan(got) && std::isnan(want)))
                { g_fail++; printf("FAIL %s %s: got %s want %s\n", s.fn, kv.first.c_str(), kct::show_bits(got).c_str(), kct::show_bits(want).c_str()); }
            else if (bits(got) == bits(other))
                { g_fail++; printf("FAIL %s %s: result equals the sse2 output\n", s.fn, kv.first.c_str()); }
            else g_pass++;
        }
        printf("fma discriminators %s: %zu inputs on which fma and sse2 differ\n", s.file, differing);
        CHECK(differing >= s.need);
    }
}

KC_TEST(libm_fma_discriminators) {
    if (!kc_pow_fma || !kc_exp_fma || !kc_log_fma) { CHECK(!"the kc_*_fma functions are linked into this executable"); return; }
    static const Spec specs[] = {{"num/libm_pow.jsonl", "libm_pow", 300}, {"num/libm_exp.jsonl", "libm_exp", 300}, {"num/libm_log.jsonl", "libm_log", 40}};
    discriminate(specs, 3);
}


// Task NU.8 (plan 3): glibc 2.39's tan and acos, the SSE2 variants (host/third_party/klipper_libm/glibc, compiled without any fused operation)
KC_TEST(pynum_trig_glibc_sse2_specials) {   // glibc 2.39: tan(+-0) = +-0, nan for inf and nan, acos(1) = 0, acos(-1) = pi, nan outside [-1, 1]
    KC_CHECK_BITS_EQ(kc_tan_sse2(0.0), 0.0);  KC_CHECK_BITS_EQ(kc_tan_sse2(-0.0), -0.0);  CHECK(std::isnan(kc_tan_sse2(INFINITY)));  CHECK(std::isnan(kc_tan_sse2(NAN)));
    KC_CHECK_BITS_EQ(kc_acos_sse2(1.0), 0.0);  KC_CHECK_BITS_EQ(kc_acos_sse2(-1.0), 0x1.921fb54442d18p+1);
    CHECK(std::isnan(kc_acos_sse2(1.0000000000000002)));  CHECK(std::isnan(kc_acos_sse2(-INFINITY)));  CHECK(std::isnan(kc_acos_sse2(NAN)));
}

// every line of vectors/num/libm_{tan,acos}.jsonl with "variant":"sse2" (made by glibc 2.39 with the FMA and AVX2 variants disabled, NU.7)
KC_TEST(pynum_trig_glibc_sse2_vectors) {
    for (const char* f : {"num/libm_tan.jsonl", "num/libm_acos.jsonl"}) { const size_t n = run_vector_file(f, "sse2"); printf("pynum_trig_glibc_sse2_vectors %s: %zu lines\n", f, n); CHECK(n >= 1500); }
}

// Tasks NU.10 and NU.11 (plan 3): glibc 2.39's FMA variants of tan and acos (host/third_party/klipper_libm/glibc_fma: the sources with their
// fused sites written as kc_fma calls, never -mfma). Every "variant":"fma" line, then the inputs on which glibc's two variants differ (need =
// SCAN_MIN of NU.7).
KC_TEST(pynum_trig_glibc_fma_vectors) {
    for (const char* f : {"num/libm_tan.jsonl", "num/libm_acos.jsonl"}) { const size_t n = run_vector_file(f, "fma"); printf("pynum_trig_glibc_fma_vectors %s: %zu lines\n", f, n); CHECK(n >= 1500); }
}
KC_TEST(pynum_trig_glibc_fma_discriminators) {
    static const Spec s[] = {{"num/libm_tan.jsonl", "libm_tan", 40}, {"num/libm_acos.jsonl", "libm_acos", 40}};
    discriminate(s, 2);
}
