#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The batch runner of the fuzz families (contract 5.6): references of many generated programs in ONE noble job, run serially.
#
#   sh host/tools/kc_ref/kc_fuzz_ref.sh <moves|surf> [--raw] <first> <last> <out-dir>
#
# Runs inside a kc_noble.sh job (cwd = the copy root; KC_WORK and KC_INPUTS set). The generator (kc_fuzz_moves.py or kc_fuzz_surf.py)
# writes the programs of the kept-list indexes <first>..<last> (--seeds; with --raw the raw seeds, --raw-seeds, T0.9's screen only) into
# $KC_WORK/progs; then, per program and one after another (kc_ref.py rebuilds the private home /home/pi on every run):
#   1. python host/tools/kc_ref/kc_ref.py --scenario <f> --out <out-dir> --inputs "$KC_INPUTS" --channels m,k,s,e,t
#   2. python host/tools/kc_cmp/kc_chan.py normalise --dir <out-dir>/<id> --dict $KC_INPUTS/dict/skr2.dict (after a kc_ref exit 0)
#   3. surf only: cp -a /home/pi <out-dir>/pi/<id> (the program's own autosave block is in that home; kc_run --mode run reads --pi)
# and prints `RESULT <id> rc=<n> end=<end> ms=<n> pi=<ok|->`: rc is kc_ref's exit code, or normalise's when kc_ref exited 0 and normalise
# did not; end is meta.json's `end` (`-` when there is none); pi is ok only for surf after a successful copy. The output of steps 1 and 2
# goes to $KC_WORK/fuzzlog/<id>.log (its last lines are echoed to stderr, indented, for a program whose rc is not 0). The last line is
# `TOTAL ms=<n> programs=<n>`. Exit 0 when every rc is 0, 1 otherwise, 2 for a usage error or a generator failure.
set -u

usage() {
	echo "usage: sh kc_fuzz_ref.sh <moves|surf> [--raw] <first> <last> <out-dir>" >&2
	exit 2
}

[ $# -ge 1 ] || usage
FAM=$1
shift
case $FAM in
	moves) GEN=kc_fuzz_moves.py ;;
	surf) GEN=kc_fuzz_surf.py ;;
	*) usage ;;
esac
SEL=--seeds
if [ $# -ge 1 ] && [ "$1" = --raw ]; then
	SEL=--raw-seeds
	shift
fi
[ $# -eq 3 ] || usage
FIRST=$1
LAST=$2
OUT=$3
case $FIRST in "" | *[!0-9]*) usage ;; esac
case $LAST in "" | *[!0-9]*) usage ;; esac
[ "$FIRST" -ge 1 ] && [ "$FIRST" -le "$LAST" ] || usage
[ -n "$OUT" ] || usage
if [ -z "${KC_WORK:-}" ] || [ -z "${KC_INPUTS:-}" ]; then
	echo "kc_fuzz_ref: KC_WORK and KC_INPUTS must be set (run inside kc_noble.sh)" >&2
	exit 2
fi

now_ms() { echo $(($(date +%s%N) / 1000000)); }

PROGS=$KC_WORK/progs
LOGS=$KC_WORK/fuzzlog
rm -rf "$PROGS" "$LOGS"
mkdir -p "$PROGS" "$LOGS" "$OUT" || exit 2
python host/tools/kc_ref/$GEN $SEL "$FIRST-$LAST" --out "$PROGS" || {
	echo "kc_fuzz_ref: $GEN $SEL $FIRST-$LAST failed" >&2
	exit 2
}

t_all=$(now_ms)
n=0
bad=0
for f in $(ls "$PROGS"/*.json | LC_ALL=C sort); do
	id=$(basename "$f" .json)
	log=$LOGS/$id.log
	t0=$(now_ms)
	rm -rf "${OUT:?}/$id"
	python host/tools/kc_ref/kc_ref.py --scenario "$f" --out "$OUT" --inputs "$KC_INPUTS" --channels m,k,s,e,t > "$log" 2>&1
	rc=$?
	if [ "$rc" -eq 0 ]; then
		python host/tools/kc_cmp/kc_chan.py normalise --dir "$OUT/$id" --dict "$KC_INPUTS/dict/skr2.dict" >> "$log" 2>&1
		rc=$?
	fi
	end=-
	if [ -f "$OUT/$id/meta.json" ]; then
		end=$(python -c "import json, sys; e = json.load(open(sys.argv[1])).get(\"end\"); print(e if e else \"-\")" "$OUT/$id/meta.json" 2>/dev/null) || end=-
		[ -n "$end" ] || end=-
	fi
	pi=-
	if [ "$FAM" = surf ]; then
		mkdir -p "$OUT/pi" && rm -rf "$OUT/pi/$id" && cp -a /home/pi "$OUT/pi/$id" && pi=ok
	fi
	if [ "$rc" -ne 0 ]; then
		bad=$((bad + 1))
		tail -n 5 "$log" | sed 's/^/    /' >&2
	fi
	echo "RESULT $id rc=$rc end=$end ms=$(($(now_ms) - t0)) pi=$pi"
	n=$((n + 1))
done
echo "TOTAL ms=$(($(now_ms) - t_all)) programs=$n"
[ "$bad" -eq 0 ]
