#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The compare block of G5, G6 and G7 (plan 3 contract 8.1, 8.2 rows 5, 7 and 8, 8.3, 5.3), the part that runs inside a noble job (POSIX sh, cwd
# $KC_SRC, KC_WORK and KC_INPUTS set by kc_noble.sh). The gate goes in through --gate, so no g6_ or g7_ helper exists (contract Changes 57).
#   g5_cmp.sh [--ref-root <dir>]... [--no-k] [--sobj <list>] --got-root <dir> --channels <list> --gate <Gn> (<id>[:<s-objects>]... | --all)
#   g5_cmp.sh --canary <id> <listed> <unlisted> <s-objects> --channels <list> --gate <Gn>
# The --canary mode (contract 8.2 row 7, Changes 61; it needs no core, only a reference and the comparator; no other option goes with it) copies
# host/test/kc/ref/<id> five times to $KC_WORK/canary/<id>/<kind> (each cleared first), mutates each copy and compares it with the reference
# (--channels <list> --s-objects <s-objects> --gate <Gn>), printing one line per kind, in this order, and nothing else:
#   canary <kind> rc=<n> tag=<yes|no|-> [gline=<yes|no>]
# tag is "-" when the compare passed (exit 0) and printed no [FAIL tag; otherwise "yes" when the output holds the kind's tag ([FAIL: T tape] for
# tmut, [FAIL: S status] for the three S kinds; self has none, so a failing self is "no") and "no" when it does not. gline (tmut only) says
# whether an indented "  gline: " line (PH9) was printed. The kinds: self (unchanged), tmut (line 2 of t.tape.jsonl: "t":" -> "t":"z), sframe
# (line 1 of s.jsonl: "pt":{"f":"0x -> "pt":{"f":"0xz), slisted (line 1: "<listed>":{ -> "<listed>z":{), sunlisted (line 1: "<unlisted>":{ ->
# "<unlisted>z":{). gx_judge_canary (g5_lib.sh) wants self rc=0 tag=-, tmut rc=1 tag=yes gline=yes, sframe and slisted rc=1 tag=yes, and
# sunlisted rc=0 tag=- (the projection proves itself: G16).
# --ref-root (repeatable; default host/test/kc/ref) names the directories that hold one reference directory per id; an id is compared with the
# first root whose <root>/<id> holds s.jsonl (the first root when none does: kc_cmp then reports the missing files). <got-root>/<id> is the kc_run
# output of the id. An id without a colon is compared with --s-objects <list> of --sobj when that option is given, else without --s-objects;
# "<id>:<list>" uses <list>, and "<id>:" the empty list (framing fields only). --all takes the ids of the sub-directories of the reference roots
# that hold s.jsonl (bytewise order, each id once), so a directory without one (the pi/ of a surf reference root, contract 5.6) is never read as an
# id; each gets the --sobj list when given. Prints, per id and in this order, the labelled lines that gx_judge_cmp_id and gx_judge_ckpt (g5_lib.sh)
# read and nothing else:
#   refcls <id> <classes>      the classes= of the PASS line of kc_cmp compare of the reference with a copy of itself (same channels, projection
#                              and --gate); "-" when that compare printed no PASS line
#   cmp-missing <id>           there is no <got-root>/<id>: nothing else follows for the id
#   norm <id> rc=<n>           the exit status of kc_cmp normalise of a copy of <got-root>/<id> in $KC_WORK/out/got/<id> (cleared first, so a rerun
#                              never normalises twice; the log stays in $KC_WORK/g5c-<id>.norm.log), dictionary $KC_INPUTS/dict/skr2.dict
#   cmp-begin <id> / the output of kc_cmp compare of the reference with the copy / cmp rc=<n> / cmp-end <id>
#   meta <id> end=<e> virtual_end=<v>      "end" and "virtual_end" of <got-root>/<id>/meta.json (empty when absent)
#   refmeta <id> end=<e> virtual_end=<v>   the same of the reference's meta.json
#   kcmp <id> rc=<n>           unless --no-k: the exit status of kc_cmp compare of the same two directories with --channels k (output discarded:
#                              K is informational before G10, contract 8.1)
# The reference and the kc_run directory are never touched (the reference is copied to $KC_WORK/refcopy/<id>, removed after its compare). Failures
# are in the lines, so it always ends with exit 0 (a usage error is exit 2).
CMP="python host/tools/kc_cmp/kc_cmp.py"
ROOTS=
NOK=0
SOBJ=
HAVE_SOBJ=0
GOT=
CH=
GATE=
ALL=0
IDS=
CANARY=0
CID=

