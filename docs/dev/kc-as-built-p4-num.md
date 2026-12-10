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
