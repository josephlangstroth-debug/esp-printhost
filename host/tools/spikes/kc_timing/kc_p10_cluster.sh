#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Laptop driver of the P10 chip check (rsync, ssh, sbatch, poll; nothing is compiled or run here). Subcommands are added by the P10 tasks.
#
#   kc_p10_cluster.sh stage-chelper   make the chelper directory the PC build reads
#
# stage-chelper: prints "chelper: vendored" if host/third_party/klipper_chelper/itersolve.c exists (P1's directory), otherwise copies the
# 17 files of contract 2.4 from the stage2-groundwork Klipper checkout to host/test/kc/out/p10-chelper (gitignored by the out/ rule of
# host/test/kc/.gitignore) and prints "chelper: staged". host/cmake/kc/p10.cmake prefers the vendored directory. Idempotent.
set -euo pipefail

KT=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
ROOT=$(cd "$KT/../../../.." && pwd)
HOST=$ROOT/host
SRC=/home/joseph/klipper-esp32-full/stage2-groundwork/klipper-src/klippy/chelper
CH_FILES="itersolve.c itersolve.h trapq.c trapq.h stepcompress.c stepcompress.h kin_cartesian.c kin_extruder.c kin_shaper.c trdispatch.c msgblock.c msgblock.h list.h compiler.h serialqueue.h pyhelper.h pollreactor.h"

stage_chelper() {
	if [ -f "$HOST/third_party/klipper_chelper/itersolve.c" ]; then
		echo "chelper: vendored"
		return 0
	fi
	local dst=$HOST/test/kc/out/p10-chelper f
	mkdir -p "$dst"
	for f in $CH_FILES; do
		[ -f "$SRC/$f" ] || { echo "stage-chelper: missing $SRC/$f" >&2; return 1; }
		cp -f "$SRC/$f" "$dst/$f"
	done
	echo "chelper: staged"
}

case "${1:-}" in
	stage-chelper) stage_chelper ;;
	*) echo "usage: $0 stage-chelper" >&2; exit 2 ;;
esac
