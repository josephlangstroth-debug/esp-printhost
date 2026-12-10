#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Stage 1 (inputs) of G5, G6 and G7, the part that runs inside the noble job g<n>-inputs (POSIX sh, cwd $KC_SRC, KC_WORK and KC_INPUTS set by
# kc_noble.sh; plan 3 contract 8.2 row 1, 8.3, 5.6). Usage: sh g5_inputs.sh <moves|surf|->. Prints the labelled sections that gx_judge_inputs
# (g5_lib.sh) reads: the scenario ids; the manifest check with its exit status; one "missing <id> <file>" line for every absent reference file of
# s.jsonl, t.tape.jsonl, settings.jsonl and objects.jsonl; and for a family "check rc=<n> <last line of kc_fuzz_<family>.py --check>" and
# "dropped n=<lines> sha=<sha256>" of the --list-dropped text (n=- sha=- when --list-dropped exits non-zero, so that it never matches the pin).
# Its failures are in the lines, so it always ends with exit 0 (a usage error is exit 2).
fam=${1:-}
case $fam in
	moves | surf | -) ;;
	*) echo "usage: g5_inputs.sh <moves|surf|->"; exit 2 ;;
esac
ids=$KC_WORK/inputs.ids
python host/tools/kc_ref/kc_scn.py list host/test/kc/scenarios > "$ids"
echo ids-begin
cat "$ids"
echo ids-end
echo manifest-begin
python host/tools/kc_cmp/kc_cmp.py manifest --check --inputs "$KC_INPUTS"
echo "manifest rc=$?"
echo manifest-end
echo refs-begin
for id in $(cat "$ids"); do
	for f in s.jsonl t.tape.jsonl settings.jsonl objects.jsonl; do
		[ -f "host/test/kc/ref/$id/$f" ] || echo "missing $id $f"
	done
done
echo refs-end
if [ "$fam" != - ]; then
	gen=host/tools/kc_ref/kc_fuzz_$fam.py
	echo fuzz-begin
	python "$gen" --check > "$KC_WORK/fuzz-check.log" 2>&1
	rc=$?
	echo "check rc=$rc $(tail -n 1 "$KC_WORK/fuzz-check.log")"
	python "$gen" --list-dropped > "$KC_WORK/fuzz-dropped.txt" 2> "$KC_WORK/fuzz-dropped.err"
	rc=$?
	if [ "$rc" -eq 0 ]; then
		echo "dropped n=$(wc -l < "$KC_WORK/fuzz-dropped.txt" | tr -d ' ') sha=$(sha256sum < "$KC_WORK/fuzz-dropped.txt" | cut -d ' ' -f 1)"
	else
		echo "dropped n=- sha=- rc=$rc"
	fi
	echo fuzz-end
fi
exit 0
