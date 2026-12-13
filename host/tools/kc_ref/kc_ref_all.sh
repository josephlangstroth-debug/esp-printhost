#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Run kc_ref and the channel normaliser on every scenario of a directory, one cluster job per scenario (contract 5.1, amendments 6, 42, 49).
#
#   host/tools/kc_ref/kc_ref_all.sh <dir-of-scenarios> <out> [--jobs N] [--tag rN] [--skip <id>[,<id>]] [--only <id>[,<id>]] [--variant V] [--dry-run]
#
#   <dir-of-scenarios>  a directory below the worktree; every *.json below it is a scenario, its id is the file stem
#   <out>               a CLUSTER directory (absolute, on the shared filesystem); each job copies $KC_WORK/out/<id> to <out>/<id> there,
#                       nothing comes back to the laptop
#   --jobs N            parallel jobs, 1..8 (default 4); lowered to 4 when the 1-minute load average of jogewindows is above 4
#   --tag rN            job names get the suffix -rN, so three runs of one gate never share a work directory
#   --skip a,b          leave the named scenarios out (an id that is not in the directory is a usage error)
#   --only a,b          run only the named scenarios (an id that is not in the directory is a usage error, and so is --only together with
#                       --skip); the output directories of the other ids are not touched, and the last line counts the selected ids
#   --variant V         passed through to kc_ref.py
#   --dry-run          print the jobs and exit, without contacting the cluster (the one addition to the contract's argument list; the
#                       test_corpus.py check of --skip runs it inside the sandbox, where ssh does not exist)
#
# Each job is `kc_noble.sh --name ${GATE_PREFIX:-s2-p0-}ref-<id>[-<tag>]` (kc_gate.sh exports GATE_PREFIX, so a G2 or merged-tree run never submits
# s2-p0- names) and runs, in the sandbox: kc_ref.py, then kc_chan.py normalise, then the copy. The jobs run through xargs -P.
# Output: one `kc_ref_all: ok <id> <s> s` or `kc_ref_all: FAIL <id> (exit <rc>)` line per scenario (a failure is followed by the tail of its
# job log on stderr), then `kc_ref_all: <n> ok, <m> failed, <s> s`. Exit 0 when every job passed, 1 otherwise, 2 for a usage error.
# A scenario that ends in Klipper's own error_exit (m20) counts as ok: that end is Klipper's, not a harness failure (kc_ref exits 0).
# The laptop only drives the jobs: this script runs no Python, compiler or test.
set -uo pipefail

usage() {
	echo "usage: kc_ref_all.sh <dir-of-scenarios> <out> [--jobs N] [--tag rN] [--skip <id>[,<id>]] [--only <id>[,<id>]] [--variant V] [--dry-run]" >&2
	exit 2
}
die2() { echo "kc_ref_all: $*" >&2; exit 2; }

DIR=""; OUT=""; JOBS=4; TAG=""; SKIP=""; ONLY=""; ONLY_SET=0; VARIANT=""; DRY=0
POS=()
while [ $# -gt 0 ]; do
	case "$1" in
		--jobs) [ $# -ge 2 ] || usage; JOBS=$2; shift 2 ;;
		--tag) [ $# -ge 2 ] || usage; TAG=$2; shift 2 ;;
		--skip) [ $# -ge 2 ] || usage; SKIP=$2; shift 2 ;;
		--only) [ $# -ge 2 ] || usage; ONLY=$2; ONLY_SET=1; shift 2 ;;
		--variant) [ $# -ge 2 ] || usage; VARIANT=$2; shift 2 ;;
		--dry-run) DRY=1; shift ;;
		-*) echo "kc_ref_all: unknown option: $1" >&2; usage ;;
		*) POS+=("$1"); shift ;;
	esac
done
[ ${#POS[@]} -eq 2 ] || usage
DIR=${POS[0]}; OUT=${POS[1]}
[ "$ONLY_SET" -eq 0 ] || [ -z "$SKIP" ] || die2 "--only and --skip exclude each other"
[ "$ONLY_SET" -eq 0 ] || [ -n "$ONLY" ] || die2 "--only needs at least one scenario id"

case $JOBS in "" | *[!0-9]*) die2 "--jobs must be a whole number from 1 to 8 (got '$JOBS')" ;; esac
[ "$JOBS" -ge 1 ] && [ "$JOBS" -le 8 ] || die2 "--jobs must be from 1 to 8 (got $JOBS)"
case $TAG in *[!A-Za-z0-9._-]*) die2 "bad --tag '$TAG' (letters, digits, . _ -)" ;; esac
case $VARIANT in "" | base | fma | pow2mul | sumnaive | all | record) ;; *) die2 "bad --variant '$VARIANT'" ;; esac
case $OUT in /*) ;; *) die2 "<out> must be an absolute cluster directory (got '$OUT')" ;; esac
case $OUT in *[!A-Za-z0-9._/-]*) die2 "<out> may hold only letters, digits, . _ - and / (got '$OUT')" ;; esac
[ -d "$DIR" ] || die2 "$DIR is not a directory"

ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
ABS=$(cd "$DIR" && pwd)
case $ABS in "$ROOT"/*) REL=${ABS#"$ROOT"/} ;; *) die2 "$DIR is not below the worktree $ROOT" ;; esac
SYNC=()
case $REL in host/test/kc | host/test/kc/*) ;; *) SYNC=(--sync "$REL") ;; esac    # host/test/kc is always copied by kc_noble.sh

PREFIX=${GATE_PREFIX:-s2-p0-}
# the scenarios: "<id> <path relative to the worktree>", sorted bytewise by id
LIST=$(find "$ABS" -type f -name '*.json' | while IFS= read -r f; do b=${f##*/}; printf '%s %s\n' "${b%.json}" "${f#"$ROOT"/}"; done | LC_ALL=C sort)
TOTAL=$(printf '%s\n' "$LIST" | grep -c .)
[ "$TOTAL" -gt 0 ] || die2 "no scenario (*.json) below $DIR"
if [ -n "$SKIP" ]; then
	IFS=, read -r -a SK <<< "$SKIP"
	for s in "${SK[@]}"; do
		printf '%s\n' "$LIST" | cut -d' ' -f1 | grep -qxF -- "$s" || die2 "--skip $s: no such scenario below $DIR"
		LIST=$(printf '%s\n' "$LIST" | awk -v s="$s" '$1 != s')
	done