usage() {
	echo "usage: g5_cmp.sh [--ref-root <dir>]... [--no-k] [--sobj <list>] --got-root <dir> --channels <list> --gate <Gn> (<id>[:<s-objects>]... | --all)"
	echo "       g5_cmp.sh --canary <id> <listed> <unlisted> <s-objects> --channels <list> --gate <Gn>"
	exit 2
}

while [ $# -gt 0 ]; do
	case $1 in
		--ref-root) [ $# -ge 2 ] || usage; ROOTS="$ROOTS${ROOTS:+ }$2"; shift 2 ;;
		--no-k) NOK=1; shift ;;
		--sobj) [ $# -ge 2 ] || usage; SOBJ=$2; HAVE_SOBJ=1; shift 2 ;;
		--got-root) [ $# -ge 2 ] || usage; GOT=$2; shift 2 ;;
		--channels) [ $# -ge 2 ] || usage; CH=$2; shift 2 ;;
		--gate) [ $# -ge 2 ] || usage; GATE=$2; shift 2 ;;
		--all) ALL=1; shift ;;
		--canary) [ $# -ge 5 ] || usage; CANARY=1; CID=$2; CLISTED=$3; CUNLISTED=$4; CSOBJ=$5; shift 5 ;;
		-*) usage ;;
		*) IDS="$IDS${IDS:+ }$1"; shift ;;
	esac
done

# canary: the five mutated copies of host/test/kc/ref/$CID and their compares (the --canary mode of the header)
canary() {
	ref=host/test/kc/ref/$CID
	for kind in self tmut sframe slisted sunlisted; do
		d=$KC_WORK/canary/$CID/$kind
		rm -rf "$d"
		mkdir -p "$d"
		for f in "$ref"/*.jsonl "$ref"/meta.json; do
			if [ -f "$f" ]; then cp "$f" "$d/"; fi
		done
		want=
		case $kind in
			tmut) sed -i '2s/"t":"/"t":"z/' "$d/t.tape.jsonl"; want='[FAIL: T tape]' ;;
			sframe) sed -i '1s/"pt":{"f":"0x/"pt":{"f":"0xz/' "$d/s.jsonl"; want='[FAIL: S status]' ;;
			slisted) sed -i '1s/"'"$CLISTED"'":{/"'"$CLISTED"'z":{/' "$d/s.jsonl"; want='[FAIL: S status]' ;;
			sunlisted) sed -i '1s/"'"$CUNLISTED"'":{/"'"$CUNLISTED"'z":{/' "$d/s.jsonl"; want='[FAIL: S status]' ;;
		esac
		o=$($CMP compare --ref "$ref" --got "$d" --channels "$CH" --s-objects "$CSOBJ" --gate "$GATE" 2>&1)
		rc=$?
		tag=no
		case $o in
			*"[FAIL"*) ;;
			*) if [ "$rc" = 0 ]; then tag=-; fi ;;
		esac
		if [ "$tag" = no ] && [ -n "$want" ]; then
			case $o in *"$want"*) tag=yes ;; esac
		fi
		if [ "$kind" = tmut ]; then
			gl=no
			if printf '%s\n' "$o" | grep -q '^  gline: '; then gl=yes; fi
			echo "canary $kind rc=$rc tag=$tag gline=$gl"
		else
			echo "canary $kind rc=$rc tag=$tag"
		fi
	done
}

if [ "$CANARY" = 1 ]; then
	[ -n "$CID" ] && [ -n "$CH" ] && [ -n "$GATE" ] && [ -z "$GOT" ] && [ -z "$IDS" ] && [ "$ALL" = 0 ] && [ -z "$ROOTS" ] || usage
	canary
	exit 0
fi
[ -n "$GOT" ] && [ -n "$CH" ] && [ -n "$GATE" ] || usage
[ -n "$ROOTS" ] || ROOTS=host/test/kc/ref
if [ "$ALL" = 1 ]; then
	[ -z "$IDS" ] || usage
	IDS=$(for r in $ROOTS; do for d in "$r"/*/; do if [ -f "${d}s.jsonl" ]; then basename "$d"; fi; done; done | LC_ALL=C sort -u)
