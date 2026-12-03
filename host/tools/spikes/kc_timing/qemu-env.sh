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
# PSRAM (Task P10.7 fix round 1): "-m 8M -global driver=ssi_psram,property=is_octal,value=true" gives the ESP32-S3 machine 8 MB of OCTAL PSRAM
# (device ssi_psram: properties is_octal and size_mbytes; -m sets the size). The chip images are built with CONFIG_SPIRAM_MODE_OCT and the
# 80 MHz PSRAM speed (see sdkconfig.defaults) and print "Found 8MB PSRAM device" at boot. QEMU 9.0.0 had no ESP32-S3 PSRAM at all
# ("PSRAM ID read error"), which is why the version below changed. The image that has no PSRAM configured (the KP qemu smoke image) runs
# unchanged with the device present.
#
# Strap mode (Task P10.5 Step 3 fallback 1): with -global driver=esp32s3.gpio,property=strap_mode,value=0x07 the probe image did not boot on
# mini-s (ROM printed "boot:0x7 (UART0_BOOT)" then "wait uart0 download" and stopped); without it the ROM reports boot:0x4 (SPI_FLASH_BOOT)
# and the image runs (the form of docs/TIERS.md:122). The eFuse drive pair stays (fallback 2 was not needed). Controller ruling: strap_mode stays dropped.
#
# Class names of the two globals (Task P10.7 and fix round 1). QEMU 9.0.0 had no "timer.esp32s3.timg" and no "nvram.esp32s3.efuse" (IDF's
# qemu_ext.py names the s3 timer, and 9.0.0 answered "invalid class name"): its esp32s3 machine instantiated the esp32c3 devices, so the globals
# named timer.esp32c3.timg and nvram.esp32c3.efuse (found with qom-list-types and "info qom-tree" on mini-s). QEMU 9.2.2 renamed them: `-device
# <name>,help` on mini-s finds nvram.esp32s3.efuse (property drive) and timer.esp32s3.timg (property wdt_disable) and says "Device
# 'timer.esp32c3.timg' not found" / "Device 'nvram.esp32c3.efuse' not found" for the old names; with the old names the first 9.2.2 run printed
# "warning: global ... has invalid class name" twice (in <log>.qemu) and neither the eFuse drive nor wdt_disable took effect. The names below are
# the 9.2.2 ones, accepted without a warning. The RTC watchdog (misc.esp32s3.rtc_cntl) has no property to set. run_qemu.sh's caller checks that the chip
# log holds one boot banner and no reset.
#
# Package: Espressif QEMU esp-develop-9.2.2-20261109 (version string "QEMU emulator version 9.2.2 (esp_develop_9.2.2_20261109)"), sha256
# fbc3bffa9fa71192847969a627a584aabe2e86d85bed4902a096ff06c2b8a815 of the release archive (checked by the controller against the GitHub digest and the
# release checksum file), unpacked by the controller to the directory below (not by idf_tools.py). Owner-approved switch of Dec 3 2026;
# the 9.0.0 package (esp_develop_9.0.0_20240606, installed earlier through idf_tools.py) may stay on disk, unused, and the QEMU
# jobs never search for a binary: they use Q only. `kc_p10_cluster.sh qemu-install` installs this 9.2.2 package by the hash above (skipped while it exists). Libraries beyond the package's own lib/ go to the qemu-libs directory below.
QEMU_PKG=esp_develop_9.2.2_20261109
Q=/shared/home/hpc/ratos-esp/idf/tools/tools/qemu-xtensa/$QEMU_PKG/qemu/bin
KC_QEMU_LIBS=/shared/home/hpc/ratos-esp/kc/qemu-libs

: "${QEMU_EFUSE:?qemu-env.sh: export QEMU_EFUSE (a per-run copy of qemu-efuse.bin) before sourcing}"
PATH="$Q:$PATH"
LD_LIBRARY_PATH="$(dirname "$Q")/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
if [ -d "$KC_QEMU_LIBS" ]; then LD_LIBRARY_PATH="$KC_QEMU_LIBS:$LD_LIBRARY_PATH"; fi
export PATH LD_LIBRARY_PATH
QEMU_ARGS="-M esp32s3 -m 8M -global driver=ssi_psram,property=is_octal,value=true -nographic -net none -monitor none -drive file=${QEMU_EFUSE},if=none,format=raw,id=efuse -global driver=nvram.esp32s3.efuse,property=drive,value=efuse -global driver=timer.esp32s3.timg,property=wdt_disable,value=true"
