# klipper_chelper: vendored Klipper chelper sources

Source: Rat-OS/klipper, `klippy/chelper/`, pinned commit `2817b348e23c779b68ae5f27f2b9b9af8cfcf0da` (short `2817b348`).
The files were copied unchanged from the laptop copy `stage2-groundwork/klipper-src/klippy/chelper/`, which is byte-identical to the
pinned clone on the jogelab cluster (`/shared/home/hpc/ratos-esp/skr2fw/klipper-src/klippy/chelper/`); `MANIFEST.sha256` holds the
sha256 of each file and equals `sha256sum` of the same file in that clone.
Vendored files (17): `itersolve.{c,h}`, `trapq.{c,h}`, `stepcompress.{c,h}`, `kin_cartesian.c`, `kin_extruder.c`, `kin_shaper.c`,
`trdispatch.c`, `msgblock.{c,h}`, `list.h`, `compiler.h`, `serialqueue.h`, `pyhelper.h`, `pollreactor.h`. `COPYING` is the GPLv3 text from
the root of the same clone (the chelper directory has none). `serialqueue.h`, `pyhelper.h` and `pollreactor.h` are here only for their
declarations and constants (`PR_NEVER`, used by `trdispatch.c`); `msgblock.{c,h}` is needed by `serialqueue.h` and `stepcompress.c`.

## Licence

Klipper is distributed under the GNU GPL version 3 (`COPYING`). Each vendored `.c` file keeps its own line "This file may be
distributed under the terms of the GNU GPLv3 license." The headers carry no licence line upstream; they are covered by the same GPLv3
(`COPYING`), as part of the same upstream source tree.

## Not vendored

`serialqueue.c`, `pollreactor.c`, `pyhelper.c` (replaced by the first-party shim, `src/kc/shim/`) and the other kinematics sources
`kin_corexy.c`, `kin_corexz.c`, `kin_delta.c`, `kin_deltesian.c`, `kin_idex.c`, `kin_polar.c`, `kin_rotary_delta.c`, `kin_winch.c`
(not used by the printers in scope). Copying any of them later needs a `MANIFEST.sha256` line each.

## Patches

None. The files are byte copies. The build flags that the vendored C needs (`-std=gnu99 -Wno-error -ffp-contract=off`, `-mfpmath=sse
-msse2` on x86) are set on the target `ph_kc_chelper` in `host/cmake/kc/p1.cmake`, not in the sources.
