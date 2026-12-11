# Stage 2 kc: as built, plan 3 num track

Written by the controller at NU.5 (the source decision); NU.13 completes the note. Contract means `docs/superpowers/plans/2026-12-08-stage2-plan3-contract.md` with its entries 1 to 149.

## Source decision

Mode: **trig mode**. NU.7 to NU.12 run; NU.6 (the fallback-mode task) is skipped.

- The decision (contract 9 T0.6 step 9, Q1, D7, D35): the T0.6 probe (job 7727 `s2-p4-base-t06-glibc`) printed `glibc-src: absent`. Contract entry 137 recorded no answer when T0.8 started, so `p12` was first authored trig-free under the D35 time box. On 2026-12-09 the owner answered yes to the download asked in D21; contract entry 146 records the answer and makes Q1 with-trig. `p12` was switched to its with-trig form at T0.12a before the one re-key (T0.13), so no second re-key was needed (see `docs/dev/kc-as-built-p4-base.md`).
- The download (Step 2): the controller ran Step 2's command on the cluster head node `jogelab` (an `ssh` command on the login host, not a Slurm job) on 2026-12-09. Only the two approved files were fetched, `glibc-2.39.tar.xz` and `glibc-2.39.tar.xz.sig` from the GNU ftp site, and the tarball was extracted in place:
  - `glibc-2.39.tar.xz`: 18520988 bytes (the size of D21), sha256 `f77bd47cf8170c57365ae7bf86696c118adb3b120d3259c64c502d3dc1e2d926`. Its md5 equals the md5 that Linux From Scratch 12.1 publishes for this file, an independent check.
  - `glibc-2.39.tar.xz.sig`: 833 bytes, sha256 `2cce427ef7933c17379f5514e4f0ccf8dffae5bf8c72f0f7e0bf8b8401f34be5`. It was not verified with gpg: no public key was fetched, because that would be a further download, which needs the owner's yes. The tarball is checked by the differentials of NU.10 and NU.11 instead, which compare every vendored function with the sandbox's own libm on 1e9 inputs.
- No extract job ran (Step 1 does not apply: the probe said `absent`, so the tree came from Step 2).
- The tree check (Step 3, an `ssh` command on the head node `jogelab`, rerun when this note was written): `ls` lists `sysdeps/ieee754/dbl-64/s_tan.c`, `sysdeps/ieee754/dbl-64/e_asin.c`, `sysdeps/x86_64/fpu/multiarch/s_tan-fma.c`, `sysdeps/x86_64/fpu/multiarch/e_asin-fma.c` and `COPYING.LIB`; `grep -m 1 '^Version ' NEWS` prints `Version 2.39`; `version.h` holds `#define VERSION "2.39"`.
- `GS` = `/shared/home/hpc/ratos-esp/kc/work/glibc-src/glibc-2.39`. Every later step of NU.7 to NU.11 that uses it starts its command line with `GS=/shared/home/hpc/ratos-esp/kc/work/glibc-src/glibc-2.39; ` typed literally (a fresh shell carries no variable, and a double-quoted `ssh` or `KN` string is expanded by the laptop shell before a prefix assignment would take effect).

## NU.7: the reference side of tan and acos, and their vector files

- `kc_libm_ref.c` and `run_ref.sh` take `tan` (fn code 4) and `acos` (fn code 5) in `vec` and `stream`; the acos input rule of the V2 stream (contract Changes 52) is in `kc_libm_ref.c` and in `gen_vectors.py` (`acos_rule`). Step 3 printed `3ff921fb54442d18`, `0000000000000000`, `0000000000000000` (job `s2-p4-num-nu7-ref`).
- `SCAN_MIN` stays at `tan` 40 and `acos` 40: the scan kept 300 differing inputs of each (tan from 27,500,000 draws of seeds 208 and 209, acos from 1,500,000 draws of seed 210). The section's stderr (job `s2-p4-num-nu7-libm`): `libm tan: 4931 inputs, the fma and sse2 variants of glibc differ on 310` and `libm acos: 5439 inputs, the fma and sse2 variants of glibc differ on 302`; `updated: libm 5 files, 58930 lines`. The pynum section: `updated: pynum 24 files, 97582 lines` (job `s2-p4-num-nu7-pynum`).
- `--section libm --check` (job `s2-p4-num-nu7-chk`, `--cpus 5`): `ok: libm 5 files, 58930 lines`, wall time 49 s in Slurm (2 min 51 s for the whole `kc_noble.sh` call, rsync and queue wait included), far below the 22-minute limit and G1 stage 3's 28-minute cap; `vec-libm` in `stage_G1_vectors` of `g1.sh` now asks for `--cpus 5`. `--section pynum --check` (job `s2-p4-num-nu7-chkpy`): `ok: pynum 24 files, 97582 lines`.

## NU.8: glibc tan and acos, the SSE2 variants

