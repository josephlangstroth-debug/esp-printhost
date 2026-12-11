#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Stage 4 (pi) of G5, G6 and G7, the part that runs inside the noble job g<n>-pi (POSIX sh, cwd $KC_SRC, KC_WORK and KC_INPUTS set by kc_noble.sh;
# plan 3 contract 8.2 row 4, 8.3). Usage: sh g5_pi.sh <moves|-> <id>... Builds the private home of every scenario id, one after another (/home/pi
# is the job's single private home, so each build replaces the one before) and keeps a copy of it as $KC_WORK/out/pi/<id>; for "moves" it first
# builds the home "fuzz" of the moves family from the one scenario that kc_fuzz_moves.py --seeds 1-1 writes into $KC_WORK/fz1 (bare1, no autosave:
# the home of every moves program, contract 5.6) and keeps it as $KC_WORK/out/pi/fuzz. Prints "pi <id> rc=<n>" per home (and "pi fuzz rc=<n>"),
# where n is the exit status of kc_ref.py; a home whose build exited 0 without printing "kc_ref: private home built for <scenario id>", or whose copy
# failed, is reported as rc=1, with the last three log lines as "pidetail <id> ..." under a failing line. Failures are in the lines: it always ends
# with exit 0 (a usage error is exit 2).
fam=${1:-}
case $fam in
	moves | -) shift ;;
	*) echo "usage: g5_pi.sh <moves|-> <id>..."; exit 2 ;;
esac
rm -rf "$KC_WORK/out/pi"
mkdir -p "$KC_WORK/out/pi"

# pi_one <home> <scenario file>: build the private home of the scenario, keep it as out/pi/<home>, print its "pi" line
pi_one() {
	sid=$(basename "$2" .json)
	log=$KC_WORK/pi-$1.log
	python host/tools/kc_ref/kc_ref.py --scenario "$2" --pi-only --inputs "$KC_INPUTS" > "$log" 2>&1
	rc=$?
	if [ "$rc" -eq 0 ]; then
		if grep -Fxq "kc_ref: private home built for $sid" "$log" && cp -a /home/pi "$KC_WORK/out/pi/$1"; then
			:
		else
			rc=1
		fi
	fi
	echo "pi $1 rc=$rc"
	[ "$rc" -eq 0 ] || tail -n 3 "$log" | sed "s/^/pidetail $1 /"
}

if [ "$fam" = moves ]; then
	rm -rf "$KC_WORK/fz1"
	mkdir -p "$KC_WORK/fz1"
	python host/tools/kc_ref/kc_fuzz_moves.py --seeds 1-1 --out "$KC_WORK/fz1" > "$KC_WORK/pi-fuzz-gen.log" 2>&1
	rc=$?
	n=$(find "$KC_WORK/fz1" -type f -name '*.json' | wc -l | tr -d ' ')
	if [ "$rc" -eq 0 ] && [ "$n" -eq 1 ]; then
		pi_one fuzz "$(find "$KC_WORK/fz1" -type f -name '*.json')"
	else
		[ "$rc" -ne 0 ] || rc=1
		echo "pi fuzz rc=$rc"
		echo "pidetail fuzz kc_fuzz_moves.py --seeds 1-1 exit $rc, $n scenario files"
		tail -n 2 "$KC_WORK/pi-fuzz-gen.log" | sed 's/^/pidetail fuzz /'
	fi
fi
for id in "$@"; do
	f=$(find host/test/kc/scenarios -type f -name "$id.json" | LC_ALL=C sort | head -n 1)
	if [ -z "$f" ]; then
		echo "pi $id rc=1"
		echo "pidetail $id no scenario file $id.json"
		continue
	fi
	pi_one "$id" "$f"
done
exit 0
