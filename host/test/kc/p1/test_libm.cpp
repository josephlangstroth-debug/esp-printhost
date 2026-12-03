// SPDX-License-Identifier: GPL-3.0-only
// Task P1.2: the vendored musl libm (kc_fma and the SSE2 variants of pow, exp, log), unit prefix libm_.
#include "p1util.h"
#include <cmath>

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
