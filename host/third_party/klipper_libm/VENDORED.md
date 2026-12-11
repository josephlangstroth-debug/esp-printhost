# klipper_libm: vendored musl libm (pow, exp, log, fma) and glibc 2.39 tan and acos

Source: musl libc, tag `v1.2.6`, `https://git.musl-libc.org/git/musl`, a shallow clone (`--depth 1`) made on the jogelab head node on
2026-12-02 with the owner's approval. The pin check `git rev-parse HEAD` printed `9fa28ece75d8a2191de7c5bb53bed224c5947417`, equal to the
commit that `git ls-remote --tags` gave for `refs/tags/v1.2.6` (a lightweight tag). The algorithms of `pow`, `exp` and `log` are ARM
Optimized Routines code (Copyright (c) 2018, Arm Limited, SPDX-License-Identifier: MIT, kept in the file headers).

`MANIFEST.sha256` holds the sha256 of every file of this directory except itself and `VENDORED.md`, 35 lines (`sha256sum -c
MANIFEST.sha256` in this directory checks them): the 19 musl files below, `COPYING.LIB` and the 12 files below `glibc/` (section "glibc
2.39 files"), and the 3 files below `glibc_fma/` (section "glibc 2.39 FMA twins"). Of the 19 musl lines, 18 equal `sha256sum` of the same
files in the clone. The `COPYRIGHT` line does not: plan 3 task NU.8 appended two lines to `COPYRIGHT` (see Patches), so its line holds
the hash of the file as it is here, and the clone's `COPYRIGHT` hashes to
`b870108ec5e7790e9f9919064f1b9421d62d5f9b0e6c230c6adf7ea2da62e97b`, the line that plan 1 wrote.

## Licence

musl is distributed under the MIT licence (`COPYRIGHT`, the licence text of the musl source tree with the two lines of NU.8 appended, see
Patches; individual files keep their own notices). `fma.c`, `libm.h` and the other musl files carry no licence comment of their own and
are covered by the same licence. The files below `glibc/` and `glibc_fma/` are not musl's: they are LGPL-2.1-or-later (`COPYING.LIB`;
sections "glibc 2.39 files" and "glibc 2.39 FMA twins").

## What is vendored (19 files, paths as in the musl tree; all copied unchanged except `COPYRIGHT`, see Patches)

