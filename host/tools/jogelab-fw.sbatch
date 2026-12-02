#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Builds the ESP32-S3 firmware (SKIPPER tier, on-chip Klipper MCU included) on the jogelab cluster.
# Submitted by host/tools/jogelab-fw-build.sh, which copies the sources to
# /shared/home/hpc/ratos-esp/fw/<NAME>/src first. ESP-IDF comes from jogelab-idf-setup.sbatch.
# Same two passes as build_full_klipper.sh: the Klipper MCU's compile-time request table is
# extracted from the first pass's objects, then compiled in.
# Output: /shared/home/hpc/ratos-esp/fw/<NAME>/out/ (app image, merged image, bootloader,
# partition table, sdkconfig, klipper.dict, size report).
#SBATCH -J ratos-fw
#SBATCH -p fast
#SBATCH -w jogewindows
#SBATCH -c 16
#SBATCH --mem=14000
#SBATCH --time=00:40:00
#SBATCH -o /shared/home/hpc/ratos-esp/logs/slurm-%j.out
set -eu
S=/shared/home/hpc/ratos-esp
NAME=${NAME:-main}
TIER=${TIER:-skipper}
IDF_PATH=$S/idf/esp-idf-v5.4.1
export IDF_COMPONENT_MANAGER=0      # every component is local: no downloads during the build
W=/var/tmp/ratos-esp-fw-$NAME   # on disk: /tmp on the node is a 12 GB tmpfs (RAM)
rm -rf /tmp/ratos-esp-fw-* 2>/dev/null || true
B=$W/build-$TIER
echo "job $SLURM_JOB_ID on $(hostname), $(nproc) cpus, name=$NAME tier=$TIER, start $(date)"
[ -f "$IDF_PATH/.ratos-clone-ok" ] && [ -f "$S/idf/env.sh" ] || { echo "ESP-IDF is not installed: run jogelab-fw-build.sh --setup"; exit 1; }
mkdir -p "$W/src" "$S/fw/$NAME/out"
# copied with timestamps so the build in /tmp stays incremental between jobs
cp -r --preserve=timestamps "$S/fw/$NAME/src/." "$W/src/"
. "$S/idf/env.sh"   # not ESP-IDF's export.sh: see jogelab-idf-setup.sbatch
cd "$W/src/firmware/esp32s3"
T0=$(date +%s)
if [ ! -f "$B/sdkconfig" ]; then
	idf.py -B "$B" -DSF_TIER="$TIER" set-target esp32s3 > "$W/set-target.log" 2>&1 || { tail -40 "$W/set-target.log"; exit 1; }
fi
echo "=== pass 1"
idf.py -B "$B" -DSF_TIER="$TIER" build > "$W/pass1.log" 2>&1 || { grep -n -A6 'error:\|FAILED:\|undefined reference' "$W/pass1.log" | head -80; exit 1; }
echo "=== pass 2"
touch "$B/esp-idf/klipper/compile_time_request.c"
idf.py -B "$B" -DSF_TIER="$TIER" build > "$W/pass2.log" 2>&1 || { grep -n -A6 'error:\|FAILED:\|undefined reference' "$W/pass2.log" | head -80; exit 1; }
grep -c 'warning:' "$W/pass1.log" | sed 's/^/warnings in pass 1: /'
idf.py -B "$B" -DSF_TIER="$TIER" merge-bin -o merged-esp32s3.bin > "$W/merge.log" 2>&1 || { tail -20 "$W/merge.log"; exit 1; }
echo "=== build ok in $(( $(date +%s) - T0 )) s"
O=$S/fw/$NAME/out
rm -rf "$O"; mkdir -p "$O"
cp "$B/skipper_flipper_esp32s3.bin" "$B/merged-esp32s3.bin" "$B/ota_data_initial.bin" "$B/sdkconfig" "$B/flasher_args.json" "$O/"
cp "$B/bootloader/bootloader.bin" "$B/partition_table/partition-table.bin" "$O/"
cp "$B/esp-idf/klipper/klipper.dict" "$O/onchip-klipper.dict" 2>/dev/null || true
idf.py -B "$B" size > "$O/size.txt" 2>&1 || true
python3 "$IDF_PATH/components/partition_table/gen_esp32part.py" "$B/partition_table/partition-table.bin" > "$O/partitions.txt" 2>&1 || true
(cd "$O" && sha256sum *.bin > SHA256SUMS && ls -l *.bin)
tail -12 "$O/size.txt"
echo "JOB-OK $(date)"
