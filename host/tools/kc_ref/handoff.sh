#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Publish the W1 virtual run as the hand-off of contract 6.2 (read by P1.19 and P10.4/P10.8):
#
#   sh host/tools/kc_ref/handoff.sh <out dir>        <out dir> holds w1/ (kc_ref.py --scenario .../w1.json --out <out dir>)
#
# Runs inside the noble sandbox (cwd = the worktree copy root, $KC_INPUTS set), through host/tools/kc_ref/kc_noble.sh. Copies into
# /shared/home/hpc/ratos-esp/kc/handoff/ (KC_HANDOFF overrides the directory, for tests):
#   w1.tape.jsonl w1.m.jsonl      the tape (contract 4.1) and the raw M channel (not canonical) of <out dir>/w1/
#   skr2.dict                     $KC_INPUTS/dict/skr2.dict
#   scenario/w1.json w1.gcode     host/test/kc/scenarios/w/
#   HANDOFF.sha256                sha256sum of those five files (relative names), then every file and both directories lose the write bit.
# A rerun first restores u+w on the directory and its files.
set -eu

[ $# -eq 1 ] || { echo "usage: handoff.sh <out dir>" >&2; exit 2; }
out=$1/w1
dst=${KC_HANDOFF:-/shared/home/hpc/ratos-esp/kc/handoff}
inputs=${KC_INPUTS:?KC_INPUTS is not set (run through kc_noble.sh)}
scn=host/test/kc/scenarios/w
for f in "$out/t.tape.jsonl" "$out/m.jsonl" "$inputs/dict/skr2.dict" "$scn/w1.json" "$scn/w1.gcode"; do
	[ -f "$f" ] || { echo "handoff: missing $f" >&2; exit 2; }
done

if [ -d "$dst" ]; then chmod -R u+w "$dst"; fi
mkdir -p "$dst/scenario"
cp "$out/t.tape.jsonl" "$dst/w1.tape.jsonl"
cp "$out/m.jsonl" "$dst/w1.m.jsonl"
cp "$inputs/dict/skr2.dict" "$dst/skr2.dict"
cp "$scn/w1.json" "$dst/scenario/w1.json"
cp "$scn/w1.gcode" "$dst/scenario/w1.gcode"
(cd "$dst" && sha256sum w1.tape.jsonl w1.m.jsonl skr2.dict scenario/w1.json scenario/w1.gcode > HANDOFF.sha256)
chmod a-w "$dst/w1.tape.jsonl" "$dst/w1.m.jsonl" "$dst/skr2.dict" "$dst/scenario/w1.json" "$dst/scenario/w1.gcode" "$dst/HANDOFF.sha256"
chmod a-w "$dst/scenario" "$dst"
echo "handoff: published 5 files to $dst"
