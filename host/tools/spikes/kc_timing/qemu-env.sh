# SPDX-License-Identifier: GPL-3.0-only
# Sourced (never executed) by run_qemu.sh and the QEMU jobs of kc_p10_cluster.sh: puts Espressif QEMU on PATH and defines QEMU_ARGS.
#
# QEMU_EFUSE must name a writable per-run copy of /shared/home/hpc/ratos-esp/kc/qemu-efuse.bin and be exported BEFORE this file is
# sourced: QEMU_ARGS is double-quoted, so ${QEMU_EFUSE} is expanded here, at source time (run_qemu.sh makes the copy next to its log).
#
# QEMU_ARGS is the target entry of ESP-IDF's idf_py_actions/qemu_ext.py:103-137 (-M esp32s3; its strap_mode=0x07 global is left out, see below) plus what IDF's own
# launch adds at qemu_ext.py:270-273: the eFuse image drive with its -global driver line (without it QEMU boots with all-zero eFuses)
# and the timer-group wdt_disable (without it the emulated watchdog can reset a slow emulated run, so a long replay could boot-loop
# where the smoke image did not). -monitor none keeps a backgrounded QEMU from waiting on stdin; the caller redirects the UART.
#
# Strap mode (Task P10.5 Step 3 fallback 1): with -global driver=esp32s3.gpio,property=strap_mode,value=0x07 the probe image did not boot on
# mini-s (ROM printed "boot:0x7 (UART0_BOOT)" then "wait uart0 download" and stopped); without it the ROM reports boot:0x4 (SPI_FLASH_BOOT)
# and the image runs (the form of docs/TIERS.md:122). The eFuse drive pair stays (fallback 2 was not needed).
#
# Watchdog (Task P10.7): QEMU 9.0.0 has no class "timer.esp32s3.timg" (IDF's qemu_ext.py line names it, and QEMU answers "invalid class
# name"), because the esp32s3 machine instantiates the esp32c3 timer-group device twice (/machine/soc/timg0 and timg1, type
# timer.esp32c3.timg, found with qom-list-types and "info qom-tree" on mini-s). That type has the bool property wdt_disable
# (device-list-properties), so the global below names timer.esp32c3.timg and is accepted without a warning. The RTC watchdog
# (misc.esp32s3.rtc_cntl) has no property to set. run_qemu.sh's caller checks that the chip log holds one boot banner and no reset.
#
# Package: Espressif QEMU esp_develop_9.0.0_20240606 (qemu-xtensa-softmmu-...-x86_64-linux-gnu.tar.xz, sha256 071d117c...a88c9),
# installed by `kc_p10_cluster.sh qemu-install` through idf_tools.py. Q is its bin directory (found by the install job).
# Libraries beyond the package's own lib/ (Task P10.5 Step 4, only after Joseph's yes) go to the qemu-libs directory below.
Q=/shared/home/hpc/ratos-esp/idf/tools/tools/qemu-xtensa/esp_develop_9.0.0_20240606/qemu/bin
KC_QEMU_LIBS=/shared/home/hpc/ratos-esp/kc/qemu-libs

: "${QEMU_EFUSE:?qemu-env.sh: export QEMU_EFUSE (a per-run copy of qemu-efuse.bin) before sourcing}"
PATH="$Q:$PATH"
LD_LIBRARY_PATH="$(dirname "$Q")/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
if [ -d "$KC_QEMU_LIBS" ]; then LD_LIBRARY_PATH="$KC_QEMU_LIBS:$LD_LIBRARY_PATH"; fi
export PATH LD_LIBRARY_PATH
QEMU_ARGS="-M esp32s3 -nographic -net none -monitor none -drive file=${QEMU_EFUSE},if=none,format=raw,id=efuse -global driver=nvram.esp32c3.efuse,property=drive,value=efuse -global driver=timer.esp32c3.timg,property=wdt_disable,value=true"
