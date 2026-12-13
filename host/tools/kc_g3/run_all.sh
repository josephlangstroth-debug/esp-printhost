#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# G3 driver (contract 4.6). The py mode runs inside the noble sandbox; the cpp mode (see run_cpp below) needs no Python.
#   sh host/tools/kc_g3/run_all.sh py <outdir> <nseeds>
#   sh host/tools/kc_g3/run_all.sh cpp <exe> <tracesdir> <goldendir>
# Runs the 20 hand-written traces (--fakepipe 1), the t11 real-pipe comparison and the rerun determinism check, then the generated
# traces g1..g<nseeds> (g3_gen.py SEED, each run under `timeout 20`, then rerun). Writes <outdir>/<name>.out for the 20 traces,
# <outdir>/gen_traces.tar.gz (the generated g<seed>.trace, seed order) and <outdir>/gen.sha256 (`<sha256>  g<seed>.out`, seed order).
# Scratch files live in <outdir>/scratch.<pid>, removed at the end. The last line printed is
#   g3 python <T> traces, <N> seeds, <F> failures, <E> events
# F counts failed items: a hand-written trace whose run exits non-zero, a generated seed that fails or times out, every output that differs
# between a run and its rerun, and t11 when its fake-pipe and real-pipe outputs differ. Exit 1 exactly when F > 0.
# Klipper directory: ${KC_KLIPPY:-$KC_INPUTS/klipper/klippy} (KC_KLIPPY is the only override).
usage() {
	echo "usage: run_all.sh py <outdir> <nseeds>" >&2
	echo "       run_all.sh cpp <exe> <tracesdir> <goldendir>" >&2
	exit 2
}

