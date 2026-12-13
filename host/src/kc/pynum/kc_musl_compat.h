/* SPDX-License-Identifier: GPL-3.0-only
 * Force-included (-include) into every source of ph_kc_libm: the shim for musl's internal headers (contract open question Q4).
 * musl's own build gets these things from its private headers (src/include/features.h, the per-architecture atomic_arch.h) and
 * compiles against its own <math.h>; this library compiles against the host's, which is why the renames below come after the includes.
 */
#include <stdint.h>
#include <float.h>
#include <math.h>
#include <endian.h>

/* musl's src/include/features.h: the visibility marker of its internal declarations (libm.h, *_data.h) */
#define hidden __attribute__((__visibility__("hidden")))

/* The renames, after the host headers above (their include guards then skip the includes of the musl sources): -D on the command line
 * would also rewrite the host's own declarations of pow, exp, log and fma, which glibc's <math.h> pastes together from these names.
 * libm.h declares the internal __sin, __cos, __tan and their long double forms with other prototypes than glibc's aliases of that name. */
#define pow kc_musl_pow
#define exp kc_musl_exp
#define log kc_musl_log
#define fma kc_musl_fma
#define __sin kc_musl___sin
#define __cos kc_musl___cos
#define __tan kc_musl___tan
#define __sinl kc_musl___sinl
#define __cosl kc_musl___cosl
#define __tanl kc_musl___tanl

/* fma.c includes "atomic.h" only for a_clz_64. atomic.h is vendored so the include resolves, but it would pull in atomic_arch.h of one
 * CPU: claim its include guard first (its body is then skipped) and define the one function; fma.c calls it with a nonzero argument
 * only, where __builtin_clzll equals every architecture's. */
#define _ATOMIC_H
static inline int a_clz_64(uint64_t x) { return __builtin_clzll(x); }