Found at execution time with the compiler, in noble (gcc, no `-I include`: musl's own headers need the generated `bits/alltypes.h`):
`gcc -std=c99 -MM -MG -I src/internal -I arch/x86_64 -I arch/generic src/math/pow.c src/math/exp.c src/math/log.c src/math/fma.c` listed

    pow.o: src/math/pow.c src/internal/libm.h arch/generic/fp_arch.h src/math/exp_data.h src/math/pow_data.h
    exp.o: src/math/exp.c src/internal/libm.h arch/generic/fp_arch.h src/math/exp_data.h
    log.o: src/math/log.c src/internal/libm.h arch/generic/fp_arch.h src/math/log_data.h
    fma.o: src/math/fma.c src/internal/atomic.h arch/x86_64/atomic_arch.h

- `src/math/{pow,exp,log,fma}.c`: the four functions.
- `src/math/{pow,exp,log}_data.c` and `{pow,exp,log}_data.h`: the lookup tables (the `.c` files are named by the headers, not by `-MM`).
- `src/math/__math_{oflow,uflow,xflow,divzero,invalid}.c`: the error-handling helpers the four files call (`__math_xflow` is called by
  `__math_oflow` and `__math_uflow`).
- `src/internal/libm.h`, `arch/generic/fp_arch.h` (an empty file in musl: only the generic one is used, on every CPU, so that no
  per-architecture `TOINT_INTRINSICS` or `fp_barrier` is selected), `src/internal/atomic.h` (see the compat header below).
- `COPYRIGHT` (musl's file with the two lines of NU.8 appended; see Patches).

Not vendored: `arch/*/atomic_arch.h` (`atomic.h` would include the one of the build's architecture; see below), every other
`src/math/*.c`, musl's `include/` (the build uses the host's `<math.h>`, `<stdint.h>`, `<float.h>`, `<endian.h>`).

## How it is built (host/cmake/kc/p1.cmake, target `ph_kc_libm`)

Flags: `-std=gnu99 -Wno-error -ffp-contract=off -U__FP_FAST_FMA -U__FP_FAST_FMAF -DTOINT_INTRINSICS=0` (contract 2.2: musl picks the fused
branches by `__FP_FAST_FMA`, which GCC predefines on aarch64; the `kc_*_sse2` functions are the non-fused algorithm on every CPU).
Renames, so that every symbol the archive defines starts with `kc_` and the node's libm is never called or clashed with:
`pow exp log fma` -> `kc_musl_pow` and so on (in `kc_musl_compat.h`), `__math_{oflow,uflow,xflow,divzero,invalid}`,
`__pow_log_data`, `__exp_data`, `__log_data` -> `kc_musl_<name>` (by `-D`). `src/kc/pynum/kc_libm_glue.c` defines the public names
`kc_fma`, `kc_pow_sse2`, `kc_exp_sse2`, `kc_log_sse2` as wrappers. The only symbol the archive takes from the node's libm is `scalbn`
(`fma.c`, last line; `fabs` is inlined); `nm -u libph_kc_libm.a` on x86-64 Alpine (musl), x86-64 glibc and aarch64 glibc shows no other
name that does not start with `kc_musl_`.

## The compat shim (open question Q4)

`host/src/kc/pynum/kc_musl_compat.h` is force-included into every source of the library and is **32 lines** (limit about 60), so the
fallback to ARM optimized-routines is not needed. It does four things: defines `hidden` (musl's `src/include/features.h`), renames
`pow exp log fma` and `__sin __cos __tan __sinl __cosl __tanl` after including the host's `<math.h>` (a `-D` rename would break glibc's
`<math.h>`, which pastes those names together, and glibc declares aliases `__sin`... that `libm.h` redeclares with other prototypes),
and defines `a_clz_64` with `__builtin_clzll` while claiming the include guard of `atomic.h`, whose body (and the per-architecture
`atomic_arch.h` it includes) is then skipped; `fma.c` calls `a_clz_64` with a nonzero argument only.

## Patches

None to the 18 source files: they are byte copies. `COPYRIGHT` is the one changed file: plan 3 task NU.8 (commit `e0b21fd`) appended an
empty line and one line naming the LGPL part of the directory, `The files under glibc/ are from the GNU C Library 2.39 and are licensed
under the GNU Lesser General Public License 2.1 or later (COPYING.LIB, VENDORED.md section "glibc 2.39 files").` (one line in the file).
Its first 193 lines are musl's file byte for byte: `head -n -2 COPYRIGHT | sha256sum` prints the clone's
`b870108ec5e7790e9f9919064f1b9421d62d5f9b0e6c230c6adf7ea2da62e97b`. The appended line names only `glibc/` because `glibc_fma/` came later
(NU.10, NU.11): the three `glibc_fma/` files are LGPL-2.1-or-later too (their headers and section "glibc 2.39 FMA twins" say so), and
musl's MIT licence covers the musl files only. `COPYRIGHT` and `MANIFEST.sha256` are keyed in `host/test/kc/refs.sha256` (a change makes
the gates' manifest check report them `STALE`), so this section records the gap and `COPYRIGHT` keeps its NU.8 text.

## glibc 2.39 files

Source: the GNU C Library 2.39 release tarball `glibc-2.39.tar.xz` (18520988 bytes, sha256
`f77bd47cf8170c57365ae7bf86696c118adb3b120d3259c64c502d3dc1e2d926`) and its signature `glibc-2.39.tar.xz.sig` (833 bytes, sha256
`2cce427ef7933c17379f5514e4f0ccf8dffae5bf8c72f0f7e0bf8b8401f34be5`), fetched from the GNU ftp site with the owner's approval on 2026-12-09
and extracted on the cluster at `GS` = `/shared/home/hpc/ratos-esp/kc/work/glibc-src/glibc-2.39` (plan 3 task NU.5, contract entry 146).
Task NU.8 copied the files below and `COPYING.LIB` from `GS` with `rsync`, paths as in the glibc tree below `glibc/`; the 13 lines of
`MANIFEST.sha256` for them (the 12 files and `COPYING.LIB`) equal `sha256sum` of the same files in `GS` (checked again on the cluster at
the plan 3 final review).

Licence: byte copies, LGPL-2.1-or-later (`COPYING.LIB`, the licence text of the glibc tree), the files keep their headers. `glibc_fma/`
(below) holds modified copies of three of them under the same licence; the rest of this directory, the musl files, stays MIT (above).

What is vendored (12 files and `COPYING.LIB`), found with
`gcc -MM -MG -std=gnu99 -I sysdeps/ieee754/dbl-64 -I sysdeps/ieee754 -I sysdeps/x86_64/fpu -I sysdeps/generic -I include -I . sysdeps/ieee754/dbl-64/s_tan.c sysdeps/ieee754/dbl-64/e_asin.c sysdeps/ieee754/dbl-64/branred.c`
in `GS` (the listed files that exist under `sysdeps/ieee754/dbl-64/`):

- `glibc/sysdeps/ieee754/dbl-64/s_tan.c` (`__tan`) with `utan.h` and `utan.tbl`;
- `glibc/sysdeps/ieee754/dbl-64/e_asin.c` (`__ieee754_asin`, `__ieee754_acos`) with `asincos.tbl`, `root.tbl`, `powtwo.tbl`, `uasncs.h`;
- `glibc/sysdeps/ieee754/dbl-64/branred.c` (`__branred`, the range reduction of `tan` above 1e8) with `branred.h`;
- `glibc/sysdeps/ieee754/dbl-64/dla.h` and `mydefs.h` (shared).

These are the sources of glibc's SSE2 variants on x86-64 (`__tan_sse2` and `__ieee754_acos_sse2` of `sysdeps/x86_64/fpu/multiarch` are
the same files compiled without `-mfma`). Not vendored: every glibc-internal header named in an `#include <...>` line; `kc_glibc_compat.h`
replaces them (below).

How it is built (`host/cmake/kc/p4_num.cmake`, appended to target `ph_kc_libm` of `p1.cmake`): the target flags
`-std=gnu99 -Wno-error -ffp-contract=off -U__FP_FAST_FMA` (contract 3.6; no `-mfma`, so `dla.h` takes its Dekker-split path and nothing is
fused on any CPU), the target's forced `kc_musl_compat.h`, and per file `-include host/src/kc/pynum/kc_glibc_compat.h`. Include
directories: `glibc/sysdeps/ieee754/dbl-64` and `host/src/kc/pynum/glibc_stubs`, which holds one forwarding stub per internal header
(`math_private.h`, `fenv_private.h`, `math-underflow.h`, `libm-alias-double.h`, `libm-alias-finite.h`), each including the compat header.
`kc_glibc_compat.h` undefines the six names that `kc_musl_compat.h` renames, defines the word-order macros of glibc's `include/endian.h`
(`BIG_ENDI`, `LITTLE_ENDI`, `HIGH_HALF`, `LOW_HALF`), the alias macros as empty, `__set_errno`, the underflow checks as no-ops and
`SET_RESTORE_ROUND_53BIT` as an empty statement (round to nearest is assumed).

Renames, so that every symbol the archive defines starts with `kc_`: `__tan` -> `kc_glibc___tan` (in `kc_glibc_compat.h`),
`__branred`, `__ieee754_acos`, `__ieee754_asin` -> `kc_glibc_<name>` (by `-D` in `p4_num.cmake`). `src/kc/pynum/libm_trig_glue.c`
defines `kc_tan_sse2` and `kc_acos_sse2` as wrappers (glibc's public `acos` adds only `errno` to `__ieee754_acos`). The objects take
from the node's libc only `__errno_location` (errno) and, where the compiler enables the stack protector, `__stack_chk_fail`.

Patches: none. The files are byte copies.

## glibc 2.39 FMA twins (`glibc_fma/`)

glibc 2.39 selects, on a CPU with FMA and AVX2, the objects of `sysdeps/x86_64/fpu/multiarch/*-fma.c`: each renames the entry point and
includes the dbl-64 source, compiled with `-mfma -mavx2` (`multiarch/Makefile`), so GCC fuses every `a*b+c` it may and `dla.h` takes its
`__FP_FAST_FMA` branch. The kc twin of such an object is a modified copy of the dbl-64 source (the plan 1 method of
`src/kc/pynum/libm_fma.c`): every fused multiply-add of glibc's object is a call of `kc_fma` (the correctly rounded software fused
multiply-add of the vendored musl `fma.c`) marked `/* site <function> <n> */` (n counts the sites of the function in source order), every
other operation, branch and constant is the glibc text, and the file is compiled like the SSE2 sources above (never `-mfma`, contract 3.6
and 4.15). Each modified file keeps its licence header (LGPL-2.1-or-later, `COPYING.LIB`) with one added line
`modified: contraction sites written as kc_fma`. No upstream file has their bytes: their three `MANIFEST.sha256` lines are the hashes of
the files as committed by NU.10 and NU.11.

The sites are found with `host/tools/kc_num/glibc_sites.sh <name>` in noble (gcc 13.3): it compiles glibc's own multiarch file from `GS`
with `-g -O2 -frounding-math -mfma -mavx2` and lists each `vf(n)?m(add|sub)` instruction with its source line (glibc's other build flags
and Ubuntu's gcc 13.2 are not reproduced: the differentials of the twins against the sandbox's `libm.so.6` are the judge). The operands
of each site (which product, which addend, which sign) were read from GCC's `widening_mul` dump of the same compile (`.FMA`, `.FMS`,
`.FNMA`), which also shows the sites that GCC later merged where two branches hold the same code.

