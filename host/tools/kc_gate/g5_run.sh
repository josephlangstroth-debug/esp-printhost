#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Gates G5-G7: the kc_run --mode run part of the stages run, fuzz and sanitizers, the part that runs inside a jogelab-test.sh job (POSIX sh, cwd the
# build directory of the job, HOSTSRC the host/ directory of the job's source copy). Plan 3 contract 8.2 rows 6, 8, 9 and 4.6; g4_run.sh is the pattern.
#   g5_run.sh <exe> <out root> <inputs> <plain root|-> <channels|-> <each|one|shard> <pi path|-> <spec>...
# A spec is a scenario id (its file <id>.json found below $HOSTSRC/test/kc/scenarios, the first in bytewise order) or a directory whose *.json are
# all run (bytewise order); a spec that is neither prints nothing (the judge's count then fails). The private home of an id: each = <pi path>/<id>,
# one = <pi path>, shard = <directory of the scenario file>/../ref/pi/<id>. Per id it clears <out root>/<id> (only that directory: the fuzz shards
# share one out root) and runs
#   <exe> --mode run --scenario <file> --inputs <inputs> --pi <home> --out <out root>/<id> [--channels <channels>]
# (no --channels when <channels> is "-"), stdout and stderr to <out root>/<id>.log. Prints "inputs <inputs>" first, then per id:
#   run <id> rc=<n> <last line of the log>
#   expect <id> <end>     the scenario's expect.end ("-" when the file holds none)
#   san <id> <n>          the number of log lines holding AddressSanitizer or "runtime error:"
#   same <id> <n>         only when <plain root> is not "-": the number of the files s.jsonl and t.tape.jsonl of <out root>/<id> that differ from
#                         <plain root>/<id>, a file present on one side only counting as different; -1 when <plain root>/<id> is absent
# An unknown home mode gives each id the run line "run <id> rc=2 g5_run: unknown home mode <mode>" and runs nothing. Failures are in the lines, so it
# always ends with exit 0 (gx_judge_run and the sanitizer and fuzz judges of g5_lib.sh read them).
EXE=$1
OUT=$2
INPUTS=$3
PLAIN=$4
CH=$5
MODE=$6
PI=$7
shift 7
echo "inputs $INPUTS"
mkdir -p "$OUT"
SCN=$HOSTSRC/test/kc/scenarios
NL='
'
files=
for spec in "$@"; do
	if [ -d "$spec" ]; then
		files="$files$(find "$spec" -maxdepth 1 -type f -name '*.json' | LC_ALL=C sort)$NL"
	else
		f=$(find "$SCN" -type f -name "$spec.json" | LC_ALL=C sort | head -n 1)
		[ -z "$f" ] || files="$files$f$NL"
	fi
done
for f in $files; do
	id=$(basename "$f" .json)
	case $MODE in
		each) home=$PI/$id ;;
		one) home=$PI ;;
		shard) home=$(dirname "$f")/../ref/pi/$id ;;
		*)
			echo "run $id rc=2 g5_run: unknown home mode $MODE"
			continue
			;;
	esac
	rm -rf "${OUT:?}/$id"
	mkdir -p "$OUT/$id"
	if [ "$CH" = - ]; then
		"$EXE" --mode run --scenario "$f" --inputs "$INPUTS" --pi "$home" --out "$OUT/$id" > "$OUT/$id.log" 2>&1 < /dev/null
	else
		"$EXE" --mode run --scenario "$f" --inputs "$INPUTS" --pi "$home" --out "$OUT/$id" --channels "$CH" > "$OUT/$id.log" 2>&1 < /dev/null
	fi
	rc=$?
	echo "run $id rc=$rc $(tail -n 1 "$OUT/$id.log")"
	end=$(sed -n 's/.*"expect"[[:space:]]*:[[:space:]]*{[^}]*"end"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p' "$f" | head -n 1)
	echo "expect $id ${end:--}"
	echo "san $id $(grep -c -E 'AddressSanitizer|runtime error:' "$OUT/$id.log")"
	[ "$PLAIN" = - ] && continue
	if [ -d "$PLAIN/$id" ]; then
		d=0
		for name in s.jsonl t.tape.jsonl; do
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
