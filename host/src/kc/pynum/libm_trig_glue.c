/* SPDX-License-Identifier: GPL-3.0-only
 * The four tan and acos entry points of kc_libm.h (contract 4.15, D34; tasks NU.8, NU.10, NU.11). The SSE2 twins are glibc 2.39's __tan
 * (s_tan.c) and __ieee754_acos (e_asin.c), vendored under host/third_party/klipper_libm/glibc and compiled without any fused operation, their
 * symbols renamed to kc_glibc_<name> (kc_glibc_compat.h and host/cmake/kc/p4_num.cmake). glibc's public acos only adds errno for |x| > 1 to
 * __ieee754_acos, so the value is the same (for |x| > 1 and nan both return the NaN of the source). The FMA twins are glibc's __tan_fma and
 * __ieee754_acos_fma written with kc_fma at their fused sites (host/third_party/klipper_libm/glibc_fma/s_tan_fma.c, NU.10, and
 * e_asin_fma.c, NU.11).
 */
#ifdef __FP_FAST_FMA
#error "ph_kc_libm must be built with -U__FP_FAST_FMA: the kc_*_sse2 functions are the non-fused algorithm"
#endif

#include <ph/kc/kc_libm.h>

double kc_glibc___tan(double x);
double kc_glibc___tan_fma(double x);
double kc_glibc___ieee754_acos(double x);
double kc_glibc___ieee754_acos_fma(double x);

double kc_tan_sse2(double x) { return kc_glibc___tan(x); }
double kc_acos_sse2(double x) { return kc_glibc___ieee754_acos(x); }
double kc_tan_fma(double x) { return kc_glibc___tan_fma(x); }
double kc_acos_fma(double x) { return kc_glibc___ieee754_acos_fma(x); }
