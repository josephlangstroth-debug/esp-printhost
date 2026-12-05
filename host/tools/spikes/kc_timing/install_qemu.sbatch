#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Installs Espressif QEMU for the P10 chip check on jogewindows, by hand and by pinned hash (idf_tools.py is not used: its tools.json names the
# 9.0.0 package, which has no ESP32-S3 PSRAM). Submitted only by `kc_p10_cluster.sh qemu-install`. This is the one place of plan 1 that downloads,
# and it ran once, approved by the owner on 2026-12-03 and done by hand by the controller; a rerun is a download and needs the owner's yes again.
# Package: project espressif/qemu, release esp-develop-9.2.2-20261109, file qemu-xtensa-softmmu-esp_develop_9.2.2_20261109-x86_64-linux-gnu.tar.xz,
# GPL-2.0-only, 16,006,136 bytes, sha256 fbc3bffa9fa71192847969a627a584aabe2e86d85bed4902a096ff06c2b8a815 (the GitHub digest of the asset, also
# listed in the release file qemu-esp_develop_9.2.2_20261109-checksum.sha256, which is fetched and compared too). The archive unpacks to
# qemu/bin/qemu-system-xtensa and is moved to $IDF_TOOLS_PATH/tools/qemu-xtensa/esp_develop_9.2.2_20261109/ (the QEMU_PKG of qemu-env.sh).
# Everything is skipped when that binary already exists, which is the state of the cluster. The 9.0.0 package may still sit beside it, unused.
#SBATCH -J s2-p10-gch-qemu-install
#SBATCH -p fast
#SBATCH -w jogewindows
#SBATCH -c 2
#SBATCH --mem=3000
#SBATCH --time=00:25:00
#SBATCH -o /shared/home/hpc/ratos-esp/logs/slurm-%j.out
set -eu
S=/shared/home/hpc/ratos-esp
. "$S/idf/env.sh"   # not export.sh: see jogelab-idf-setup.sbatch
PKG=esp_develop_9.2.2_20261109
REL=esp-develop-9.2.2-20261109
FILE=qemu-xtensa-softmmu-$PKG-x86_64-linux-gnu.tar.xz
SUMS=qemu-$PKG-checksum.sha256
URL=https://github.com/espressif/qemu/releases/download/$REL
SHA=fbc3bffa9fa71192847969a627a584aabe2e86d85bed4902a096ff06c2b8a815
SIZE=16006136
DEST=$IDF_TOOLS_PATH/tools/qemu-xtensa/$PKG
DL=$S/kc/dl/qemu-9.2.2-20261109
find_bin() { find "$DEST" -name qemu-system-xtensa -type f 2> /dev/null | head -n 1 || true; }
fetch() {   # <url> <file>
	if command -v curl > /dev/null 2>&1; then curl -fL --retry 3 -o "$2" "$1"; else wget -O "$2" "$1"; fi
}
echo "job $SLURM_JOB_ID on $(hostname), start $(date)"
mkdir -p "$S/kc"
BIN=$(find_bin)
if [ -n "$BIN" ]; then
	echo "qemu already installed: $BIN (download skipped)"
else
	mkdir -p "$DL"
	fetch "$URL/$FILE" "$DL/$FILE"
	fetch "$URL/$SUMS" "$DL/$SUMS"
	got=$(sha256sum "$DL/$FILE" | cut -d' ' -f1)
	gsz=$(stat -c %s "$DL/$FILE")
	echo "sha256 $got size $gsz"
	if [ "$got" != "$SHA" ] || [ "$gsz" != "$SIZE" ]; then
		echo "PIN MISMATCH: want sha256 $SHA size $SIZE"
		exit 1
	fi
	grep -F "$SHA" "$DL/$SUMS" | grep -qF "$FILE" || { echo "PIN MISMATCH: $SUMS does not list $SHA for $FILE"; exit 1; }
	echo "pin ok (archive and release checksum file agree)"
	if tar -tJf "$DL/$FILE" | grep -qE '^/|(^|/)\.\.(/|$)'; then echo "the archive has an absolute or .. path"; exit 1; fi
	TMP=$DEST.partial.$$
	rm -rf "$TMP"
	mkdir -p "$TMP"
	tar -xJf "$DL/$FILE" -C "$TMP"
	mkdir -p "$(dirname "$DEST")"
	mv "$TMP" "$DEST"
	BIN=$(find_bin)
fi
[ -n "$BIN" ] || { echo "no qemu-system-xtensa under $DEST"; exit 1; }
echo "QEMU_BIN_DIR $(dirname "$BIN")"
# the master eFuse image: the default_efuse bytes of QEMU_TARGETS['esp32s3'] in IDF's qemu_ext.py, written once
if [ ! -s "$S/kc/qemu-efuse.bin" ]; then
	python3 -c "import sys; sys.path.insert(0, sys.argv[1] + '/tools'); from idf_py_actions.qemu_ext import QEMU_TARGETS; open(sys.argv[2], 'wb').write(QEMU_TARGETS['esp32s3'].default_efuse)" "$IDF_PATH" "$S/kc/qemu-efuse.bin"
fi
echo "efuse master $(stat -c %s "$S/kc/qemu-efuse.bin") bytes"
LIB=$(dirname "$(dirname "$BIN")")/lib
echo "--- ldd $BIN (LD_LIBRARY_PATH=$LIB)"
LD_LIBRARY_PATH=$LIB ldd "$BIN" || true
echo "--- version (it cannot run on this node: libSDL2 and libslirp are missing here, so only KP qemu on mini-s proves the install)"
LD_LIBRARY_PATH=$LIB "$BIN" --version 2>&1 | head -n 1 || true
echo "INSTALL-DONE $(date)"
