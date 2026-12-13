#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Gate G4 stage 1, the part that runs inside the noble job g4-inputs (POSIX sh, cwd $KC_SRC, KC_WORK and KC_INPUTS set by kc_noble.sh). Prints three
# labelled sections that g4_judge_inputs (g4.sh) reads: the scenario ids, the manifest check with its exit status, and one "missing <id> <file>"
# line for every reference file that is absent. Its failures are in the lines, so it always ends with exit 0.
ids=$KC_WORK/g4.ids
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
	for f in settings.jsonl objects.jsonl; do
		[ -f "host/test/kc/ref/$id/$f" ] || echo "missing $id $f"
	done
done
echo refs-end
exit 0
