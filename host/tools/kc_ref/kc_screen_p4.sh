#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The scenario screen of plan 3 (contract 9 T0.8 item 5, Changes 10 and 81): five checks of the references of the plan 3 scenarios.
#
#   sh host/tools/kc_ref/kc_screen_p4.sh <ref-root> <scenarios-root> [<id>...]
#   sh host/tools/kc_ref/kc_screen_p4.sh --selftest
#
# Runs inside a kc_noble.sh job (cwd = the copy root; python is the sandbox's). <ref-root>/<id> is a reference directory (kc_ref_all.sh
# output), <scenarios-root>/<m|h|p|c|w>/<id>.json and <id>.gcode the scenario. Without ids it screens the 42 plan 3 ids found in the scenario
# directories: m21-m40, every h id and every p id. Per id, in this order:
#   S1  meta.json `end` equals the scenario's expect.end
#   S2  no line of <id>.gcode starts with a word of the never-list (contract 5.6 as T0.8 item 3 applies it to the corpus)
#   S3  eof_restart: k.jsonl holds no text that starts "!! "; error_exit: its "!! " texts are printed (none is a failure)
#   S4  the labels of e.jsonl after config_end (comm -13 of `kc_cmp.py labels --cut config` and the same without --cut) are printed; a label
#       that names a heater, a TMC driver, a delayed_gcode or a macro owner (a plan 4 owner, D10) fails
#   S5  p ids only (m and h ids have nothing to check): a program without BED_MESH_CALIBRATE (p01) must have a first k row
#       "// Result is z=<v>" with v == "%.6f" % evaluate(spec, 100.0, 100.0); otherwise the S record of the first BED_MESH_CALIBRATE (lowest i)
#       holds bed_mesh.probed_matrix (5 x 5, floats as {"f": <hex>}) whose entries, sorted, equal the sorted round(evaluate(spec, x, y) - 1.2, 6)
#       over the nozzle positions (40 + 40 i, 30 + 40 j); a flat surface (p02) gives a constant matrix, every other family a matrix that is not
#       constant. A scenario whose config.autosave sets bed_mesh zero_reference_position (p11; it must be "100, 100", inside the mesh) expects
#       round((z_ij - 1.2) - (z_c - 1.2), 6) with z_c = evaluate(spec, 120.0, 110.0), compared entry by entry with a tolerance of 2e-6, and the
#       entry of node (100, 100) within 2e-6 of 0 (Klipper subtracts calc_z(100, 100) after building the mesh: bed_mesh.py:815-820, 1455-1465).
# Output: one line "screen <id> <S> ok" or "screen <id> <S> [FAIL: <what>]" per check, "screen <id> S3 text: <text>" and
# "screen <id> S4 label: <label>" lines, then "screen S4 union: <label>" for every label of the union and "screen: <n> ids, <f> failed checks".
# Exit 0 when every check passed, 1 otherwise, 2 for a usage error. --selftest screens a fixture tree written with printf (one good id per
# kind, one id per defect) and ends "screen selftest: ok".
set -u

HERE=$(cd "$(dirname "$0")" && pwd)
SELF=$HERE/kc_screen_p4.sh
CMP=$HERE/../kc_cmp/kc_cmp.py
NEVER="M104 M109 M105 M112 RESTART FIRMWARE_RESTART SAVE_CONFIG TURN_OFF_HEATERS TEMPERATURE_WAIT QUERY_ADC PID_CALIBRATE SET_HEATER_TEMPERATURE TUNING_TOWER MANUAL_PROBE Z_ENDSTOP_CALIBRATE Z_OFFSET_APPLY_ENDSTOP"
PLAN4_OWNER='[Hh]eater|ControlBangBang|ControlPID|TMC|[Tt]mc[0-9_]|[Dd]elayed_?[Gg]code|[Mm]acro'

usage() {
	echo "usage: sh kc_screen_p4.sh <ref-root> <scenarios-root> [<id>...] | --selftest" >&2
	exit 2
}