else
	[ -n "$IDS" ] || usage
fi

# mstr <file> <key>, mnum <file> <key>: the string or number value of "<key>" in the one-line JSON object of <file> (empty when absent)
mstr() { sed -n 's/.*"'"$2"'": *"\([^"]*\)".*/\1/p' "$1" 2> /dev/null | head -n 1; }
mnum() { sed -n 's/.*"'"$2"'": *\([^,}" ]*\).*/\1/p' "$1" 2> /dev/null | head -n 1; }

# one <id> <0|1: with --s-objects> <list>
one() {
	id=$1
	hs=$2
	so=$3
	ref=
	for r in $ROOTS; do
		if [ -f "$r/$id/s.jsonl" ]; then ref=$r/$id; break; fi
	done
	[ -n "$ref" ] || ref=${ROOTS%% *}/$id
	if [ "$hs" = 1 ]; then set -- --s-objects "$so"; else set --; fi
	# (1) the classes of the reference: kc_cmp compare of the reference with a copy of itself
	rcp=$KC_WORK/refcopy/$id
	rm -rf "$rcp"
	mkdir -p "$rcp"
	for f in "$ref"/*.jsonl "$ref"/meta.json; do
		if [ -f "$f" ]; then cp "$f" "$rcp/"; fi
	done
	cls=$($CMP compare --ref "$ref" --got "$rcp" --channels "$CH" "$@" --gate "$GATE" 2>&1 | awk '$1 == "kc_cmp:" && $2 == "PASS" { for (i = 3; i <= NF; i++) if (index($i, "classes=") == 1) v = substr($i, 9) } END { print v }')
	rm -rf "$rcp"
	echo "refcls $id ${cls:--}"
	if [ ! -d "$GOT/$id" ]; then
		echo "cmp-missing $id"
		return 0
	fi
	# (2) a normalised copy of the kc_run directory, compared with the reference
	got=$KC_WORK/out/got/$id
	rm -rf "$got"
	mkdir -p "$KC_WORK/out/got"
	cp -a "$GOT/$id" "$got"
	$CMP normalise --dir "$got" --dict "$KC_INPUTS/dict/skr2.dict" > "$KC_WORK/g5c-$id.norm.log" 2>&1
	echo "norm $id rc=$?"
	echo "cmp-begin $id"
	$CMP compare --ref "$ref" --got "$got" --channels "$CH" "$@" --gate "$GATE" 2>&1
	echo "cmp rc=$?"
	echo "cmp-end $id"
	echo "meta $id end=$(mstr "$GOT/$id/meta.json" end) virtual_end=$(mnum "$GOT/$id/meta.json" virtual_end)"
	echo "refmeta $id end=$(mstr "$ref/meta.json" end) virtual_end=$(mnum "$ref/meta.json" virtual_end)"
	[ "$NOK" = 1 ] && return 0
	$CMP compare --ref "$ref" --got "$got" --channels k --gate "$GATE" > /dev/null 2>&1
	echo "kcmp $id rc=$?"
}

for w in $IDS; do
	case $w in
		*:*) one "${w%%:*}" 1 "${w#*:}" ;;
		*) one "$w" "$HAVE_SOBJ" "$SOBJ" ;;
	esac
done
exit 0
