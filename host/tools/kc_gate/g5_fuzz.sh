#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The reference part of the fuzz stage of G5 and G7 (plan 3 contract 5.6, 8.2 row 8, 8.3, 2.4), the part that runs inside the noble jobs
# g<n>-fz0 ... g<n>-fz7 and g<n>-fzdet (POSIX sh, cwd $KC_SRC, KC_WORK and KC_INPUTS set by kc_noble.sh). The family goes in as an argument, so no
# g7_ helper exists (contract Changes 57); the loop over the programs is kc_fuzz_ref.sh's (host/tools/kc_ref, the batch runner of 5.6).
#   g5_fuzz.sh ref <moves|surf> <a> <b>   writes the scenarios of the kept-list indexes <a>..<b> into $KC_WORK/out/scn (kc_fuzz_<family>.py
#                                         --seeds <a>-<b> --out; the kc_run batch of the stage reads them there), then runs
#                                         sh host/tools/kc_ref/kc_fuzz_ref.sh <family> <a> <b> $KC_WORK/out/ref (each reference normalised on the spot;
#                                         for surf the private home of every program kept as out/ref/pi/<id>) and passes its lines through:
#                                         "RESULT <id> rc=<n> end=<end> ms=<n> pi=<ok|->" per program, then "TOTAL ms=<n> programs=<n>"
#   g5_fuzz.sh det <moves|surf>           the determinism sample: kc_fuzz_ref.sh <family> 1 20 twice, into $KC_WORK/out/a and $KC_WORK/out/b,
#                                         printing the RESULT lines of the two runs as "detres a <RESULT line>" and "detres b <RESULT line>"; then per
#                                         id of those lines (bytewise order, each once) "det <id> rc=<n> tag=<tag|-> pass=<yes|no>": rc is the exit
#                                         status of kc_cmp compare --ref a/<id> --got b/<id> --channels m,t,s (both sides were normalised by
#                                         kc_fuzz_ref.sh: no normalise here), tag the tag of its first "kc_cmp ... [FAIL: <tag>]" line ("-" when there
#                                         is none: an exit 3 or 4, malformed input or a missing b/<id>, prints none), pass yes only when its last
#                                         output line starts "kc_cmp: PASS channels=m,t,s classes=" (the compare's output stays in
#                                         $KC_WORK/g5f-det-<id>.log)
# The output directories of a mode are cleared first, so a rerun never reads a program of an earlier run. The generator's and kc_fuzz_ref.sh's
# messages go to stderr; gx_judge_fzref and gx_judge_fzdet (g5_lib.sh) read only the labelled lines. Failures are in the lines: it always ends with
# exit 0 (a usage error is exit 2).
CMP="python host/tools/kc_cmp/kc_cmp.py"

usage() {
	echo "usage: g5_fuzz.sh ref <moves|surf> <a> <b>"
	echo "       g5_fuzz.sh det <moves|surf>"
	exit 2
}

mode=${1:-}
fam=${2:-}
case $fam in
	moves | surf) ;;
	*) usage ;;
esac
out=$KC_WORK/out
case $mode in
	ref)
		[ $# -eq 4 ] || usage
		a=$3
		b=$4
		case $a in "" | *[!0-9]*) usage ;; esac
		case $b in "" | *[!0-9]*) usage ;; esac
		rm -rf "$out/scn" "$out/ref"
		mkdir -p "$out/scn"
		if ! python "host/tools/kc_ref/kc_fuzz_$fam.py" --seeds "$a-$b" --out "$out/scn" > "$KC_WORK/g5f-scn.log" 2>&1; then
			echo "g5_fuzz: kc_fuzz_$fam.py --seeds $a-$b --out $out/scn failed" >&2
			tail -n 3 "$KC_WORK/g5f-scn.log" | sed 's/^/    /' >&2
		fi
		sh host/tools/kc_ref/kc_fuzz_ref.sh "$fam" "$a" "$b" "$out/ref"
		;;
	det)
		[ $# -eq 2 ] || usage
		rm -rf "$out/a" "$out/b"
		for r in a b; do
			sh host/tools/kc_ref/kc_fuzz_ref.sh "$fam" 1 20 "$out/$r" > "$KC_WORK/g5f-det-$r.res"
			grep '^RESULT ' "$KC_WORK/g5f-det-$r.res" | sed "s/^/detres $r /"
		done
		for id in $(awk '$1 == "RESULT" { print $2 }' "$KC_WORK/g5f-det-a.res" "$KC_WORK/g5f-det-b.res" | LC_ALL=C sort -u); do
			log=$KC_WORK/g5f-det-$id.log
			$CMP compare --ref "$out/a/$id" --got "$out/b/$id" --channels m,t,s > "$log" 2>&1
			rc=$?
			tag=$(grep -E '^kc_cmp .*\[FAIL: [^]]*\]$' "$log" | head -n 1 | sed 's/.*\[FAIL: \([^]]*\)\]$/\1/')
			pass=no
			case $(tail -n 1 "$log") in
				"kc_cmp: PASS channels=m,t,s classes="*) pass=yes ;;
			esac
			echo "det $id rc=$rc tag=${tag:--} pass=$pass"
		done
		;;
	*) usage ;;
esac
exit 0
