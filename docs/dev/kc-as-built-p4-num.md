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