| Twin | glibc object | Sites (source order) | Fused instructions in glibc's object |
|---|---|---|---|
| `glibc_fma/s_tan_fma.c` with `glibc_fma/dla_fma.h` (task NU.10) | `s_tan-fma.c`: `__tan` as `__tan_fma` | `tan` 50 | 45 |
| `glibc_fma/e_asin_fma.c` (task NU.11) | `e_asin-fma.c`: `__ieee754_asin`, `__ieee754_acos` as `__ieee754_asin_fma`, `__ieee754_acos_fma` | `asin` 61, `acos` 60 | 61, 60 |

`tan`: `s_tan-fma.c` renames `__tan` (to `__tan_fma`) and four names that the 2.39 source no longer uses, and not `__branred`, so glibc's
FMA variant calls the generic `__branred`; the twin names itself `kc_glibc___tan_fma` (`#define __tan` at its top) and calls
`kc_glibc___branred`, the SSE2 build of `branred.c` above. The 50 sites are the 45 instructions of `glibc_sites.sh tan` plus 5 that GCC
merges at the RTL level: the `DIV2` of case (VI) (two sites) and the `i`, `pz` lines of case (IX) (three sites) are emitted once each with
their twins in cases (VIII) and (XI). Where one statement had a product fused into the next one, the twin writes the fused form and leaves
a comment line in place of the removed product (`t2 *= x * x2` with `y = x + t2`; `da = xn * mp3.d`, `da = xn * pp3.d` and
`t1 = xn * pp4.d`, each fused into both of its uses). `dla_fma.h` is `dla.h` with `DLA_FMS` written as `kc_fma (x, y, -(z))` for every CPU and
the contracted product `c*yy` of `DIV2` written as `kc_fma (-(c), (yy), ...)`; its other macros keep the dbl-64 text (the tan twin does not
use them). Built by `host/cmake/kc/p4_num.cmake` with the per-file `-include kc_glibc_compat.h` of the SSE2 sources;
`src/kc/pynum/libm_trig_glue.c` defines `kc_tan_fma` as a wrapper of `kc_glibc___tan_fma`.