# write_helper <path>: the Python side of S1, S3 and S5 (double quotes only)
write_helper() {
	cat > "$1" <<"PY"
import json
import os
import sys

HERE, CHECK, SID, SCN, REF = sys.argv[1:6]
sys.path.insert(0, HERE)
import surface  # noqa: E402

Z_OFFSET = 1.2                                   # bare_mesh.kcfg [probe] z_offset
MESH_X = [40.0 + 40.0 * i for i in range(5)]     # nozzle x of the mesh nodes 20..180: node - x_offset (-20)
MESH_Y = [30.0 + 40.0 * j for j in range(5)]     # nozzle y: node - y_offset (-10)
ZREF_NOZZLE = (120.0, 110.0)                     # the nozzle position of node (100, 100)
TOL = 2e-6


def say(what):
    print("screen %s %s %s" % (SID, CHECK, what))


def fail(what):
    say("[FAIL: %s]" % what)
    sys.exit(1)


def jsonl(name):
    path = os.path.join(REF, name)
    if not os.path.isfile(path):
        fail("no %s" % name)
    with open(path, "rb") as f:
        return [json.loads(ln) for ln in f.read().decode("utf-8").split("\n") if ln]


def texts(prefix):
    return [r["text"] for r in jsonl("k.jsonl") if isinstance(r.get("text"), str) and r["text"].startswith(prefix)]


with open(SCN, encoding="utf-8") as f:
    scn = json.load(f)
end = scn["expect"]["end"]

if CHECK == "S1":
    path = os.path.join(REF, "meta.json")
    if not os.path.isfile(path):
        fail("no meta.json")
    with open(path, encoding="utf-8") as f:
        got = json.load(f).get("end")
    if got != end:
        fail("meta.json end %s, expect.end %s" % (got, end))
    say("ok")
elif CHECK == "S3":
    bang = texts("!! ")
    for t in bang:
        say("text: " + t.replace("\n", "\\n"))
    if end == "error_exit" and not bang:
        fail("an error_exit scenario without a !! text")
    if end != "error_exit" and bang:
        fail("%d !! texts in an %s scenario" % (len(bang), end))
    say("ok")
elif CHECK == "S5":
    if not SID.startswith("p"):
        say("ok")
        sys.exit(0)
    spec = scn.get("probe_surface")
    if spec is None:
        fail("no probe_surface")
    with open(os.path.join(os.path.dirname(SCN), SID + ".gcode"), encoding="ascii") as f:
        cmds = [ln.split()[0].upper() for ln in f.read().split("\n") if ln.split()]
    if "BED_MESH_CALIBRATE" not in cmds:
        if "PROBE" not in cmds:
            fail("neither PROBE nor BED_MESH_CALIBRATE in the program")
        want = "%.6f" % surface.evaluate(spec, 100.0, 100.0)
        rows = texts("// Result is z=")
        if not rows:
            fail("no // Result is z= row")
        got = rows[0][len("// Result is z="):]
        if got != want:
            fail("first PROBE result z=%s, the surface gives z=%s" % (got, want))
        say("ok")
        sys.exit(0)
    recs = [r for r in jsonl("s.jsonl") if r.get("cmd") == "BED_MESH_CALIBRATE"]
    if not recs:
        fail("no S record of BED_MESH_CALIBRATE")
    rec = min(recs, key=lambda r: r["i"])
    try:
        rows = rec["status"]["bed_mesh"]["probed_matrix"]
        got = [[float.fromhex(v["f"]) for v in row] for row in rows]
    except (KeyError, TypeError, ValueError, AttributeError):
        fail("the first BED_MESH_CALIBRATE record (i=%s) holds no probed_matrix of hex floats" % rec.get("i"))
    if len(got) != 5 or any(len(row) != 5 for row in got):
        fail("probed_matrix is not 5 x 5")
    zref = None
    for it in scn["config"].get("autosave", []):
        if it["section"] == "bed_mesh" and it["option"] == "zero_reference_position":
            zref = it["value"]
    flat = [v for row in got for v in row]
    have = sorted(flat)
    z = [surface.evaluate(spec, x, y) for y in MESH_Y for x in MESH_X]
    if zref is None:
        want = sorted(round(v - Z_OFFSET, 6) for v in z)
        bad = [k for k in range(25) if have[k] != want[k]]
    else:
        if zref != "100, 100":
            fail("zero_reference_position %s is not 100, 100" % zref)
        zc = surface.evaluate(spec, ZREF_NOZZLE[0], ZREF_NOZZLE[1])
        want = sorted(round((v - Z_OFFSET) - (zc - Z_OFFSET), 6) for v in z)
        bad = [k for k in range(25) if abs(have[k] - want[k]) > TOL]
    if bad:
        k = bad[0]
        fail("sorted probed_matrix entry %d is %r, the surface gives %r (%d entries differ)" % (k, have[k], want[k], len(bad)))
    if zref is not None and abs(got[2][2]) > TOL:
        fail("the entry of node (100, 100) is %r, not 0" % got[2][2])
    if spec["family"] == "flat" and len(set(flat)) != 1:
        fail("a flat surface gave a matrix that is not constant")
    if spec["family"] != "flat" and len(set(flat)) == 1:
        fail("the matrix of a %s surface is constant" % spec["family"])
    say("ok")
else:
    print("kc_screen_p4: unknown check %s" % CHECK, file=sys.stderr)
    sys.exit(2)
PY
}

