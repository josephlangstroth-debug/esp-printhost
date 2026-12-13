/* SPDX-License-Identifier: GPL-3.0-only
 * The four kc_* entry points of ph_kc_libm as wrappers over the renamed musl functions (-Dpow=kc_musl_pow and so on, host/cmake/kc/p1.cmake).
 * The musl algorithms select their code by compiler macros: a fused-multiply-add compiler (aarch64 predefines __FP_FAST_FMA) would take
 * the fma branches, so the build undefines the macro and this file refuses to compile if it is still defined.
 */
#ifdef __FP_FAST_FMA
#error "ph_kc_libm must be built with -U__FP_FAST_FMA: the kc_*_sse2 functions are the non-fused algorithm"
#endif
#ifdef __FP_FAST_FMAF
#error "ph_kc_libm must be built with -U__FP_FAST_FMAF"
#endif

#include <ph/kc/kc_libm.h>

double kc_musl_fma(double x, double y, double z);
double kc_musl_pow(double x, double y);
double kc_musl_exp(double x);
double kc_musl_log(double x);

double kc_fma(double x, double y, double z) { return kc_musl_fma(x, y, z); }
double kc_pow_sse2(double x, double y) { return kc_musl_pow(x, y); }
double kc_exp_sse2(double x) { return kc_musl_exp(x); }
double kc_log_sse2(double x) { return kc_musl_log(x); }