- Closure (job `s2-p4-num-nu8-closure`, noble): `gcc -MM -MG` over `s_tan.c`, `e_asin.c`, `branred.c` in `GS` listed, under `sysdeps/ieee754/dbl-64/`, `s_tan.c dla.h mydefs.h utan.h utan.tbl e_asin.c asincos.tbl root.tbl powtwo.tbl uasncs.h branred.c branred.h`; these 12 files and `COPYING.LIB` are vendored as byte copies below `host/third_party/klipper_libm/glibc/` (sha256 equal to `GS`). The `gcc` run also printed `#error` lines of glibc's unconfigured `bits/wordsize.h` and `IS_IN` (no build tree), which do not change the dependency lists.
- The objects define nothing beyond the four symbols `__tan`, `__branred`, `__ieee754_asin`, `__ieee754_acos` (a build without the `-D` renames listed the last three; `__tan` is renamed in `kc_glibc_compat.h`); all four become `kc_glibc_<name>`, and `nm --defined-only libph_kc_libm.a | grep -E "^[0-9a-f]+ [TDRB] " | grep -v " kc_"` prints nothing.
- Forwarding stubs in `host/src/kc/pynum/glibc_stubs/` (each the SPDX line, `#pragma once` and `#include "../kc_glibc_compat.h"`): `fenv_private.h`, `libm-alias-double.h`, `libm-alias-finite.h`, `math-underflow.h`, `math_private.h`. No system header is absent on musl (`errno.h`, `float.h`, `math.h`, `fenv.h` and the `"endian.h"` of the sources, which resolves to the system `<endian.h>`, exist on every node). `kc_glibc_compat.h` is 65 lines (limit 150).
- `nm -u libph_kc_libm.a | sort -u` (job `s2-p4-num-ut`, jogewindows, musl): `__errno_location`, `__stack_chk_fail`, `abort`, `fprintf`, `kc_fma`, `kc_glibc___branred`, `kc_glibc___ieee754_acos`, `kc_glibc___tan`, `kc_musl___exp_data`, `kc_musl___log_data`, `kc_musl___math_divzero`, `kc_musl___math_invalid`, `kc_musl___math_oflow`, `kc_musl___math_uflow`, `kc_musl___math_xflow`, `kc_musl___pow_log_data`, `kc_musl_exp`, `kc_musl_fma`, `kc_musl_log`, `kc_musl_pow`, `scalbn`, `stderr`. No glibc-internal name: the two `__` names are libc basics (`__errno_location` is `errno`, from `s_tan.c`'s `__set_errno`; `__stack_chk_fail` is the stack protector that Alpine's gcc enables, in `s_tan.c` and `branred.c`), and `abort`, `fprintf`, `stderr` come from the FMA stubs of `libm_trig_glue.c`.
- The two tests are `pynum_trig_glibc_sse2_specials` and `pynum_trig_glibc_sse2_vectors` in `test_libm.cpp` (NU.8 fix round 1: the brief's `libm_trig_sse2_*` broke contract 3.7, which names the num tests of `kc_p1_tests` `pynum_trig_*`; `glibc_` instead of `libm_` keeps the G1 prefix `libm_` out of the name, so the tests run only in the `pynum_` group). On all three nodes (jobs `s2-p4-num-ut`, `s2-p4-num-nu8-gl`, `s2-p4-num-nu8-a64`): `pynum_trig_glibc_` `2 passed, 0 failed, 0 skipped`, checking 4931 `tan` and 5439 `acos` lines; `pynum_` `25 passed, 0 failed, 0 skipped`; `libm_` `5 passed, 0 failed, 0 skipped`.

## NU.9: tan and acos streams of kc_num_stream

- The two tests are `pynum_trig_stream_rules` and `pynum_trig_stream_reference_hashes` in `test_numstream.cpp` (NU.9 fix round 1: the brief's `numstream_trig_*` broke contract 3.7, as `libm_trig_sse2_*` did at NU.8; `stream_` instead of `numstream_` keeps the G1 prefix `numstream_` out of the name, so the tests run only in the `pynum_` group, which G1 stage 6 also runs on aarch64). NU.10 and NU.11 add their fma rows to `pynum_trig_stream_reference_hashes`.

## NU.10: kc_tan_fma, the FMA twin of glibc tan

- Source of glibc's FMA variant: `$GS/sysdeps/x86_64/fpu/multiarch/s_tan-fma.c` defines `__tan` as `__tan_fma` (and `__dbl_mp`, `__mpranred`, `__mptan`, `__sub`, which the 2.39 `s_tan.c` no longer uses) and includes the dbl-64 `s_tan.c`; `multiarch/Makefile` gives it `-mfma -mavx2`. `__branred` is not renamed and `branred.c` has no FMA object, so glibc's FMA tan calls the generic `__branred`; the twin calls `kc_glibc___branred` (the SSE2 build of NU.8). The one source of the twin is `s_tan.c`.
- `host/tools/kc_num/glibc_sites.sh tan` (job `s2-p4-num-nu10-sites`, noble, gcc 13.3; the call needs `--sync host/src/kc/pynum --sync host/third_party/klipper_libm`, which `kc_noble.sh` does not copy by default) prints 45 `site __tan_fma s_tan.c:<line> <mnemonic>` lines and `__tan_fma 45`. GCC's `widening_mul` dump of the same compile (job `s2-p4-num-meas-nu10dump`, not committed) holds 50 `.FMA`/`.FMS`/`.FNMA` statements: the `DIV2` of case (VI) (`s_tan.c:160`, two) and the lines 267 and 270 of case (IX) (three) are merged later with their copies in (VIII) and (XI). The twin `host/third_party/klipper_libm/glibc_fma/s_tan_fma.c` (with `dla_fma.h`) writes all 50, marked `site tan 1` to `site tan 50`, with the operands of the dump.
- The tests are `pynum_trig_glibc_fma_vectors` and `pynum_trig_glibc_fma_discriminators` in `test_libm.cpp` (the brief's `libm_trig_fma_*` would break contract 3.7, as at NU.8; `glibc_` keeps `libm_` out of the name), and the row `tan fma D3 seed 1` of `pynum_trig_stream_reference_hashes`, whose three hashes (job `s2-p4-num-meas-nu10ref`) equal those of the `tan sse2` row: the two variants of glibc tan differ on none of those 3000 inputs. The discriminators check all 310 inputs of `libm_tan.jsonl` on which glibc's variants differ; `libm_fma_discriminators` now uses the same `discriminate()` and `group_variants()` (p1util.h).

## NU.11: kc_acos_fma, the FMA twin of glibc acos

- Source of glibc's FMA variant: `$GS/sysdeps/x86_64/fpu/multiarch/e_asin-fma.c` defines `__ieee754_acos` and `__ieee754_asin` as `__ieee754_acos_fma` and `__ieee754_asin_fma` (one object), renames `__doasin`, `__docos`, `__dubcos`, `__dubsin` (the 2.39 `e_asin.c` has none of them: it calls no helper and includes no `dla.h`), sets `SECTION` to `.text.fma` and includes the dbl-64 `e_asin.c`; `multiarch/Makefile` gives it `-mfma -mavx2`. The one source of the twin is `e_asin.c`; no helper source and no `dla_fma.h` change is needed.
- `glibc_sites.sh acos` (job `s2-p4-num-nu11-sites`) prints 61 sites in `__ieee754_asin_fma` and 60 in `__ieee754_acos_fma` (the location column names `e_asin-fma.c` with the line numbers of `e_asin.c`). The `widening_mul` dump (job `s2-p4-num-meas-nu11dump`, not committed) holds the same 121 fused statements, 61 and 60, so GCC merges no site here. The twin `host/third_party/klipper_libm/glibc_fma/e_asin_fma.c` writes all of them, `site asin 1`-`61` and `site acos 1`-`60`, with the operands of the dump; asin is kept so that the twin is glibc's whole object, and nothing calls it. The tool now writes the `objdump` output to a file before `awk` reads it (NU.10 review, minor 5: in a pipe a failing `objdump` was hidden).
- The tests: the acos file joins `pynum_trig_glibc_fma_vectors` (5439 lines) and `pynum_trig_glibc_fma_discriminators` (302 inputs on which glibc's variants differ, need 40), and the row `acos fma D2 seed 1` joins `pynum_trig_stream_reference_hashes` (job `s2-p4-num-meas-nu11ref`): its first two block hashes equal the `acos sse2` row's, the third differs. The brief's `libm_trig_fma_*` and `numstream_trig_reference_hashes` are those tests' names before the NU.8-NU.10 renames (contract 3.7).
- The 1e7 differentials (seed 7, D0-D3, 10 blocks each): `fma` (jobs `s2-p4-num-meas-acos`, `s2-p4-num-meas-acosref`) and `sse2` (jobs `s2-p4-num-meas-acossse2`, `s2-p4-num-meas-acossse2ref`) are each equal to glibc's (`cmp` silent, 40 lines), and all 40 block hashes of the `fma` run differ from those of the `sse2` run.
- `libm_trig_glue.c` has no stub left: `nm -u libph_kc_libm.a` (job `s2-p4-num-ut`, `--target ph_kc_libm`) is the list of NU.8 without `abort`, `fprintf` and `stderr` and with `kc_glibc___ieee754_acos_fma` and `kc_glibc___tan_fma`, and every defined `T`, `D`, `R` or `B` symbol of the archive still starts with `kc_`.
- The scaled stage 4 (`KC_GATE_TEST=1 KC_SWEEP_SCALE=10000000 KG G1 --track p4 --only 4`, on the NU.11 commit) printed `g1 sweep jobs: 21 jobs exited 0 with output [ok]` and `inputs=10000000 blocks=10 mismatches=0 [ok]` for `pow`, `exp`, `log`, `pow2`, `tan` and `acos`, each in `fma` and `sse2`, for `py_sum`, `py_round`, `py_degrees` and `py_radians` (`none`), and for `pow2cpy fma`. No line said `[FAIL`, and the stage took 303 s of wall time. A first run failed four C++ jobs (`sw-acos-a`, `sw-sum`, `sw-round`, `sw-degrees`) with rsync exit 24 ("file has vanished"). The cause was a race in the gate, not a numeric failure: while each job's rsync of `host/` was running, the next CPython shard run deleted its own output file, `host/test/kc/out/g1/s2-p4-num-<fn>.out`, left there by an earlier run. With those gitignored files removed, the second run passed.
- Time check for NU.13. A job's `$LOG/g1/<job>.sec` holds its whole wall time: rsync, queue, build and run. `sw-acos-a` took 49 s on jogelab-vm (4 cpus; build 6 s, Slurm elapsed 8 s), and `sw-tan-a` took 66 s on jogewindows (8 cpus; build 1 s, elapsed 3 s). The projected full half, (seconds less build) x 52 / 4, is 559 s for acos and 845 s for tan. Both are below the 1,500 s stop, so `SW_RANGES` is unchanged. The seconds are mostly the fixed rsync and queue overhead: the compute part, Slurm elapsed less build, is 2 s for each job.

## NU.12: py_tan, py_acos and the tan and acos recorded kinds

- `py_tan` and `py_acos` (`trig.cpp`) pick `kc_<fn>_fma` or `kc_<fn>_sse2` by `config().libm`, as `libm_log` does. `py_acos` raises `ValueError("math domain error")` when `|x| > 1` and `py_tan` when `x` is an infinity, both before the call; a nan passes through. `kc_num_stream --recorded` takes the kinds `tan` and `acos` (`py_tan`/`py_acos`; where they raise, the raw `kc_<fn>_<variant>` value, as `log` does), and `--variant sse2` takes them too.
- Test names: the brief's `numstream_recorded_trig` is `pynum_trig_recorded` (in `test_numstream.cpp`), because contract 3.7 names the num tests of `kc_p1_tests` `pynum_trig_*`. This is the rename of the NU.9 fix round. The `pynum_trig_` group has 11 tests, `numstream_` 14 and `pynum_` 34, all passing (job `s2-p4-num-ut`). `pynum_trig_libm_variant_follows_config` checks 310 `tan` inputs and 302 `acos` inputs on which glibc's two variants differ (need 40).
- `g1_recorded_compare` takes an optional fourth argument: the file of the `tan` and `acos` records. When it is given, each job gets a third section `=== sse2t rc=` and the function prints `g1 recorded sse2 tan acos n=<m>`. `stage_G1_recorded` writes `host/test/kc/golden/num/recorded_trig.jsonl` with `grep -E` and passes it. Every three-argument call, and the `test_gate.sh` fixtures, behave as before.
- `G1_REC_KINDS` = `pow2 pow3 sum round log exp mathpow int sqrt radians tan acos degrees`. The first stage 5 run (`KG G1 --track p4 --only 5` on `34ca8cb`, the NU.12 commit before its amend, whose code equals `726a6e4`: the amend changed only a `g1.sh` comment and this note; `kc_ref_all: 74 ok, 0 failed, 1484 s`, 210147 records) printed `[ok]` for every kind, and no line said `[FAIL`: `pow2 n=3409`, `pow3 n=430`, `sum n=3487`, `round n=57469`, `log n=258`, `exp n=172`, `mathpow n=344`, `int n=292`, `sqrt n=144200`, `radians n=74`, `tan n=4`, `acos n=4`, `degrees n=4`, `sse2 log exp mathpow n=774`, `sse2 tan acos n=8`. No kind printed `n=0`, so none leaves the list. The trig records do not come from `w1`, as the plan expected; all twelve come from `p12`. `tan` and `acos` come from `skew_correction.py:16` (`calc_skew_factor`: the three planes `XY`, `XZ`, `YZ` of `SET_SKEW`, and `CALC_MEASURED_SKEW`, whose triple equals the `XY` one, hence the repeated input), and `degrees` from `skew_correction.py:86` (`GET_CURRENT_SKEW`, three) and `:95` (`CALC_MEASURED_SKEW`, one). `w1` records none of the three.

## NU.1 to NU.4: the functions that need no glibc source

- NU.1: `py_degrees` and `py_radians` (`trig.cpp`) are contract 4.15's single product with the constant folded once (`x * (180.0 / kPyPi)`, `x * (kPyPi / 180.0)`), CPython's `radToDeg`/`degToRad`; no error path. Vector files `py_degrees.jsonl`, `py_radians.jsonl` (job `s2-p4-num-nu1-vec`). Tests `pynum_angle_pins`, `pynum_angle_product_form`, `pynum_angle_vectors`.
- NU.1 fix round (contract entry 143): the rule column of the added kinds of the 32 multi-kind rows of `host/tools/kc_num/numerics_sites.txt` was checked row by row; two rows changed, both float-to-int truncations: `extras/tmc2130.py:142` `py_sqrt,none` to `py_sqrt,py_int` (port `host/src/kc/io/tmc_current.cpp`) and `extras/tmc.py:341` `py_mod_i,none` to `py_mod_i,py_int`. Every other added kind keeps its cell: `bed_mesh.py:1183`'s `int` of an int (`py_floordiv_i` alone), the `sorted` kinds (all 18 `sorted` rows are `none`), the string-format `mod` of `bme280.py:146`, the `mathfn` kinds (`math.pi`, `math.floor`, the rapid scan of `bed_mesh.py:1177` and `:1206`, D34), `skew_correction.py:95` (`none,py_degrees`, pinned by the lint self-test's `D7_ROWS`), and the `sqrt`/`pow` added kinds that already carry their default rule. `numerics_lint.py --self-test` and the check passed on the cluster (job `s2-p4-num-nu1f-lint`: `ok (662 sites)`, `modules-header equal`). See Deviations for the reading of entry 143.
- NU.2: `py_isclose` (`isclose.cpp`) in the order of CPython 3.12.3's `math_isclose_impl`: negative tolerance first (`ValueError("tolerances must be non-negative")`; a NaN tolerance and `-0.0` are not negative), then `a == b`, then an infinity on either side gives false, then `diff = fabs(b - a)` against `fabs(rel_tol * b)`, `fabs(rel_tol * a)` and `abs_tol`. Vector file `py_isclose.jsonl` (288 error lines). Tests `pynum_isclose_branches`, `pynum_isclose_errors`, `pynum_isclose_vectors`. After NU.2 the controller sent X5 into `s4-mod` and re-keyed `vectors/num.sha256` there.
- NU.3: the recorded kinds `int`, `sqrt`, `degrees`, `radians` in `kc_num_stream --recorded` (`numstream.h`) and `gen_streams.py recorded`, the fixture `recorded_fixture_ext.jsonl` (seven lines, hashed as it is, never regenerated), test `numstream_recorded_int_sqrt_angle`.
- NU.4: the stream families `degrees` and `radians` (variant `none` only) in `kc_num_stream`, `gen_streams.py` (`stream`, `batch`) and G1 stage 4 (`G1_PY_FNS`), test `numstream_angle_reference_hashes`.
- NU.5 is the source decision above; NU.6 (fallback mode) was skipped.

## Frozen interfaces (HO-N)

`host/include/ph/kc/pynum.h` and `kc_libm.h` declare what HO-0 declared (T0.7 declared every name); this track changed no declaration. The edits are comments only. At the plan 3 final review: the heading comment of `pynum.h`'s plan 3 block called the five functions `std::logic_error` stubs and now names where each is defined. In its residual wave: the file comments of both headers (`pynum.h` lines 2-4, `kc_libm.h` lines 2-7) named only musl as the vendored libm and now say musl v1.2.6 for pow, exp, log and `kc_fma`, glibc 2.39 for tan and acos.

| Name | Behaviour | Errors |
|---|---|---|
| `py_degrees(x)` | `x * (180.0 / kPyPi)` | none (an overflow is `inf`, a nan passes) |
| `py_radians(x)` | `x * (kPyPi / 180.0)` | none |
| `py_isclose(a, b, rel_tol = 1e-09, abs_tol = 0.0)` | CPython's `math.isclose` | `PyError(Value, "tolerances must be non-negative")` before anything else |
| `py_tan(x)` | `kc_tan_fma` or `kc_tan_sse2` by `config().libm` | `PyError(Value, "math domain error")` for an infinity, before the call; a nan passes |
| `py_acos(x)` | `kc_acos_fma` or `kc_acos_sse2` by `config().libm` | `PyError(Value, "math domain error")` for x outside [-1, 1], before the call; a nan passes |

- `kc_libm.h` (C): `kc_tan_sse2`, `kc_acos_sse2` (glibc 2.39's dbl-64 `__tan` and `__ieee754_acos`, vendored as byte copies, NU.8) and `kc_tan_fma`, `kc_acos_fma` (the twins of glibc's `-mfma -mavx2` objects with every fused site written as a `kc_fma` call, NU.10, NU.11), each `double f(double)`. Every defined symbol of `libph_kc_libm.a` starts with `kc_`. `py_sin`, `py_cos`, `py_atan` and `kc_sin_*`, `kc_cos_*`, `kc_atan_*` do not exist (D34).
- The acos input rule of the V2 stream (contract Changes 52), written identically in `kc_libm_ref.c`, `numstream.h` and `gen_vectors.py` (`acos_rule`): `x = draw(dist)`; if `|x| > 1`, `x` becomes its frexp mantissa with the same sign; then one more `next()` whose low bit 1 negates `x`. `tan` uses `x = draw(dist)`.
- G1 lists (`host/tools/kc_gate/g1.sh`): `G1_LIBM_FNS="pow exp log pow2 tan acos"`, `G1_PY_FNS="sum round degrees radians"`, `G1_REC_KINDS="pow2 pow3 sum round log exp mathpow int sqrt radians tan acos degrees"`. No `G1_REC_DEFERRED` exists (trig mode). `g1_recorded_compare` takes the optional fourth argument of NU.12 (the `tan`/`acos` records, section `=== sse2t rc=`).
- The vector files the track added (`wc -l`): `num/libm_tan.jsonl` 9862, `num/libm_acos.jsonl` 10878, `num/py_tan.jsonl` 3131, `num/py_acos.jsonl` 3139, `num/py_degrees.jsonl` 3046, `num/py_radians.jsonl` 3046, `num/py_isclose.jsonl` 6172, `num/recorded_fixture_ext.jsonl` 7; their hashes are in `host/test/kc/vectors/num.sha256`. Sections now: `libm 5 files, 58930 lines`, `pynum 24 files, 97582 lines` (NU.7).

## Measured numbers

- Discriminators (NU.7): of the `libm_tan.jsonl` inputs (4931), glibc's fma and sse2 variants differ on 310; of `libm_acos.jsonl` (5439), on 302. `SCAN_MIN` is 40 for both.
- FMA sites: `tan` 45 sites in the objdump of `__tan_fma` and 50 fused statements in GCC's `widening_mul` dump, all 50 written as `kc_fma` calls (`site tan 1`-`50`, NU.10); `acos` 60 sites in `__ieee754_acos_fma` and 61 in `__ieee754_asin_fma`, the dump holds the same 121, all written (`site acos 1`-`60`, `site asin 1`-`61`, NU.11).
- `kc_glibc_compat.h`: 65 lines (limit 150).
- Unit counts (NU.13 Step 1, jobs `s2-p4-num-fin-units` on jogewindows, `s2-p4-num-fin-gl` on jogelab-vm, `s2-p4-num-fin-a64` on macstudio, the same on all three): `pynum_` `34 passed, 0 failed, 0 skipped`, `libm_` `6 passed, 0 failed, 0 skipped`, `numstream_` `14 passed, 0 failed, 0 skipped`. Within `pynum_`: `pynum_angle_` 3, `pynum_isclose_` 3, `pynum_trig_` 11. The `libm_` group's sixth test is `pynum_trig_libm_variant_follows_config` (contract entry 123 names it; the filter is a substring match), which also runs in `pynum_`.
- NU.11 job times (the scaled stage 4, `$LOG/g1/<job>.sec`): `sw-acos-a` 49 s on jogelab-vm (build 6 s, Slurm elapsed 8 s), `sw-tan-a` 66 s on jogewindows (build 1 s, elapsed 3 s); projected full halves 559 s and 845 s, below the 1,500 s stop, so `SW_RANGES` stayed.
- The G1 branch gate (NU.13 Step 2: `GATE_PREFIX=s2-p4-num- bash host/tools/kc_gate.sh G1 --track p4 --branch` on the clean committed tree at `726a6e4`, the NU.12 commit; all nine stages, no `(partial:` note) ended `GATE G1: PASS` after 4313 s of wall time (71 min 53 s; the plan's ESTIMATE was about an hour). Stage times from the gate tables: build 300 s, unit 42 s, vectors 133 s, sweep 1651 s, recorded 709 s (`kc_ref_all: 74 ok, 0 failed, 641 s`), aarch64 1069 s, lint 37 s, paths 24 s, old 348 s. The longest sweep job was `g1-sw-pow2-b`, 289 s. Its lines (the units of stage 2 and the old suites of stage 9 left out):

```
g1 sweep jobs: 33 jobs exited 0 with output [ok]
g1 sweep pow fma inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 sweep pow sse2 inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 sweep exp fma inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 sweep exp sse2 inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 sweep log fma inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 sweep log sse2 inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 sweep pow2 fma inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 sweep pow2 sse2 inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 sweep tan fma inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 sweep tan sse2 inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 sweep acos fma inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 sweep acos sse2 inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 sweep py_sum none inputs=100000000 blocks=100 mismatches=0 [ok]
g1 sweep py_round none inputs=100000000 blocks=100 mismatches=0 [ok]
g1 sweep py_degrees none inputs=100000000 blocks=100 mismatches=0 [ok]
g1 sweep py_radians none inputs=100000000 blocks=100 mismatches=0 [ok]
g1 sweep pow2cpy fma inputs=100000000 blocks=100 mismatches=0 [ok]
kc_ref_all: 74 ok, 0 failed, 641 s
g1 recorded 74 scenario files, 210147 records in host/test/kc/golden/num/recorded.jsonl [ok]
g1 recorded pow2 n=3409 [ok]
g1 recorded pow3 n=430 [ok]
g1 recorded sum n=3487 [ok]
g1 recorded round n=57469 [ok]
g1 recorded log n=258 [ok]
g1 recorded exp n=172 [ok]
g1 recorded mathpow n=344 [ok]
g1 recorded int n=292 [ok]
g1 recorded sqrt n=144200 [ok]
g1 recorded radians n=74 [ok]
g1 recorded tan n=4 [ok]
g1 recorded acos n=4 [ok]
g1 recorded degrees n=4 [ok]
g1 recorded sse2 log exp mathpow n=774 [ok]
g1 recorded sse2 tan acos n=8 [ok]
aarch64 libm_ 6 passed, 0 failed, 0 skipped [ok]
aarch64 pynum_ 34 passed, 0 failed, 0 skipped [ok]
aarch64 fmacheck n=100000000 mismatches=0 [ok]
g1 aarch64 pow fma inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 aarch64 pow sse2 inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 aarch64 exp fma inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 aarch64 exp sse2 inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 aarch64 log fma inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 aarch64 log sse2 inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 aarch64 pow2 fma inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 aarch64 pow2 sse2 inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 aarch64 tan fma inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 aarch64 tan sse2 inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 aarch64 acos fma inputs=1000000000 blocks=1000 mismatches=0 [ok]
g1 aarch64 acos sse2 inputs=1000000000 blocks=1000 mismatches=0 [ok]
lint self-test self-test checks passed (29 entries, header 77 tokens) [ok]
lint ok (662 sites) [ok]
g1 lint modules header equals the owner path scan [ok]
paths kc_check_paths: ok (10 checks, 1 stubs) [ok]
paths clean tree [ok]
paths head 726a6e48228cbb9d2f2987ea0da85176386195da [ok]
paths numerics_lint [ok]
GATE G1: PASS
```

## Deviations

- `pynum.h` and `kc_libm.h` keep every declaration of HO-0: T0.7 declared every name. The plan 3 final review reworded one comment of `pynum.h` (the stub wording of the plan 3 block), and its residual wave the file comment of each header (glibc 2.39 for tan and acos beside musl), no declaration.
- Files beyond contract 3.5's list, each given to `num` by a contract entry: `host/test/kc/p1/p1util.h` (dispatch entries, entry 51; the `VariantPair`/`group_variants` helper, entry 123), `host/src/kc/pynum/kc_glibc_compat.h` and `libm_trig_glue.c` (51), `host/tools/kc_num/glibc_sites.sh` (51), `host/test/kc/vectors/num/recorded_fixture_ext.jsonl` (51), `host/third_party/klipper_libm/COPYING.LIB`, the directories `glibc/` and `glibc_fma/` (51), and `host/src/kc/pynum/glibc_stubs/` (122) with the stubs `fenv_private.h`, `libm-alias-double.h`, `libm-alias-finite.h`, `math-underflow.h`, `math_private.h`. Also changed: `host/tools/kc_num/numerics_sites.txt` (two rule cells, entry 143) and `host/third_party/klipper_libm/VENDORED.md` (the glibc sections and, at the plan 3 final review, the musl part's account of `COPYRIGHT`, which NU.8 changed, and of `MANIFEST.sha256`; not keyed).
- The fourth argument of `g1_recorded_compare` (NU.12): optional; every three-argument call and every `test_gate.sh` fixture behave as before.
- The V2 addition of the acos input rule (contract Changes 52), above.
- No per-file `-std`: the vendored sources build with the target's `-std=gnu99` (contract entry 124); the controller allowed none and none was needed. Their only per-file option is `-include` of `kc_glibc_compat.h` (NU.8).
- Test names: the briefs' `libm_trig_*`, `numstream_trig_*` and `numstream_recorded_trig` became `pynum_trig_glibc_sse2_*`, `pynum_trig_glibc_fma_*`, `pynum_trig_stream_*` and `pynum_trig_recorded` (contract 3.7: the num tests of `kc_p1_tests` are `pynum_trig_*`).
- The reading of contract entry 143 (the controller's ruling for this note): the rule cell of an added kind in `numerics_sites.txt` follows the table's worklist convention, the pynum function the site will use when it is ported, so `extras/tmc.py:341` keeps `py_int` beside its `py_mod_i` although its body (`TMCCommandHelper._handle_sync_mcu_pos`) is not ported yet; `none` stays only where no pynum function applies.
- The trig records of G1 stage 5 come from `p12` (`skew_correction.py:16`, `:86`, `:95`), not from `w1` as the plan expected (NU.12); every kind of `G1_REC_KINDS` is required whatever the scenario.
- Fallback mode does not apply: no stub of T0.7 stays and no departure is recorded.

## Open items

- No kind left `G1_REC_KINDS`: none printed `n=0`.
- For the controller (from the NU.11 review, not changed by this track): G1 stage 4 writes its CPython shard files under `host/test/kc/out/g1/`, which the C++ jobs' rsync of `host/` copies at the same time; a leftover `s2-p4-<track>-<fn>.out` that a shard run deletes while another job's rsync runs makes that rsync exit 24 (seen once at NU.11). NU.13 deleted the gitignored leftovers before its run. A durable fix (exclude `test/kc/out/` from the job rsync, or move the shard files out of `host/`) is not in a `num` file. Also `tools/jogelab-shard.sh` line 37 encodes its argv with `python3 -c` on the machine that drives the gate.
- Pre-existing, outside this track: `py_int` raises `OverflowError` for exactly `-2^63`, which CPython's `int()` accepts (NU.3 concern 1); no recorded site reaches it.
- `e_asin_fma.c` keeps the asin half of glibc's object (61 sites) that nothing calls or tests (NU.11 review, minor 1; VENDORED.md says so).

## Hand-over list for the controller (NU.13 Step 3; contract 3.9, Changes 86)

After the merge `kc: hand-off HO-N` the controller runs `kc_cmp.py manifest --add` and `--update`; no reference changes. `git diff --name-only $(git merge-base HEAD stage2-core)..HEAD -- host/third_party host/test/kc/vectors host/tools/kc_num host/src/kc/pynum host/cmake/kc` (merge base `cbbc7aa`, HO-0) prints:

```
host/cmake/kc/p4_num.cmake
host/src/kc/pynum/glibc_stubs/fenv_private.h
host/src/kc/pynum/glibc_stubs/libm-alias-double.h
host/src/kc/pynum/glibc_stubs/libm-alias-finite.h
host/src/kc/pynum/glibc_stubs/math-underflow.h
host/src/kc/pynum/glibc_stubs/math_private.h
host/src/kc/pynum/isclose.cpp
host/src/kc/pynum/kc_glibc_compat.h
host/src/kc/pynum/libm_trig_glue.c
host/src/kc/pynum/trig.cpp
host/test/kc/vectors/num.sha256
host/test/kc/vectors/num/libm_acos.jsonl
host/test/kc/vectors/num/libm_tan.jsonl
host/test/kc/vectors/num/py_acos.jsonl
host/test/kc/vectors/num/py_degrees.jsonl
host/test/kc/vectors/num/py_isclose.jsonl
host/test/kc/vectors/num/py_radians.jsonl
host/test/kc/vectors/num/py_tan.jsonl
host/test/kc/vectors/num/recorded_fixture_ext.jsonl
host/third_party/klipper_libm/COPYING.LIB
host/third_party/klipper_libm/COPYRIGHT
host/third_party/klipper_libm/MANIFEST.sha256
host/third_party/klipper_libm/VENDORED.md
host/third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/asincos.tbl
host/third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/branred.c
host/third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/branred.h
host/third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/dla.h
host/third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/e_asin.c
host/third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/mydefs.h
host/third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/powtwo.tbl
host/third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/root.tbl
host/third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/s_tan.c
host/third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/uasncs.h
host/third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/utan.h
host/third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/utan.tbl
host/third_party/klipper_libm/glibc_fma/dla_fma.h
host/third_party/klipper_libm/glibc_fma/e_asin_fma.c
host/third_party/klipper_libm/glibc_fma/s_tan_fma.c
host/tools/kc_num/gen_streams.py
host/tools/kc_num/gen_vectors.py
host/tools/kc_num/glibc_sites.sh
host/tools/kc_num/kc_libm_ref.c
host/tools/kc_num/numerics_sites.txt
host/tools/kc_num/run_ref.sh
```

Keyed among them: `third_party/klipper_libm/COPYRIGHT` (one pointer line, NU.8), `third_party/klipper_libm/MANIFEST.sha256` (16 new lines and the new hash of `COPYRIGHT`) and `vectors/num.sha256` (rewritten by every `gen_vectors.py --update` of NU.1-NU.3 and NU.7; the X5 re-key of the NU.2 state reaches `stage2-core` with `mod`'s merge, and NU.3 and NU.7 make the key STALE again after it). The other files of the list are outside the manifest classes, or under `vectors/`, which `scan_keys` does not scan.

Expected before `--update`: `STALE` exactly `third_party/klipper_libm/COPYRIGHT`, `third_party/klipper_libm/MANIFEST.sha256` and `vectors/num.sha256`; `UNKEYED` exactly the 16 files of the new `MANIFEST.sha256` lines: `third_party/klipper_libm/COPYING.LIB`, the 12 files below `third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/` (`asincos.tbl`, `branred.c`, `branred.h`, `dla.h`, `e_asin.c`, `mydefs.h`, `powtwo.tbl`, `root.tbl`, `s_tan.c`, `uasncs.h`, `utan.h`, `utan.tbl`) and the 3 below `third_party/klipper_libm/glibc_fma/` (`dla_fma.h`, `e_asin_fma.c`, `s_tan_fma.c`). Any other `STALE` line stops the merge.

The new vector files are never reported `UNKEYED`; the controller adds each by hand (`git diff --name-only --diff-filter=A cbbc7aa..HEAD -- host/test/kc/vectors/num`):

```
manifest --add vectors/num/libm_acos.jsonl
manifest --add vectors/num/libm_tan.jsonl
manifest --add vectors/num/py_acos.jsonl
manifest --add vectors/num/py_degrees.jsonl
manifest --add vectors/num/py_isclose.jsonl
manifest --add vectors/num/py_radians.jsonl
manifest --add vectors/num/py_tan.jsonl
manifest --add vectors/num/recorded_fixture_ext.jsonl
```

`GATE_PREFIX=s2-p4-num- bash host/tools/kc_gate.sh G0 --track p4 --only 1` on `726a6e4` (job `s2-p4-num-g0-inputs`) printed exactly the expected sets, verified before this note was committed: the manifest section of the job output is

```
STALE third_party/klipper_libm/COPYRIGHT
STALE third_party/klipper_libm/MANIFEST.sha256
STALE vectors/num.sha256
UNKEYED third_party/klipper_libm/COPYING.LIB
UNKEYED third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/asincos.tbl
UNKEYED third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/branred.c
UNKEYED third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/branred.h
UNKEYED third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/dla.h
UNKEYED third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/e_asin.c
UNKEYED third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/mydefs.h
UNKEYED third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/powtwo.tbl
UNKEYED third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/root.tbl
UNKEYED third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/s_tan.c
UNKEYED third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/uasncs.h
UNKEYED third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/utan.h
UNKEYED third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64/utan.tbl
UNKEYED third_party/klipper_libm/glibc_fma/dla_fma.h
UNKEYED third_party/klipper_libm/glibc_fma/e_asin_fma.c
UNKEYED third_party/klipper_libm/glibc_fma/s_tan_fma.c
manifest: FAIL (19 problems)
manifest rc=3
```

and the stage lines `inputs setup_inputs --check: setup_inputs: ok (17 inputs) [ok]`, `inputs manifest --check [FAIL: manifest: FAIL (19 problems)]` (the expected FAIL: 3 STALE and 16 UNKEYED, nothing else), `inputs refs.sha256 holds 74 scenario keys [ok]` and `inputs kc_scn list: 74 scenario ids [ok]`.

Until `--add` and `--update` have run on the merged tree, the `inputs` manifest checks of G0, G4, G5, G6 and G7 FAIL.

## Final-review fixes (2026-12-11)

The commits of the plan 3 final review and of its residual wave on `s4-num` (`git log --oneline ee04b7d..HEAD`, after the sync `ee04b7d` `kc: sync stage2-core into s4-num`), one line each:

- `189238b` (final-review wave, comments and docs only): `VENDORED.md`'s musl part called `COPYRIGHT` a byte copy and `MANIFEST.sha256` equal to `sha256sum` of the musl clone, but NU.8 appended two lines to `COPYRIGHT` and the manifest also lists the `glibc/` and `glibc_fma/` files; the text now says which lines match the clone (with a `head -n -2` check of `COPYRIGHT`) and names `glibc_fma/` LGPL-2.1-or-later beside `glibc/`. The comments of `numstream.h` (the FMA twins abort until NU.10 and NU.11) and of `pynum.h`'s plan 3 block (`std::logic_error` stubs) now describe the built code. `COPYRIGHT` and `MANIFEST.sha256` are keyed and stay as they are.
- This note's commit (residual, comments and docs only): the file comments of `pynum.h` (the libm is the vendored musl set) and `kc_libm.h` (`kc_fma` and every `*_sse2` function are musl) now say musl v1.2.6 for pow, exp, log and `kc_fma` and glibc 2.39 for the tan and acos twins, because NU.8-NU.11 made those glibc code; neither header is keyed (`refs.sha256` names neither). The Frozen interfaces and Deviations lines above record the edit.

Counts at HEAD (unchanged; num's tests are in `kc_p1_tests`, none in `kc_p4_tests`): `pynum_` 34, `libm_` 6, `numstream_` 14; within `pynum_`: `pynum_angle_` 3, `pynum_isclose_` 3, `pynum_trig_` 11. Cluster job `s2-p4-num-rw-1` (Slurm 11063, `jogelab-vm`, on the tree of this commit): `--list` gives the same six counts (151 names in all), and `./kc_p1_tests pynum_`, `libm_` and `numstream_` print `34 passed, 0 failed, 0 skipped`, `6 passed, 0 failed, 0 skipped` and `14 passed, 0 failed, 0 skipped`.