# cpp mode (POSIX sh, busybox-safe; no Python): runs the C++ interpreter <exe> on the 20 hand-written traces of <tracesdir>, writing
# <goldendir>/<name>.cpp.out and comparing it byte for byte with <goldendir>/<name>.out (from the py mode), then unpacks
# <goldendir>/gen_traces.tar.gz into a temporary directory, runs every g<seed>.trace listed in <goldendir>/gen.sha256 and compares the sha256
# of each output with that line. Last line: `g3 cpp 20 traces equal, <N> generated equal, 0 differences`; on any difference up to 10 names are
# printed as `g3 cpp DIFFERENT: <names>` and the exit status is 1 (also when an exe run fails, a golden file is missing, or the counts are wrong).
run_cpp() {
	EXE=$1
	TD=$2
	GD=$3
	[ -x "$EXE" ] || { echo "run_all.sh: $EXE is not executable" >&2; exit 2; }
	[ -d "$TD" ] || { echo "run_all.sh: $TD is not a directory" >&2; exit 2; }
	[ -d "$GD" ] || { echo "run_all.sh: $GD is not a directory" >&2; exit 2; }
	TO=
	if command -v timeout > /dev/null 2>&1; then TO="timeout 60"; fi
	W=$(mktemp -d "${TMPDIR:-/tmp}/g3cpp.XXXXXX") || exit 2
	trap 'rm -rf "$W"' EXIT
	BAD=$W/bad
	: > "$BAD"
	NT=0
	NE=0
	for f in "$TD"/*.trace; do
		[ -f "$f" ] || continue
		b=$(basename "$f" .trace)
		NT=$((NT + 1))
		if $TO "$EXE" "$f" --out "$GD/$b.cpp.out" 2> "$W/err" && cmp -s "$GD/$b.out" "$GD/$b.cpp.out"; then
			NE=$((NE + 1))
		else
			echo "$b" >> "$BAD"
		fi
	done
	if [ $NT -ne 20 ]; then
		echo "expected-20-traces-found-$NT" >> "$BAD"
	fi
	mkdir "$W/gen" || exit 2
	if ! tar -xzf "$GD/gen_traces.tar.gz" -C "$W/gen"; then
		echo "gen_traces.tar.gz" >> "$BAD"
	fi
	NG=0
	NL=0
	while read -r sum name; do
		[ -n "$name" ] || continue
		NL=$((NL + 1))
		g=${name%.out}
		got=$($TO "$EXE" "$W/gen/$g.trace" 2> /dev/null | sha256sum | cut -d' ' -f1)
		if [ -f "$W/gen/$g.trace" ] && [ "$got" = "$sum" ]; then
			NG=$((NG + 1))
		else
			echo "$g" >> "$BAD"
		fi
	done < "$GD/gen.sha256"
	NX=$(ls "$W/gen" | wc -l)
	if [ "$NX" -ne "$NL" ]; then
		echo "gen-traces-$NX-sha256-lines-$NL" >> "$BAD"
	fi
	if [ -s "$BAD" ]; then
		echo "g3 cpp DIFFERENT: $(head -n 10 "$BAD" | tr '\n' ' ' | sed 's/ $//')"
		exit 1
	fi
	echo "g3 cpp $NE traces equal, $NG generated equal, 0 differences"
	exit 0
}
if [ "${1:-}" = cpp ]; then
	[ $# -eq 4 ] || usage
	run_cpp "$2" "$3" "$4"
fi
[ $# -eq 3 ] && [ "$1" = py ] || usage
case $3 in '' | *[!0-9]*) usage ;; esac
OUT=$2
N=$3
KL=${KC_KLIPPY:-}
if [ -z "$KL" ]; then
	[ -n "${KC_INPUTS:-}" ] || { echo "run_all.sh: neither KC_KLIPPY nor KC_INPUTS is set" >&2; exit 2; }
	KL=$KC_INPUTS/klipper/klippy
fi
D=$(cd "$(dirname "$0")" && pwd)
TR=$D/../../test/kc/reactor/traces
PY=python
mkdir -p "$OUT" || exit 2
S=$OUT/scratch.$$
mkdir -p "$S/gen" || exit 2
trap 'rm -rf "$S"' EXIT

$PY -c "import sys, greenlet; print('python', sys.version.split()[0], 'greenlet', greenlet.__version__)" || true
F=0
NT=0
for f in "$TR"/*.trace; do
	b=$(basename "$f" .trace)
	NT=$((NT + 1))
	timeout 60 $PY "$D/g3_trace.py" --klippy "$KL" --fakepipe 1 "$f" > "$OUT/$b.out" 2> "$S/$b.err"
	rc=$?
	echo "$b exit=$rc lines=$(wc -l < "$OUT/$b.out")"
	if [ $rc -ne 0 ]; then
		F=$((F + 1))
		echo "FAIL $b rc=$rc: $(tail -n 1 "$S/$b.err")"
	fi
	timeout 60 $PY "$D/g3_trace.py" --klippy "$KL" --fakepipe 1 "$f" > "$S/$b.rerun" 2> /dev/null
	if ! cmp -s "$OUT/$b.out" "$S/$b.rerun"; then
		F=$((F + 1))
		echo "NONDETERMINISTIC $b"
	fi
done
if [ $NT -ne 20 ]; then
	F=$((F + 1))
	echo "FAIL expected 20 traces, found $NT"
fi

t11=$TR/t11_async.trace
timeout 60 $PY "$D/g3_trace.py" --klippy "$KL" --fakepipe 0 "$t11" > "$S/t11_realpipe.out" 2> "$S/t11_realpipe.err"
rc=$?
if [ $rc -ne 0 ] || ! cmp -s "$OUT/t11_async.out" "$S/t11_realpipe.out"; then
	F=$((F + 1))
	echo "FAIL t11 fakepipe != realpipe (real-pipe rc=$rc)"
else
	echo "t11 fakepipe==realpipe"
fi

E=0
: > "$OUT/gen.sha256"
: > "$S/list"
seed=1
while [ $seed -le "$N" ]; do
	g=$S/gen/g$seed
	echo "g$seed.trace" >> "$S/list"
	if ! $PY "$D/g3_gen.py" $seed > "$g.trace" 2> "$g.err"; then
		F=$((F + 1))
		echo "seed $seed: generator failed: $(tail -n 1 "$g.err")"
	fi
	timeout 20 $PY "$D/g3_trace.py" --klippy "$KL" "$g.trace" > "$g.out" 2> "$g.err"
	rc=$?
	if [ $rc -ne 0 ]; then
		F=$((F + 1))
		echo "seed $seed rc=$rc: $(tail -n 1 "$g.err")"
	else
		timeout 20 $PY "$D/g3_trace.py" --klippy "$KL" "$g.trace" > "$g.rerun" 2> /dev/null
		if ! cmp -s "$g.out" "$g.rerun"; then
			F=$((F + 1))
			echo "NONDETERMINISTIC seed $seed"
		fi
	fi
	E=$((E + $(wc -l < "$g.out")))
	echo "$(sha256sum < "$g.out" | cut -d' ' -f1)  g$seed.out" >> "$OUT/gen.sha256"
	rm -f "$g.rerun" "$g.err"
	seed=$((seed + 1))
done
if tar --owner=0 --group=0 --numeric-owner --mtime=@0 -cf "$S/gen.tar" -C "$S/gen" -T "$S/list" && gzip -n < "$S/gen.tar" > "$OUT/gen_traces.tar.gz"; then
	:
else
	F=$((F + 1))
	echo "FAIL could not write gen_traces.tar.gz"
fi

echo "g3 python $NT traces, $N seeds, $F failures, $E events"
[ $F -eq 0 ] || exit 1
exit 0
