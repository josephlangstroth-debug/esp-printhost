#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Licence and additivity guard of the configuration loader (design G10, plan Task 18 step 7). Laptop; reads git only.
#   host/tools/cfg_oracle/check_paths.sh        prints "check_paths: ok (5 checks)" or what is wrong; exit status 1 on a problem
# (a) the existing board code and the firmware are untouched since the first merge of ratos-on-esp (Task 1)
# (b) nothing generated from RatOS text is committed (goldens, chains, fuzz inputs, packs)
# (c) no committed .cfg file belongs to the loader except the invented fuzz seeds (docs/configs and the macro runtime's scenario worlds
#     are other work and are listed as allowed)
# (d) no macro name of the RatOS macros_raw golden occurs in a committed file of the loader (standard names are exempt: Marlin M-codes,
#     RatOS, PAUSE, RESUME)
# (e) host/CMakeLists.txt differs from the ratos-on-esp side of the latest merge (what that branch had) by exactly one added line,
#     include(cmake/cfg.cmake)
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
bad=0
fail() { echo "check_paths: FAIL ($1)"; bad=1; }

M=$(git log --merges --grep='^merge ratos-on-esp' -1 --format=%H)
[ -n "$M" ] || { fail "a: no merge commit with a subject starting 'merge ratos-on-esp'"; }
if [ -n "$M" ]; then
	out=$(git diff --stat "$M" HEAD -- host/src/machine.cpp host/src/machine_pro.cpp host/src/boardcfg.cpp host/src/board_session.cpp host/src/config_ini.cpp firmware)
	[ -z "$out" ] || fail "a: existing code changed since $M: $out"
fi

out=$(git ls-files host/test/cfg/golden/ host/test/cfg/ref/ host/test/cfg/fuzz/ host/test/ratos/pack/ host/test/ratos/ref/ host/test/ratos/golden/)
[ -z "$out" ] || fail "b: committed generated files: $(echo "$out" | head -3 | tr '\n' ' ')"

out=$(git ls-files '*.cfg' | grep -v -E '^(docs/configs/|host/test/cfg/fuzz-seeds/|host/test/gcode_rt/scenarios/worlds/)')
[ -z "$out" ] || fail "c: committed .cfg files: $(echo "$out" | head -3 | tr '\n' ' ')"

G=host/test/ratos/golden/macros_raw.json
if [ -f "$G" ]; then
	T=$(mktemp "${TMPDIR:-/tmp}/cfgnames.XXXXXX")
	python3 -I -c '
import json, sys
d = json.load(open(sys.argv[1]))
for m in d["macros"] + d["delayed"]:
    n = m["section"].split(None, 1)[-1]
    print(n)' "$G" | grep -v -x -E 'M[0-9]+|RatOS|PAUSE|RESUME' | sort -u > "$T"
	out=$(git grep -w -F -f "$T" -- host/test/cfg host/tools/cfg_oracle 'docs/dev/config-loader-*.md' 'docs/superpowers/plans/*config-loader*' 'docs/superpowers/specs/*config-loader*' | head -3)
	rm -f "$T"
	[ -z "$out" ] || fail "d: a macro name of the golden is committed: $(echo "$out" | cut -c1-100 | tr '\n' ' ')"
else
	fail "d: $G is missing, the macro-name check cannot run"
fi

# Once config-loader is merged into ratos-on-esp, the base is that merge's first parent (the ratos-on-esp side) and the comparison is
# against the merge commit itself, since later ratos-on-esp work may edit host/CMakeLists.txt for its own reasons.
MC=$(git log --merges --grep='^Merge config-loader' -1 --format=%H)
if [ -n "$MC" ]; then BASE="$MC^1"; TIP=$MC; else M2=$(git log --merges -i --grep='ratos-on-esp' -1 --format=%H); BASE="$M2^2"; TIP=HEAD; fi
d=$(git diff "$BASE" "$TIP" -- host/CMakeLists.txt | grep -E '^[+-]' | grep -v -E '^(\+\+\+|---)')
[ "$d" = "+include(cmake/cfg.cmake)" ] || fail "e: host/CMakeLists.txt differs from $BASE by: $(echo "$d" | tr '\n' ' ')"

[ "$bad" = 0 ] && echo "check_paths: ok (5 checks)"
exit "$bad"
