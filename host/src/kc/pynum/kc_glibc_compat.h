/* SPDX-License-Identifier: GPL-3.0-only
 * Force-included (-include, per file: host/cmake/kc/p4_num.cmake) into every vendored glibc 2.39 source of ph_kc_libm (task NU.8, contract
 * 3.6 and Changes 122). It replaces the glibc-internal headers that those sources include: each one is a forwarding stub in glibc_stubs/
 * that includes this file, because a forced -include cannot satisfy an "#include <math_private.h>" line (the file must exist).
 * The target force-includes kc_musl_compat.h first (host/cmake/kc/p1.cmake), so <stdint.h>, <float.h>, <math.h> and <endian.h> are in.
 */
#pragma once
#include <errno.h>
#include <float.h>
#include <math.h>

/* kc_musl_compat.h renames these six for the musl sources; glibc's s_tan.c defines __tan with glibc's own prototype. */
#undef __sin
#undef __cos
#undef __tan
#undef __sinl
#undef __cosl
#undef __tanl
/* The one rename that cannot be a -D of p4_num.cmake: kc_musl_compat.h, force-included after the command-line -D, would redefine it (and
 * warn in every musl source). The other symbols the vendored objects define are renamed by -D in p4_num.cmake. */
#define __tan kc_glibc___tan

/* glibc's include/endian.h (the "endian.h" of the dbl-64 sources resolves to the system <endian.h>, which lacks these) */
#if __FLOAT_WORD_ORDER__ == __ORDER_BIG_ENDIAN__
# define BIG_ENDI 1
# undef LITTLE_ENDI
# define HIGH_HALF 0
# define LOW_HALF 1
#elif __FLOAT_WORD_ORDER__ == __ORDER_LITTLE_ENDIAN__
# undef BIG_ENDI
# define LITTLE_ENDI 1
# define HIGH_HALF 1
# define LOW_HALF 0
#else
# error "kc_glibc_compat.h: unknown word order of a double"
#endif

/* libm-alias-double.h, libm-alias-finite.h: the public aliases (tan, __acos_finite and so on) are not made; libm_trig_glue.c defines the
 * kc_ entry points instead */
#define libm_alias_double(from, to)
#define libm_alias_finite(from, to)
#define libc_hidden_def(name)
#define attribute_hidden
#ifndef __glibc_likely
# define __glibc_likely(cond) __builtin_expect((cond), 1)
#endif
#ifndef __glibc_unlikely
# define __glibc_unlikely(cond) __builtin_expect((cond), 0)
#endif

/* errno.h of glibc's include/ */
#define __set_errno(val) (errno = (val))

/* math_private.h: evaluation helpers. math_force_eval keeps an expression for its exception flags only; math_narrow_eval is the identity
 * where double is evaluated in double (SSE2, aarch64: FLT_EVAL_METHOD 0) */
#define math_force_eval(x) do { __typeof__(x) kc_glibc_force_ = (x); __asm__ __volatile__("" : : "m"(kc_glibc_force_)); } while (0)
#define math_narrow_eval(x) (x)

/* math-underflow.h: these raise the underflow flag for a tiny argument and never change the value; flags are not observed here */
#define math_check_force_underflow(x) ((void) 0)
#define math_check_force_underflow_nonneg(x) ((void) 0)

/* fenv_private.h: round to nearest is assumed (it is the only mode of the kc process), so the save-and-restore scopes are empty statements */
#define SET_RESTORE_ROUND(mode) do { } while (0)
#define SET_RESTORE_ROUND_53BIT(mode) do { } while (0)