# screen_id <id>: the five checks of one id; returns the number of failed checks
screen_id() {
	id=$1
	scn=""
	for dd in m h p c w; do
		[ -f "$SCN/$dd/$id.json" ] && scn=$SCN/$dd/$id.json && break
	done
	if [ -z "$scn" ]; then
		echo "screen $id S1 [FAIL: no scenario file $id.json below $SCN]"
		return 1
	fi
	d=$REFS/$id
	nf=0
	python "$HELPER" "$HERE" S1 "$id" "$scn" "$d" || nf=$((nf + 1))
	g=${scn%.json}.gcode
	if [ ! -f "$g" ]; then
		echo "screen $id S2 [FAIL: no $id.gcode]"
		nf=$((nf + 1))
	else
		hit=$(awk -v list="$NEVER" 'BEGIN { n = split(list, a, " "); for (k = 1; k <= n; k++) w[a[k]] = 1 }
			NF && (toupper($1) in w) { print "line " NR ": " $1; exit }' "$g")
		if [ -n "$hit" ]; then
			echo "screen $id S2 [FAIL: never-list word on $hit]"
			nf=$((nf + 1))
		else
			echo "screen $id S2 ok"
		fi
	fi
	python "$HELPER" "$HERE" S3 "$id" "$scn" "$d" || nf=$((nf + 1))
	if ! python "$CMP" labels --cut config --ref "$d" > "$TMP/cut" 2> "$TMP/err"; then
		echo "screen $id S4 [FAIL: kc_cmp labels --cut config: $(tail -n 1 "$TMP/err")]"
		nf=$((nf + 1))
	elif ! python "$CMP" labels --ref "$d" > "$TMP/all" 2> "$TMP/err"; then
		echo "screen $id S4 [FAIL: kc_cmp labels: $(tail -n 1 "$TMP/err")]"
		nf=$((nf + 1))
	else
		sed -n 's/^label //p' "$TMP/cut" | LC_ALL=C sort > "$TMP/cut.s"
		sed -n 's/^label //p' "$TMP/all" | LC_ALL=C sort > "$TMP/all.s"
		LC_ALL=C comm -13 "$TMP/cut.s" "$TMP/all.s" > "$TMP/new"
		while IFS= read -r l; do
			echo "screen $id S4 label: $l"
		done < "$TMP/new"
		cat "$TMP/new" >> "$TMP/union"
		owner=$(grep -E "$PLAN4_OWNER" "$TMP/new" | head -n 1)
		if [ -n "$owner" ]; then
			echo "screen $id S4 [FAIL: label $owner after config_end names a plan 4 owner]"
			nf=$((nf + 1))
		else
			echo "screen $id S4 ok"
		fi
	fi
	python "$HELPER" "$HERE" S5 "$id" "$scn" "$d" || nf=$((nf + 1))
	return "$nf"
}

# ---- selftest fixtures ----
# hexk <k> <plain|shift>: the hex text of (70 + 40 k) / 64 (plain) or of (40 k - 160) / 64 (shift), k = i + j of a mesh node
hexk() {
	case $2 in
		plain) set -- "$1" 0x1.18p+0 0x1.b8p+0 0x1.2cp+1 0x1.7cp+1 0x1.ccp+1 0x1.0ep+2 0x1.36p+2 0x1.5ep+2 0x1.86p+2 ;;
		*) set -- "$1" -0x1.4p+1 -0x1.ep+0 -0x1.4p+0 -0x1.4p-1 0x0.0p+0 0x1.4p-1 0x1.4p+0 0x1.ep+0 0x1.4p+1 ;;
	esac
	shift "$(($1 + 1))"
	echo "$1"
}
# matrix <plain|shift|flat>: a 5 x 5 probed_matrix in the V encoding (row j = nozzle y 30 + 40 j, column i = nozzle x 40 + 40 i). For the
# plane a = 1.2, b = c = 2^-6 the entries are exactly (x + y) / 64 (plain) or that minus z_c = 230 / 64 (shift); flat is 0.3 everywhere.
matrix() {
	out="["
	for j in 0 1 2 3 4; do
		row="["
		for i in 0 1 2 3 4; do
			case $1 in flat) h=0x1.3333333333333p-2 ;; *) h=$(hexk $((i + j)) "$1") ;; esac
			row="$row{\"f\":\"$h\"}"
			[ "$i" = 4 ] || row="$row,"
		done
		out="$out$row]"
		[ "$j" = 4 ] || out="$out,"
	done
	echo "$out]"
}
# fx <id> <expect.end> <meta end> <gcode printf text> [<extra scenario members>]: a fixture scenario and its reference
fx() {
	dd=$(printf '%s' "$1" | cut -c1)
	mkdir -p "$T/scn/$dd" "$T/ref/$1"
	printf '{"id":"%s","expect":{"end":"%s"}%s}\n' "$1" "$2" "${5:-}" > "$T/scn/$dd/$1.json"
	printf "$4" > "$T/scn/$dd/$1.gcode"
	printf '{"end":"%s"}\n' "$3" > "$T/ref/$1/meta.json"
	printf '%s\n' '{"i":0,"g":-1,"text":"// Klipper state: Ready"}' '{"i":1,"g":0,"text":"ok"}' > "$T/ref/$1/k.jsonl"
	printf '%s\n' '{"i":0,"ev":"add_object","name":"gcode","by":"add_early_printer_objects"}' '{"i":1,"ev":"config_end","k":1}' \
		'{"i":2,"ev":"timer","op":"update","owner":"ToolHead._priming_handler","wake":{"f":"0x0.0p+0"}}' > "$T/ref/$1/e.jsonl"
	printf '%s\n' '{"i":0,"cmd":"G90","status":{}}' > "$T/ref/$1/s.jsonl"
}
# mesh <id> <matrix kind>: the S record of the first BED_MESH_CALIBRATE (i=2), after a later one (i=7, constant) in file order
mesh() {
	printf '{"i":7,"cmd":"BED_MESH_CALIBRATE","status":{"bed_mesh":{"probed_matrix":%s}}}\n' "$(matrix flat)" >> "$T/ref/$1/s.jsonl"
	printf '{"i":2,"cmd":"BED_MESH_CALIBRATE","status":{"bed_mesh":{"probed_matrix":%s}}}\n' "$(matrix "$2")" >> "$T/ref/$1/s.jsonl"
}

