#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# One-time install of ESP-IDF v5.4.1 and the ESP32-S3 toolchain on the jogelab cluster, so the
# firmware is built on jogewindows (16 threads) instead of the 2-core laptop. No sudo: everything
# goes under /shared/home/hpc/ratos-esp/idf. Safe to run again (each step is skipped when done).
#   sbatch host/tools/jogelab-idf-setup.sbatch       (jogelab-fw-build.sh --setup does this)
#SBATCH -J ratos-idf-setup
#SBATCH -p fast
#SBATCH -w jogewindows
#SBATCH -c 8
#SBATCH --mem=8000
#SBATCH --time=01:00:00
#SBATCH -o /shared/home/hpc/ratos-esp/logs/slurm-%j.out
set -eu
ROOT=/shared/home/hpc/ratos-esp/idf
IDF_VERSION=v5.4.1
IDF_COMMIT=4c2820d377d1375e787bcef612f0c32c1427d183   # the commit the laptop's build used
export IDF_PATH=$ROOT/esp-idf-$IDF_VERSION
export IDF_TOOLS_PATH=$ROOT/tools
mkdir -p "$ROOT" "$IDF_TOOLS_PATH"
echo "job $SLURM_JOB_ID on $(hostname), python $(python3 --version 2>&1), start $(date)"

if [ ! -f "$IDF_PATH/.ratos-clone-ok" ]; then
	rm -rf "$IDF_PATH"
	git clone -q --depth 1 -b "$IDF_VERSION" --recursive --shallow-submodules -j 8 \
		https://github.com/espressif/esp-idf.git "$IDF_PATH"
	[ "$(git -C "$IDF_PATH" rev-parse HEAD)" = "$IDF_COMMIT" ] || { echo "unexpected ESP-IDF commit"; exit 1; }
	touch "$IDF_PATH/.ratos-clone-ok"
fi
echo "esp-idf: $(git -C "$IDF_PATH" rev-parse --short HEAD), $(du -sh "$IDF_PATH" | cut -f1)"

# The compilers and build tools, without openocd: its binary needs libusb, which the node does not
# have, and it is only for debugging over JTAG. ESP-IDF's export.sh refuses to activate when any
# default tool is missing, so the build job does not source it; it sources env.sh (written below),
# which sets the same variables export.sh would.
python3 "$IDF_PATH/tools/idf_tools.py" --non-interactive install \
	xtensa-esp-elf riscv32-esp-elf esp32ulp-elf esp-rom-elfs cmake ninja
# the Python environment ESP-IDF's build scripts run in
python3 "$IDF_PATH/tools/idf_tools.py" --non-interactive install-python-env
echo "tools: $(du -sh "$IDF_TOOLS_PATH" | cut -f1)"

one() { ls -d $1 2>/dev/null | sort | tail -1; }   # newest installed version of a tool
PYENV=$(one "$IDF_TOOLS_PATH/python_env/idf5.4_py*_env")
XT=$(one "$IDF_TOOLS_PATH/tools/xtensa-esp-elf/*/xtensa-esp-elf/bin")
RV=$(one "$IDF_TOOLS_PATH/tools/riscv32-esp-elf/*/riscv32-esp-elf/bin")
ULP=$(one "$IDF_TOOLS_PATH/tools/esp32ulp-elf/*/esp32ulp-elf/bin")
CM=$(one "$IDF_TOOLS_PATH/tools/cmake/*/bin")
NJ=$(one "$IDF_TOOLS_PATH/tools/ninja/*")
ROM=$(one "$IDF_TOOLS_PATH/tools/esp-rom-elfs/*")
for d in "$PYENV" "$XT" "$RV" "$ULP" "$CM" "$NJ" "$ROM"; do [ -d "$d" ] || { echo "missing tool directory"; exit 1; }; done
cat > "$ROOT/env.sh" <<ENVEOF
# Written by jogelab-idf-setup.sbatch. Source this instead of ESP-IDF's export.sh (see that script).
export IDF_PATH=$IDF_PATH
export IDF_TOOLS_PATH=$IDF_TOOLS_PATH
export IDF_PYTHON_ENV_PATH=$PYENV
export ESP_ROM_ELF_DIR=$ROM/
export ESP_IDF_VERSION=5.4
export PATH=$PYENV/bin:$XT:$RV:$ULP:$CM:$NJ:$IDF_PATH/tools:\$PATH
ENVEOF
bash -c ". $ROOT/env.sh && idf.py --version && xtensa-esp32s3-elf-gcc --version | head -1 && cmake --version | head -1 && echo ninja \$(ninja --version)"
echo "SETUP-OK $(date)"
