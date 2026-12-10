/* SPDX-License-Identifier: GPL-3.0-only
 * The four tan and acos entry points of kc_libm.h (contract 4.15, D34; task NU.8). The SSE2 twins are glibc 2.39's __tan (s_tan.c) and
 * __ieee754_acos (e_asin.c), vendored under host/third_party/klipper_libm/glibc and compiled without any fused operation, their symbols
 * renamed to kc_glibc_<name> (kc_glibc_compat.h and host/cmake/kc/p4_num.cmake). glibc's public acos only adds errno for |x| > 1 to
 * __ieee754_acos, so the value is the same. The FMA twins are tasks NU.10 and NU.11; until then they stop the process loudly.
 */
#ifdef __FP_FAST_FMA
#error "ph_kc_libm must be built with -U__FP_FAST_FMA: the kc_*_sse2 functions are the non-fused algorithm"
#endif

#include <ph/kc/kc_libm.h>
#include <stdio.h>
#include <stdlib.h>

double kc_glibc___tan(double x);
double kc_glibc___ieee754_acos(double x);

static void kc_trig_not_built(const char* name, const char* task) {
    fprintf(stderr, "%s: not built (task %s)\n", name, task);
    abort();
}

double kc_tan_sse2(double x) { return kc_glibc___tan(x); }
double kc_acos_sse2(double x) { return kc_glibc___ieee754_acos(x); }
double kc_tan_fma(double x) { (void) x; kc_trig_not_built("kc_tan_fma", "NU.10 or NU.11"); return 0.0; }
double kc_acos_fma(double x) { (void) x; kc_trig_not_built("kc_acos_fma", "NU.10 or NU.11"); return 0.0; }