`acos`: `e_asin-fma.c` renames `__ieee754_acos` and `__ieee754_asin` (one object, as in the SSE2 `e_asin.c`) and four helpers, `__doasin`,
`__docos`, `__dubcos` and `__dubsin`, that the 2.39 source no longer has (it calls no helper and includes no `dla.h`), so the twin is the
one file `e_asin_fma.c`. It names itself `kc_glibc___ieee754_acos_fma` and `kc_glibc___ieee754_asin_fma` (an `#undef` of the `-D` renames
of `p4_num.cmake`, then a `#define`). `glibc_sites.sh acos` prints 61 instructions in `__ieee754_asin_fma` and 60 in `__ieee754_acos_fma`
(its location column names `e_asin-fma.c`, the multiarch file, with the line numbers of the dbl-64 `e_asin.c`), and the `widening_mul`
dump holds the same 121 fused statements: GCC merges none here. The twin writes each nested polynomial as one statement per site (Horner
from the innermost term); `t = asncs.x[n+1]*xx` is fused into `t+=p` in every table branch, the product of the Taylor polynomial with
`x2*x` into the next statement (`res = x+t` of asin, `cor` of acos), and `t=c*(1.5-0.5*t*c)` into `t+y` (the twin keeps the factor in
`t`); each such product is a comment where it stood. In the last branch of acos GCC computes the product `(y+cc)*p` of both signs once and
adds it unfused, so those two lines keep the glibc text. kc calls only acos: `src/kc/pynum/libm_trig_glue.c` defines `kc_acos_fma` as a
wrapper of `kc_glibc___ieee754_acos_fma`; asin is kept so that the twin is glibc's whole object, and no test reaches it.
