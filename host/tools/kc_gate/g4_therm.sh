#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Gate G4 stage 8, the part that runs inside the noble job g4-therm (POSIX sh, cwd $KC_SRC, KC_WORK and KC_INPUTS set by kc_noble.sh).
#   g4_therm.sh <got root> <spec>...
# <spec> is name:id:oid:min:max (the G4_THERM table of g4.sh, contract 7 and 8.2 row 8). <got root> holds the normalised copy of the kc_run output of
# every scenario (stage 6), <got root>/<id>/m.jsonl; the reference side is host/test/kc/ref/<id>/m.jsonl (normalised by kc_ref_all.sh). Per spec it
# prints the only labelled line g4_judge_therm (g4.sh) reads:
#   therm <name> got=<n> ref=<n>
# <n> being the number of lines of that file holding the init query_analog_in of the spec (the oid, min_value and max_value of the spec, the other
# fields free, sample_count 8, range_check_count 4), or - when the file does not exist. The judge wants exactly 1 on both sides. A malformed spec is
# a usage error (exit 2, nothing printed); everything else is in the lines, so the script ends with exit 0.
GOT=$1
[ -n "$GOT" ] && [ $# -ge 2 ] || { echo "g4_therm: usage: g4_therm.sh <got root> <name:id:oid:min:max>..." >&2; exit 2; }
shift
REF=host/test/kc/ref

# cnt <file> <oid> <min> <max>
cnt() {
	if [ -f "$1" ]; then
		grep -c -e "\"text\":\"query_analog_in oid=$2 clock=[0-9]* sample_ticks=[0-9]* sample_count=8 rest_ticks=[0-9]* min_value=$3 max_value=$4 range_check_count=4\"" "$1"
	else
		echo -
	fi
}

for spec in "$@"; do
	case $spec in
		*:*:*:*:*) ;;
		*) echo "g4_therm: malformed spec '$spec' (want name:id:oid:min:max)" >&2; exit 2 ;;
	esac
	name=${spec%%:*}
	rest=${spec#*:}
	id=${rest%%:*}
	rest=${rest#*:}
	oid=${rest%%:*}
	rest=${rest#*:}
	min=${rest%%:*}
	max=${rest#*:}
	case $oid$min$max in
		*[!0-9]* | "") echo "g4_therm: malformed spec '$spec' (oid, min and max are numbers)" >&2; exit 2 ;;
	esac
	echo "therm $name got=$(cnt "$GOT/$id/m.jsonl" "$oid" "$min" "$max") ref=$(cnt "$REF/$id/m.jsonl" "$oid" "$min" "$max")"
done
exit 0
