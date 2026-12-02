#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Negative runs of the gate's own strictness (post-merge fixes C1 and C2): each deliberately wrong input must be REJECTED by cfg_diff.
# Runs on a cluster node in the build dir:   sh $HOSTSRC/tools/cfg_oracle/gate_negative.sh ./cfg_diff $HOSTSRC/test/cfg
# Prints `gate negatives: ok (<n> checks)` or the failed checks and `gate negatives: FAIL`. Writes only to a mktemp directory.
CD=${1:?cfg_diff binary}; D=${2:?test/cfg dir}
T=$(mktemp -d) || exit 2
trap 'rm -rf "$T"' EXIT
fail=0; n=0
check() {  # description, condition result (0 = the wrong input was rejected)
	n=$((n + 1))
	[ "$2" = 0 ] || { echo "NOT REJECTED: $1"; fail=$((fail + 1)); }
}

# C1: a reader vector set with one more host-refused case. G1 wants exactly the committed number (2). (No fuzz directory in the fixture: the G2 and G3
# lines then fail on their counts, which is irrelevant here and keeps this run short.)
V=$D/vectors/reader
id=$("$CD" reader "$V/parser.jsonl" "$V/include.jsonl" "$V/autosave.jsonl" | sed -n 's/^\([^:]*\): host-refused .*/\1/p' | head -1)
[ -n "$id" ] || { echo "no host-refused vector found"; exit 2; }
mkdir -p "$T/cfg/vectors/reader"
for x in golden ref fuzz-seeds; do [ -e "$D/$x" ] && ln -s "$D/$x" "$T/cfg/$x"; done
ln -s "$D/vectors/unit" "$T/cfg/vectors/unit"
for f in include autosave; do ln -s "$V/$f.jsonl" "$T/cfg/vectors/reader/$f.jsonl"; done
cp "$V/parser.jsonl" "$T/cfg/vectors/reader/parser.jsonl"
for f in parser include autosave; do grep -F "\"id\":\"$id\"" "$V/$f.jsonl" | sed "s/\"id\":\"$id\"/\"id\":\"${id}_again\"/" >> "$T/cfg/vectors/reader/parser.jsonl"; done
mkdir -p "$T/ratos"; ln -s "$D/../ratos/pack" "$T/ratos/pack" 2>/dev/null
out=$("$CD" gate "$T/cfg" 2>&1)
echo "$out" | grep -q 'G1 reader vectors .*FAIL: .*host-refused exactly 2' ; check "a third host-refused reader vector" $?
echo "$out" | grep -q 'G1 reader vectors .*host-refused=3' ; check "the third refusal is counted" $?

# C2: the real classes' specs and errors in <name>.tracker.json are compared, not only the tracker
M=$D/golden/macros; C=$D/ref/chains/baseline
"$CD" macros "$M/baseline.json" "$C" /printer.cfg "$M/baseline.tracker.json" > "$T/base.out" 2>&1
[ $? = 0 ] || { echo "the unmodified baseline does not compare equal:"; tail -5 "$T/base.out"; fail=$((fail + 1)); }
python3 -I - "$M/baseline.tracker.json" "$T" <<'PY'
import json, sys
t = json.load(open(sys.argv[1]))
t['specs']['macros'][0]['gcode'] += ' ; changed'
json.dump(t, open(sys.argv[2] + '/specs.json', 'w'))
t = json.load(open(sys.argv[1]))
t['specs']['delayed'][0]['initial_duration'] += 1.0
json.dump(t, open(sys.argv[2] + '/delayed.json', 'w'))
t = json.load(open(sys.argv[1]))
t['errors'] = ["Option 'x' in section 'gcode_macro y' must be specified"]
json.dump(t, open(sys.argv[2] + '/errors.json', 'w'))
PY
"$CD" macros "$M/baseline.json" "$C" /printer.cfg "$T/specs.json" > "$T/o1" 2>&1; [ $? != 0 ] && grep -q 'real classes' "$T/o1"; check "a changed macro gcode in the real classes' specs" $?
"$CD" macros "$M/baseline.json" "$C" /printer.cfg "$T/delayed.json" > "$T/o2" 2>&1; [ $? != 0 ] && grep -q 'real classes' "$T/o2"; check "a changed delayed_gcode initial_duration" $?
"$CD" macros "$M/baseline.json" "$C" /printer.cfg "$T/errors.json" > "$T/o3" 2>&1; [ $? != 0 ] && grep -q 'errors:' "$T/o3"; check "a config error the real classes report and the host does not" $?

if [ $fail = 0 ]; then echo "gate negatives: ok ($n checks)"; else echo "gate negatives: FAIL ($fail of $n)"; exit 1; fi
