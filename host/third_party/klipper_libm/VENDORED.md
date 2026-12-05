# klipper_libm: vendored musl libm (pow, exp, log, fma)

Source: musl libc, tag `v1.2.6`, `https://git.musl-libc.org/git/musl`, a shallow clone (`--depth 1`) made on the jogelab head node on
2026-12-02 with the owner's approval. The pin check `git rev-parse HEAD` printed `9fa28ece75d8a2191de7c5bb53bed224c5947417`, equal to the
commit that `git ls-remote --tags` gave for `refs/tags/v1.2.6` (a lightweight tag). `MANIFEST.sha256` holds the sha256 of every file and
equals `sha256sum` of the same files in that clone. The algorithms of `pow`, `exp` and `log` are ARM Optimized Routines code (Copyright
(c) 2018, Arm Limited, SPDX-License-Identifier: MIT, kept in the file headers).

## Licence

musl is distributed under the MIT licence (`COPYRIGHT`, the licence text of the musl source tree; individual files keep their own notices).
`fma.c`, `libm.h` and the other files carry no licence comment of their own and are covered by the same licence.

## What is vendored (19 files, all copied unchanged, paths as in the musl tree)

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
- `COPYRIGHT`.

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

None. The files are byte copies.
