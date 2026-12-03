#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Installs Espressif QEMU for the P10 chip check on jogewindows. Submitted only by `kc_p10_cluster.sh qemu-install` (the one place of
# plan 1 that downloads, after Joseph's yes): project espressif/qemu, esp_develop_9.0.0_20240606 (tag esp-develop-9.0.0-20240606),
# GPL-2.0-only, 13,611,248 bytes, sha256 071d117c44a6e9a1bc8664ab63b592d3e17ceb779119dcb46c59571a4a7a88c9 (the value of the cluster's
# tools.json). Skipped when qemu-system-xtensa of that package already exists under $IDF_TOOLS_PATH/tools/qemu-xtensa.
# Since P10.7 fix round 1 (Dec 3 2026) the QEMU the runs use is the controller-installed esp_develop_9.2.2_20261109 named in qemu-env.sh (8 MB octal PSRAM);
# this script only records and repeats the 9.0.0 install, which stays on disk unused, and its find_bin looks only inside the 9.0.0 package directory.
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
FILE=qemu-xtensa-softmmu-esp_develop_9.0.0_20240606-x86_64-linux-gnu.tar.xz
SHA=071d117c44a6e9a1bc8664ab63b592d3e17ceb779119dcb46c59571a4a7a88c9
SIZE=13611248
find_bin() { find "$IDF_TOOLS_PATH/tools/qemu-xtensa/esp_develop_9.0.0_20240606" -name qemu-system-xtensa -type f 2> /dev/null | head -n 1 || true; }
echo "job $SLURM_JOB_ID on $(hostname), start $(date)"
mkdir -p "$S/kc"
BIN=$(find_bin)
if [ -n "$BIN" ]; then
	echo "qemu already installed: $BIN (download skipped)"
else
	python3 "$IDF_PATH/tools/idf_tools.py" --non-interactive install qemu-xtensa
	D=$IDF_TOOLS_PATH/dist/$FILE
	[ -f "$D" ] || { echo "no $D after the install"; exit 1; }
	got=$(sha256sum "$D" | cut -d' ' -f1)
	gsz=$(stat -c %s "$D")
	echo "sha256 $got size $gsz"
	if [ "$got" != "$SHA" ] || [ "$gsz" != "$SIZE" ]; then
		echo "PIN MISMATCH: want sha256 $SHA size $SIZE"
		exit 1
	fi
	echo "pin ok"
	BIN=$(find_bin)
fi
[ -n "$BIN" ] || { echo "no qemu-system-xtensa under $IDF_TOOLS_PATH/tools/qemu-xtensa"; exit 1; }
echo "QEMU_BIN_DIR $(dirname "$BIN")"
# the master eFuse image: the default_efuse bytes of QEMU_TARGETS['esp32s3'] in IDF's qemu_ext.py, written once
if [ ! -s "$S/kc/qemu-efuse.bin" ]; then
	python3 -c "import sys; sys.path.insert(0, sys.argv[1] + '/tools'); from idf_py_actions.qemu_ext import QEMU_TARGETS; open(sys.argv[2], 'wb').write(QEMU_TARGETS['esp32s3'].default_efuse)" "$IDF_PATH" "$S/kc/qemu-efuse.bin"
fi
echo "efuse master $(stat -c %s "$S/kc/qemu-efuse.bin") bytes"
LIB=$(dirname "$(dirname "$BIN")")/lib
echo "--- ldd $BIN (LD_LIBRARY_PATH=$LIB)"
LD_LIBRARY_PATH=$LIB ldd "$BIN" || true
echo "--- version"
LD_LIBRARY_PATH=$LIB "$BIN" --version | head -n 1 || true
echo "INSTALL-DONE $(date)"
