// SPDX-License-Identifier: GPL-3.0-only
// Vendored libm entry points (contract section 3.1). The implementation of kc_fma and the *_sse2 functions is musl v1.2.6
// (host/third_party/klipper_libm, MIT) renamed to kc_musl_*, so the node's own libm is never called; the *_fma functions are the
// same algorithms with kc_fma at the instruction sites of glibc's FMA variants (src/kc/pynum/libm_fma.c, task P1.3).
#pragma once
#ifdef __cplusplus
extern "C" {
#endif

// correctly rounded x*y+z, round-to-nearest-even
double kc_fma(double x, double y, double z);
// the musl pow/exp/log algorithm without any fused operation; equal to glibc 2.39's SSE2 variants bit for bit
double kc_pow_sse2(double x, double y);
double kc_exp_sse2(double x);
double kc_log_sse2(double x);
// the same algorithm with kc_fma at the glibc FMA-variant sites; equal to glibc 2.39's FMA variants (P1.3 defines these three)
double kc_pow_fma(double x, double y);
double kc_exp_fma(double x);
double kc_log_fma(double x);
// plan 3 (contract 4.15, D34; the num track defines them): tan and acos, each an SSE2 twin and an FMA twin. The FMA twins are never built with -mfma:
// the fused sites are kc_fma calls (the plan 1 method of libm_fma.c)
double kc_tan_sse2(double x);
double kc_acos_sse2(double x);
double kc_tan_fma(double x);
double kc_acos_fma(double x);

#ifdef __cplusplus
}
#endif
