#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Gate G4 stage 6, the part that runs inside the noble job g4-compare (POSIX sh, cwd $KC_SRC, KC_WORK and KC_INPUTS set by kc_noble.sh).
#   g4_compare.sh <out root>
# <out root> holds one kc_run output directory per scenario (stage 5). Prints the labelled lines that g4_judge_compare (g4.sh) reads and nothing
# else:
#   canary <id> self rc=<n>                  a copy of the reference of c00 and of m01 compared with that reference
#   canary <id> emut rc=<n> tag=<yes|no>     the same copy with one E row before the marker changed (tag=yes: the output holds [FAIL: E events])
#   canary <id> smut rc=<n> tag=<yes|no>     the same copy with one settings line changed ([FAIL: CFG settings])
# and per scenario id of kc_scn.py list, in that order, either "cmp-missing <id>" (no kc_run output) or
#   cmp-begin <id> / the output of kc_cmp compare / cmp rc=<n> / cmp-end <id>   (every kc_cmp compare runs with --gate G4: an allow-list entry due at G4 fails it)
#   norm <id> rc=<n>                                       the exit status of kc_cmp normalise of the copy (its log stays in $KC_WORK/g4c-<id>.norm.log)
#   meta <id> m=<n> m2=<n> e=<n> k=<n> cfg=<n> obj=<n>     the "n" object of the meta.json of the kc_run directory (empty when it has none)
#   lines <id> m=<n|-> m2=<n|->                            the lines of the normalised copy's m.jsonl and m2.jsonl, - when absent
# The kc_run directory is never touched: a copy goes to $KC_WORK/out/got/<id> (cleared first, so a rerun never normalises twice) and is normalised
# there; stage 8 reads those copies. Failures are in the lines, so it always ends with exit 0 (a killed job is the only other way to fail).
OUT=$1
[ -n "$OUT" ] || { echo "g4_compare: usage: g4_compare.sh <out root>" >&2; exit 2; }
REF=host/test/kc/ref
CMP="python host/tools/kc_cmp/kc_cmp.py"
CH=m,m2,e,k,cfg,obj

# (1) the canary: needs no core, only the references and the comparator
for id in c00 m01; do
	for kind in self emut smut; do
		d=$KC_WORK/canary/$id
		rm -rf "$d"
		mkdir -p "$d"
		for f in m m2 e k settings objects; do
			if [ -f "$REF/$id/$f.jsonl" ]; then cp "$REF/$id/$f.jsonl" "$d/$f.jsonl"; fi
		done
		if [ -f "$REF/$id/meta.json" ]; then cp "$REF/$id/meta.json" "$d/meta.json"; fi
		want=
		case $kind in
			emut) sed -i '1s/"ev":"/"ev":"z/' "$d/e.jsonl"; want='[FAIL: E events]' ;;
			smut) sed -i '1s/"opt":"/"opt":"z/' "$d/settings.jsonl"; want='[FAIL: CFG settings]' ;;
		esac
		o=$($CMP compare --ref "$REF/$id" --got "$d" --channels $CH --cut config --gate G4 2>&1)
		rc=$?
		if [ "$kind" = self ]; then
			echo "canary $id self rc=$rc"
		else
			tag=no
			case $o in *"$want"*) tag=yes ;; esac
			echo "canary $id $kind rc=$rc tag=$tag"
		fi
	done
done

# (2) every scenario
lc() { if [ -f "$1" ]; then wc -l < "$1" | tr -d ' '; else echo -; fi; }
ids=$KC_WORK/g4c.ids
python host/tools/kc_ref/kc_scn.py list host/test/kc/scenarios > "$ids"
mkdir -p "$KC_WORK/out/got"
for id in $(cat "$ids"); do
	if [ ! -d "$OUT/$id" ]; then
		echo "cmp-missing $id"
		continue
	fi
	n=$(sed -n 's/.*"n":{\([^}]*\)}.*/\1/p' "$OUT/$id/meta.json" 2> /dev/null | head -n 1 | tr -d '"' | tr ':,' '= ')
	got=$KC_WORK/out/got/$id
	rm -rf "$got"
	cp -a "$OUT/$id" "$got"
	python host/tools/kc_cmp/kc_cmp.py normalise --dir "$got" --dict "$KC_INPUTS/dict/skr2.dict" > "$KC_WORK/g4c-$id.norm.log" 2>&1
	nrc=$?
	echo "cmp-begin $id"
	$CMP compare --ref "$REF/$id" --got "$got" --channels $CH --cut config --gate G4 2>&1
	echo "cmp rc=$?"
	echo "cmp-end $id"
	echo "norm $id rc=$nrc"
	echo "meta $id $n"
	echo "lines $id m=$(lc "$got/m.jsonl") m2=$(lc "$got/m2.jsonl")"
done
exit 0
