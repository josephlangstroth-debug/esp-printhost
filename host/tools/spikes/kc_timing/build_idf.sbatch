#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Builds one ESP32-S3 chip image per scenario (Task P10.6), submitted by `kc_p10_cluster.sh image` with
#   --export=ALL,W=<work dir>,GP=<job prefix>   (the submit also overrides -J and -o)
# W holds src (the kc_timing tree), packs/<id>.kcp1, scenarios (one id per line), tree (the rsynced chelper directory); each scenario is built
# in /var/tmp/${GP}gch-img/<id> (a copy of src, the pack copied to main/scenario.kcp1, KC_P10_SCENARIO exported for main/CMakeLists.txt) and
# leaves W/out/<id>.bin, the merged flash image padded with 0xFF to 4 MiB. The checks are printed as `IMG <id> ...` lines that the laptop turns
# into table lines. ESP-IDF jobs run on jogewindows only (contract 6.3); the project copy lives in /var/tmp.
#SBATCH -J s2-p10-gch-img
#SBATCH -p fast
#SBATCH -w jogewindows
#SBATCH -c 8
#SBATCH --mem=6000
#SBATCH --time=00:30:00
set -u
: "${W:?}" "${GP:?}"
PROJ=kc_p10_image
FLASH=4194304
export IDF_COMPONENT_MANAGER=0
. /shared/home/hpc/ratos-esp/idf/env.sh   # not export.sh: see jogelab-idf-setup.sbatch
if [ -f "$W/tree/host/third_party/klipper_chelper/itersolve.c" ]; then
	export KC_CHELPER_DIR=$W/tree/host/third_party/klipper_chelper
else
	export KC_CHELPER_DIR=$W/tree/host/test/kc/out/p10-chelper
fi
NAMES="adddf3 subdf3 muldf3 divdf3 negdf2 eqdf2 nedf2 ltdf2 ledf2 gtdf2 gedf2 unorddf2 floatsidf floatunsidf floatdidf floatundidf fixdfsi fixdfdi fixunsdfdi fixunsdfsi"
echo "job ${SLURM_JOB_ID:-?} on $(hostname), start $(date)"
echo "chelper $KC_CHELPER_DIR"
mkdir -p "$W/out"
while read -r id; do
	[ -n "$id" ] || continue
	D=/var/tmp/${GP}gch-img/$id
	rm -f "$W/out/$id.bin"   # a failed build never leaves an earlier image behind
	rm -rf "$D"
	mkdir -p "$D"
	cp -r "$W/src/." "$D/"
	cp "$W/packs/$id.kcp1" "$D/main/scenario.kcp1"
	export KC_P10_SCENARIO=$id
	cd "$D" || exit 1
	T0=$(date +%s)
	rc=0
	{ idf.py -B build set-target esp32s3 && idf.py -B build build && idf.py -B build merge-bin -o "$D/merged.bin"; } < /dev/null > build.log 2>&1 || rc=$?
	echo "IMG $id build rc=$rc secs=$(( $(date +%s) - T0 ))"
	if [ "$rc" -ne 0 ]; then
		echo "BUILD-LOG $id"
		command grep -n -B2 -A8 -E 'error|undefined|Error' build.log | head -n 80
		echo "BUILD-LOG-END $id"
		continue
	fi
	ELF=build/$PROJ.elf
	cnt=$(xtensa-esp32s3-elf-nm "$ELF" | command grep -c ' T __wrap___')
	miss=""
	for n in $NAMES; do
		xtensa-esp32s3-elf-nm "$ELF" | command grep -q " T __wrap___$n\$" || miss="$miss${miss:+,}__wrap___$n"
	done
	echo "IMG $id wrap count=$cnt missing=${miss:-none}"
	rom=$(sed -n 's/^ *\(0x[0-9a-f]*\) *__adddf3 = 0x[0-9a-f]*$/\1/p' build/$PROJ.map | head -n 1)
	echo "IMG $id rom __adddf3=${rom:-none}"
	echo "IMG $id app=$(stat -c %s build/$PROJ.bin)"
	size=$(stat -c %s merged.bin)
	if [ "$size" -lt "$FLASH" ]; then
		head -c $((FLASH - size)) /dev/zero | tr '\0' '\377' >> merged.bin
	fi
	echo "IMG $id bytes=$(stat -c %s merged.bin)"
	cp merged.bin "$W/out/$id.bin.tmp" && mv -f "$W/out/$id.bin.tmp" "$W/out/$id.bin"
	cp "$ELF" "$W/out/$id.elf" || true   # kept for addr2line of a crash in a QEMU run (a panic backtrace names addresses only)
	cp sdkconfig "$W/out/$id.sdkconfig" || true   # the resolved configuration of the image, for the as-built note
	cd / && rm -rf "$D"
done < "$W/scenarios"
echo "IMG-DONE $(date)"
