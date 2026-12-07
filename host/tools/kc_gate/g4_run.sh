#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Gate G4 stage 5 and the kc_run part of stage 9, the part that runs inside a jogelab-test.sh job (POSIX sh, cwd the build directory of the job,
# HOSTSRC the host/ directory of the job's source copy).
#   g4_run.sh <kc_run exe> <out dir> <pi root> <inputs dir> <plain out dir or -> <ids|all>...
# Clears and recreates <out dir>, then runs <exe> once per scenario (the word "all": every scenario file below $HOSTSRC/test/kc/scenarios in bytewise
# order; otherwise the named ids) on the private home <pi root>/<id>, writing <out dir>/<id> and <out dir>/<id>.log (stdout and stderr). Prints
# "inputs <dir>" first, then per scenario:
#   run <id> rc=<n> <last line of the log>
#   san <id> <n>          the number of log lines holding AddressSanitizer or "runtime error:"
#   same <id> <n>         only when <plain out dir> is not "-": the number of channel files (e k m m2 settings objects, .jsonl, and meta.json) of
#                         <out dir>/<id> that differ from <plain out dir>/<id>, a file present on one side only counting as different; -1 when
#                         <plain out dir>/<id> is absent
# Failures are in the lines, so it always ends with exit 0 (g4_judge_run and g4_judge_san_run in g4.sh read them).
EXE=$1
OUT=$2
PI=$3
INPUTS=$4
PLAIN=$5
shift 5
echo "inputs $INPUTS"
rm -rf "${OUT:?}"
mkdir -p "$OUT"
SCN=$HOSTSRC/test/kc/scenarios
if [ "$1" = all ]; then
	files=$(find "$SCN" -type f -name '*.json' | LC_ALL=C sort)
else
	files=
	for id in "$@"; do
		f=$(find "$SCN" -type f -name "$id.json" | LC_ALL=C sort | head -n 1)
		files="$files${f:-$SCN/$id.json}
"
	done
fi
for f in $files; do
	id=$(basename "$f" .json)
	if [ ! -f "$f" ]; then
		echo "run $id rc=2 g4_run: no scenario file $id.json"
		continue
	fi
	mkdir -p "$OUT/$id"
	"$EXE" --scenario "$f" --inputs "$INPUTS" --pi "$PI/$id" --out "$OUT/$id" > "$OUT/$id.log" 2>&1
	rc=$?
	echo "run $id rc=$rc $(tail -n 1 "$OUT/$id.log")"
	echo "san $id $(grep -c -E 'AddressSanitizer|runtime error:' "$OUT/$id.log")"
	[ "$PLAIN" = - ] && continue
	if [ -d "$PLAIN/$id" ]; then
		d=0
		for name in e.jsonl k.jsonl m.jsonl m2.jsonl settings.jsonl objects.jsonl meta.json; do
			a=$OUT/$id/$name
			b=$PLAIN/$id/$name
			if [ -f "$a" ] && [ -f "$b" ]; then
				cmp -s "$a" "$b" || d=$((d + 1))
			elif [ -f "$a" ] || [ -f "$b" ]; then
				d=$((d + 1))
			fi
		done
		echo "same $id $d"
	else
		echo "same $id -1"
	fi
done
exit 0
