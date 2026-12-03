#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Run a flash image under Espressif QEMU (esp32s3), UART to a log, until a pattern appears or the time runs out.
#   run_qemu.sh <image.bin> <log> <timeout_s> <done-pattern>
# A copy of the image is padded to 4 MiB with 0xFF when smaller (<log>.img) and a per-run copy of the master eFuse image is made
# (<log>.efuse) and exported as QEMU_EFUSE before qemu-env.sh is sourced. QEMU starts in the background with the UART in <log>; the
# log is polled every 2 s for <done-pattern> (a grep -a pattern). Once it has appeared the script waits up to 5 s more for the fixed
# pattern KC_P10_DONE (or until QEMU exits), because the chip image prints KC_P10_STACK, KC_P10_PROBE, "trdispatch probe ok" and
# KC_P10_DONE after KC_P10_RESULTS; then it kills QEMU. The exit code depends only on the first pattern:
#   0 seen   124 not seen (timeout, or QEMU exited after printing something)   3 QEMU could not start
#   125 a second ROM boot banner (ESP-ROM:) appeared before the pattern: the image panicked or was reset and is booting again; QEMU is
#   killed at once so that a boot loop fails in seconds instead of at the timeout
set -u
[ $# -eq 4 ] || { echo "usage: run_qemu.sh <image.bin> <log> <timeout_s> <done-pattern>" >&2; exit 2; }
IMG=$1; LOG=$2; TMO=$3; PAT=$4
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
MASTER=/shared/home/hpc/ratos-esp/kc/qemu-efuse.bin
FLASH=$((4 * 1024 * 1024))
[ -f "$IMG" ] || { echo "run_qemu: no image $IMG" >&2; exit 3; }
[ -f "$MASTER" ] || { echo "run_qemu: no $MASTER (kc_p10_cluster.sh qemu-install writes it)" >&2; exit 3; }
PAD=$LOG.img
cp -f "$IMG" "$PAD"
size=$(stat -c %s "$PAD")
if [ "$size" -lt "$FLASH" ]; then
	head -c $((FLASH - size)) /dev/zero | tr '\000' '\377' >> "$PAD"
fi
export QEMU_EFUSE=$LOG.efuse
cp -f "$MASTER" "$QEMU_EFUSE"
# shellcheck source=qemu-env.sh
. "$HERE/qemu-env.sh"
command -v qemu-system-xtensa > /dev/null 2>&1 || { echo "run_qemu: qemu-system-xtensa not found in $Q" >&2; exit 3; }
: > "$LOG"
# shellcheck disable=SC2086
qemu-system-xtensa $QEMU_ARGS -drive "file=$PAD,if=mtd,format=raw" -serial "file:$LOG" < /dev/null > "$LOG.qemu" 2>&1 &
QPID=$!
rc=124
SECONDS=0
first=1
while [ "$SECONDS" -lt "$TMO" ]; do
	sleep 2
	if grep -aq -- "$PAT" "$LOG"; then rc=0; break; fi
	if [ "$(grep -ac '^ESP-ROM:' "$LOG")" -ge 2 ]; then rc=125; break; fi
	if ! kill -0 "$QPID" 2> /dev/null; then
		if [ "$first" = 1 ] && [ ! -s "$LOG" ]; then rc=3; fi
		break
	fi
	first=0
done
if [ "$rc" = 0 ]; then
	end=$((SECONDS + 5))
	while [ "$SECONDS" -lt "$end" ] && kill -0 "$QPID" 2> /dev/null && ! grep -aq 'KC_P10_DONE' "$LOG"; do sleep 1; done
fi
if kill -0 "$QPID" 2> /dev/null; then
	kill "$QPID" 2> /dev/null || true
	sleep 1
	kill -9 "$QPID" 2> /dev/null || true
fi
wait "$QPID" 2> /dev/null || true
if [ "$rc" = 3 ]; then echo "run_qemu: QEMU exited at once without output:" >&2; tail -n 5 "$LOG.qemu" >&2; fi
exit "$rc"