fi
if [ "$ONLY_SET" -eq 1 ]; then
	IFS=, read -r -a ON <<< "$ONLY"
	ALL=$LIST
	for s in "${ON[@]}"; do
		printf '%s\n' "$ALL" | cut -d' ' -f1 | grep -qxF -- "$s" || die2 "--only $s: no such scenario below $DIR"
	done
	LIST=$(printf '%s\n' "$ALL" | awk -v ids="$ONLY" 'BEGIN { n = split(ids, a, ","); for (i = 1; i <= n; i++) want[a[i]] = 1 } ($1 in want)')
fi
N=$(printf '%s\n' "$LIST" | grep -c .)

# the in-sandbox command of one job (POSIX sh, run by kc_noble.sh: cwd is the copy root, KC_WORK and KC_INPUTS are set)
job_cmd() { # <id> <scenario path>
	local id=$1 path=$2 var=""
	[ -n "$VARIANT" ] && var=" --variant $VARIANT"
	echo "set -e; D=\$(python -c \"import json;print(json.load(open('$path'))['dict'])\"); " \
		"python host/tools/kc_ref/kc_ref.py --scenario $path --out \$KC_WORK/out$var; " \
		"python host/tools/kc_cmp/kc_chan.py normalise --dir \$KC_WORK/out/$id --dict \$KC_INPUTS/dict/\$D.dict; " \
		"mkdir -p $OUT; rm -rf $OUT/$id; cp -r \$KC_WORK/out/$id $OUT/$id"
}
job_name() { echo "${PREFIX}ref-$1${TAG:+-$TAG}"; }

if [ "$DRY" -eq 1 ]; then
	echo "kc_ref_all: jobs $JOBS, out $OUT"
	[ -n "$VARIANT" ] && echo "kc_ref_all: variant $VARIANT"
	while read -r id path; do
		echo "kc_ref_all: job $(job_name "$id") $id"
	done <<< "$LIST"
	echo "kc_ref_all: dry run, $N of $TOTAL scenarios, nothing executed"
	exit 0
fi

# a busy jogewindows gets at most 4 jobs
LOAD=$(ssh -o BatchMode=yes jogelab srun -p x86 -w jogewindows cat /proc/loadavg 2>/dev/null </dev/null | awk 'NR==1{print $1}')
if [ -z "$LOAD" ]; then
	echo "kc_ref_all: cannot read the load of jogewindows, limiting to 4 jobs" >&2
	[ "$JOBS" -gt 4 ] && JOBS=4
elif awk -v l="$LOAD" 'BEGIN{exit !(l > 4)}'; then
	echo "kc_ref_all: load of jogewindows is $LOAD, limiting to 4 jobs" >&2
	[ "$JOBS" -gt 4 ] && JOBS=4
fi
echo "kc_ref_all: jobs $JOBS, $N of $TOTAL scenarios, out $OUT"

LOGS=$(mktemp -d "${TMPDIR:-/tmp}/kc_ref_all.XXXXXX") || die2 "cannot create a temporary directory"
trap 'rm -rf "$LOGS"' EXIT
one() { # <id> <path>: one job; its result line goes to $LOGS/result.<id>
	local id=$1 path=$2 t0 rc
	t0=$SECONDS
	"$ROOT/host/tools/kc_ref/kc_noble.sh" --name "$(job_name "$id")" ${SYNC[@]+"${SYNC[@]}"} -- "$(job_cmd "$id" "$path")" > "$LOGS/log.$id" 2>&1
	rc=$?
	if [ "$rc" -eq 0 ]; then
		echo "kc_ref_all: ok $id $((SECONDS - t0)) s" > "$LOGS/result.$id"
	else
		echo "kc_ref_all: FAIL $id (exit $rc)" > "$LOGS/result.$id"
	fi
}
export -f one job_cmd job_name
export ROOT LOGS PREFIX TAG VARIANT OUT
export SYNC_STR="${SYNC[*]:-}"

start=$SECONDS
printf '%s\n' "$LIST" | xargs -d '\n' -P "$JOBS" -I{} bash -c 'set -- {}; SYNC=(); [ -n "$SYNC_STR" ] && read -r -a SYNC <<< "$SYNC_STR"; one "$1" "$2"'
elapsed=$((SECONDS - start))

ok=0; failed=0
while read -r id path; do
	if [ -f "$LOGS/result.$id" ] && grep -q ': ok ' "$LOGS/result.$id"; then
		ok=$((ok + 1))
		cat "$LOGS/result.$id"
	else
		failed=$((failed + 1))
		cat "$LOGS/result.$id" 2>/dev/null || echo "kc_ref_all: FAIL $id (no result)"
		tail -n 15 "$LOGS/log.$id" 2>/dev/null | sed 's/^/    /' >&2
	fi
done <<< "$LIST"
echo "kc_ref_all: $ok ok, $failed failed, $elapsed s"
[ "$failed" -eq 0 ]