selftest() {
	T=$(mktemp -d "${TMPDIR:-/tmp}/kc_screen_p4.XXXXXX") || exit 2
	trap 'rm -rf "$T"' EXIT
	plane='"probe_surface":{"family":"plane","a":"0x1.3333333333333p+0","b":"0x1.0000000000000p-6","c":"0x1.0000000000000p-6"}'
	plane125='"probe_surface":{"family":"plane","a":"0x1.4000000000000p+0","b":"0x1.0000000000000p-10","c":"-0x1.0000000000000p-11"}'
	flat='"probe_surface":{"family":"flat","a":"0x1.8000000000000p+0"}'
	zref='"config":{"autosave":[{"section":"bed_mesh","option":"zero_reference_position","value":"100, 100"}]}'
	calib='G90\nSET_KINEMATIC_POSITION X=100 Y=100 Z=10\nBED_MESH_CALIBRATE PROFILE=a ALGORITHM=bicubic\n'
	# good ids
	fx m91 eof_restart eof_restart 'G90\nG1 X10 F3000\n' ',"config":{}'
	fx m92 error_exit error_exit 'G90\nG1 X10 F3000\n' ',"config":{}'
	printf '%s\n' '{"i":2,"g":1,"text":"!! Must home axis first: 10.000 0.000 0.000 [0.000]"}' >> "$T/ref/m92/k.jsonl"
	fx p91 eof_restart eof_restart "$calib" ",\"config\":{},$plane"
	mesh p91 plain
	fx p92 eof_restart eof_restart "$calib" ",\"config\":{},$flat"
	mesh p92 flat
	fx p93 eof_restart eof_restart "$calib" ",$zref,$plane"
	mesh p93 shift
	fx p94 eof_restart eof_restart 'G90\nSET_KINEMATIC_POSITION X=100 Y=100 Z=10\nPROBE\n' ",\"config\":{},$plane125"
	printf '%s\n' '{"i":3,"g":2,"text":"// Result is z=1.298828"}' >> "$T/ref/p94/k.jsonl"
	# one id per defect: <id> <the failing check>
	fx m81 eof_restart error_exit 'G90\n' ',"config":{}'
	fx m82 eof_restart eof_restart 'G90\nm104 S0\n' ',"config":{}'
	fx m83 eof_restart eof_restart 'G90\nFOO\n' ',"config":{}'
	printf '%s\n' '{"i":2,"g":1,"text":"!! Unknown command:\"FOO\""}' >> "$T/ref/m83/k.jsonl"
	fx m84 error_exit error_exit 'G90\n' ',"config":{}'
	fx m85 eof_restart eof_restart 'G90\n' ',"config":{}'
	printf '%s\n' '{"i":3,"ev":"invoke","owner":"PrinterHeaters._handle_ready"}' >> "$T/ref/m85/e.jsonl"
	fx p81 eof_restart eof_restart "$calib" ",$zref,$plane"
	mesh p81 plain
	fx p82 eof_restart eof_restart 'G90\nSET_KINEMATIC_POSITION X=100 Y=100 Z=10\nPROBE\n' ",\"config\":{},$plane125"
	printf '%s\n' '{"i":3,"g":2,"text":"// Result is z=1.500000"}' >> "$T/ref/p82/k.jsonl"
	fx p83 eof_restart eof_restart "$calib" ",\"config\":{},$plane"
	mesh p83 flat
	for id in m91 m92 p91 p92 p93 p94; do
		out=$(sh "$SELF" "$T/ref" "$T/scn" "$id" 2>&1); rc=$?
		oks=$(printf '%s\n' "$out" | grep -c "^screen $id S[1-5] ok\$")
		if [ "$rc" -ne 0 ] || [ "$oks" -ne 5 ] || printf '%s\n' "$out" | grep -q 'FAIL'; then
			printf '%s\n' "$out" >&2
			echo "screen selftest [FAIL: good id $id: exit $rc, $oks ok lines]"
			exit 1
		fi
	done
	out=$(sh "$SELF" "$T/ref" "$T/scn" m92 2>&1)
	printf '%s\n' "$out" | grep -qxF 'screen m92 S3 text: !! Must home axis first: 10.000 0.000 0.000 [0.000]' || {
		printf '%s\n' "$out" >&2; echo "screen selftest [FAIL: m92 printed no !! text]"; exit 1; }
	out=$(sh "$SELF" "$T/ref" "$T/scn" m91 2>&1)
	printf '%s\n' "$out" | grep -qxF 'screen m91 S4 label: ToolHead._priming_handler' || {
		printf '%s\n' "$out" >&2; echo "screen selftest [FAIL: m91 printed no S4 label]"; exit 1; }
	for pair in m81:S1 m82:S2 m83:S3 m84:S3 m85:S4 p81:S5 p82:S5 p83:S5; do
		id=${pair%:*}; s=${pair#*:}
		out=$(sh "$SELF" "$T/ref" "$T/scn" "$id" 2>&1); rc=$?
		nfail=$(printf '%s\n' "$out" | grep -c 'FAIL')
		if [ "$rc" -ne 1 ] || [ "$nfail" -ne 1 ] || ! printf '%s\n' "$out" | grep -q "^screen $id $s \[FAIL: "; then
			printf '%s\n' "$out" >&2
			echo "screen selftest [FAIL: defect $id: exit $rc, want 1 and one $s FAIL]"
			exit 1
		fi
		echo "screen selftest: $id fails $s [ok]"
	done
	echo "screen selftest: ok"
	exit 0
}

[ $# -ge 1 ] || usage
[ "$1" = --selftest ] && { [ $# -eq 1 ] || usage; selftest; }
[ $# -ge 2 ] || usage
REFS=$1
SCN=$2
shift 2
[ -d "$REFS" ] && [ -d "$SCN" ] || usage
if [ $# -eq 0 ]; then
	set -- $( { for f in "$SCN"/m/m*.json; do b=$(basename "$f" .json); case $b in m2[1-9] | m3[0-9] | m40) echo "$b" ;; esac; done
		for f in "$SCN"/h/h*.json "$SCN"/p/p*.json; do [ -f "$f" ] && basename "$f" .json; done; } | LC_ALL=C sort)
fi
TMP=$(mktemp -d "${TMPDIR:-/tmp}/kc_screen_p4.XXXXXX") || exit 2
trap 'rm -rf "$TMP"' EXIT
HELPER=$TMP/screen_helper.py
write_helper "$HELPER"
: > "$TMP/union"
n=0
failed=0
for id in "$@"; do
	n=$((n + 1))
	screen_id "$id" || failed=$((failed + $?))
done
LC_ALL=C sort -u "$TMP/union" | while IFS= read -r l; do echo "screen S4 union: $l"; done
echo "screen: $n ids, $failed failed checks"
[ "$failed" -eq 0 ]
