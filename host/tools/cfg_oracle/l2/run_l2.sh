#!/bin/bash
# L2 spike (plan task 3 step 5): run REAL klippy.py (Rat-OS/klipper at the pin) over a chain of the corpus in batch mode and
# print printer.configfile.settings as JSON. SPDX-License-Identifier: GPL-3.0-only
#   run_l2.sh [chain-name]       default: baseline; the JSON lands in host/test/cfg/golden/l2/<name>.json (gitignored)
# Works in /shared/home/hpc/ratos-esp/cfgl2/ on the cluster (own directory), srun on jogelab-vm (x86, gcc, python3; the
# venv is built from wheels in /tmp there). Uploads: klippy/ of the pin (fetched with gh api, cached in the scratch
# directory), skr2-firmware/klipper.dict, the chain, l2_dump.py. Nothing RatOS leaves the laptop except to the cluster.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
HOST=$(cd "$HERE/../../.." && pwd)
CHAIN=${1:-baseline}
NODE=${L2_NODE:-jogelab-vm}
W=/shared/home/hpc/ratos-esp/cfgl2
PIN=2817b348e23c779b68ae5f27f2b9b9af8cfcf0da
DICT=${L2_DICT:-$HOME/klipper-esp32-full/skr2-firmware/klipper.dict}
CACHE=${TMPDIR:-/tmp}/cfgl2-klippy-$PIN
if [ ! -d "$CACHE/klippy" ]; then
	mkdir -p "$CACHE.tmp"
	gh api "repos/Rat-OS/klipper/tarball/$PIN" > "$CACHE.tmp/k.tgz"
	tar xzf "$CACHE.tmp/k.tgz" -C "$CACHE.tmp" --wildcards '*/klippy/*' '*/scripts/klippy-requirements.txt'
	mkdir -p "$CACHE"; mv "$CACHE.tmp"/*/klippy "$CACHE/klippy"; mv "$CACHE.tmp"/*/scripts "$CACHE/scripts"; rm -rf "$CACHE.tmp"
fi
CHAINDIR=$HOST/test/cfg/ref/chains/$CHAIN
[ -d "$CHAINDIR" ] || { echo "no chain $CHAINDIR (make_corpus.py --update)"; exit 2; }
ssh jogelab "mkdir -p $W/chains"
scp -q "$DICT" "jogelab:$W/klipper.dict"
scp -q "$HERE/l2_dump.py" "$HERE/l2_node.sh" "jogelab:$W/"
ssh jogelab "mkdir -p $W/ratos-klippy"
tar cf - -C "$HOST/test/cfg/ref/tree/klippy" --exclude='*.csv' . | ssh jogelab "tar xf - -C $W/ratos-klippy"
tar cf - -C "$CACHE" klippy scripts | ssh jogelab "tar xf - -C $W"
tar cf - -C "$HOST/test/cfg/ref/chains" "$CHAIN" | ssh jogelab "rm -rf $W/chains/$CHAIN && tar xf - -C $W/chains"
ssh jogelab "srun -p fast -w $NODE -c 2 --mem=1500 -t 10 bash $W/l2_node.sh $W $CHAIN" | tee "${TMPDIR:-/tmp}/l2-$CHAIN.out"
mkdir -p "$HOST/test/cfg/golden/l2"
scp -q "jogelab:$W/run-$CHAIN/l2-settings.json" "$HOST/test/cfg/golden/l2/$CHAIN.json" 2>/dev/null && echo "wrote $HOST/test/cfg/golden/l2/$CHAIN.json" || echo "no settings file (klippy did not reach ready)"
