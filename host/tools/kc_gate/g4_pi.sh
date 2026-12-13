#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Gate G4 stage 4, the part that runs inside the noble job g4-pi (POSIX sh, cwd $KC_SRC, KC_WORK and KC_INPUTS set by kc_noble.sh). Builds the private
# home of every scenario, one after another (/home/pi is the job's single private home, so each build replaces the one before) and keeps a copy of
# it as $KC_WORK/out/pi/<id>. Prints "pi <id> rc=<n>" per scenario, where n is the exit status of kc_ref.py; a scenario that exited 0 without
# printing "kc_ref: private home built for <id>", or whose copy failed, is reported as rc=1. Failures are in the lines: it always ends with exit 0.
rm -rf "$KC_WORK/out/pi"
mkdir -p "$KC_WORK/out/pi"
for f in $(find host/test/kc/scenarios -type f -name '*.json' | LC_ALL=C sort); do
	id=$(basename "$f" .json)
	log=$KC_WORK/pi-$id.log
	python host/tools/kc_ref/kc_ref.py --scenario "$f" --pi-only --inputs "$KC_INPUTS" > "$log" 2>&1
	rc=$?
	if [ "$rc" -eq 0 ]; then
		if grep -Fxq "kc_ref: private home built for $id" "$log" && cp -a /home/pi "$KC_WORK/out/pi/$id"; then
			:
		else
			rc=1
		fi
	fi
	echo "pi $id rc=$rc"
	[ "$rc" -eq 0 ] || tail -n 3 "$log" | sed "s/^/pidetail $id /"
done
exit 0
