#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# T0 self-test of host/tools/kc_gate/cc_check.sh (the numerics check of the compile commands; contract 9 T0.12 item 4). Laptop: bash, sh and awk only,
# no cluster job and no compiler: each case writes a synthetic compile_commands.json (one "directory" line and one "command" line per entry, as CMake
# writes it) and runs cc_check.sh on it.
# Run: bash host/tools/kc_gate/test_cc_check.sh        last line: cc_check tests: ok (4 cases)
set -u
ROOT=$(git rev-parse --show-toplevel) || exit 2
CC=$ROOT/host/tools/kc_gate/cc_check.sh
[ -f "$CC" ] || { echo "cc_check tests: FAIL: no $CC" >&2; exit 2; }
T=$(mktemp -d "${TMPDIR:-/tmp}/kc-cc-check-test.XXXXXX") || exit 2
trap 'rm -rf "$T"' EXIT
die() { echo "cc_check tests: FAIL: $*" >&2; exit 1; }
n=0
OUT=
RC=0

# mk <directory> <command>: a compile_commands.json of one entry in $T/cc.json
mk() {
	{
		echo '['
		echo '{'
		printf '  "directory": "%s",\n' "$1"
		printf '  "command": "%s",\n' "$2"
		echo '  "file": "a.cpp"'
		echo '}'
		echo ']'
	} > "$T/cc.json"
}
# run: cc_check.sh on $T/cc.json; sets OUT and RC
run() { OUT=$(sh "$CC" "$T/cc.json" 2>&1); RC=$?; }
lastline() { printf '%s\n' "$OUT" | tail -n 1; }

GOOD='g++ -O2 -ffp-contract=off -o CMakeFiles/ph_kc_x.dir/a.cpp.o -c a.cpp'

# 1: a good file exits 0 and ends with the ok line
mk /x/build "$GOOD"
run
[ "$RC" -eq 0 ] || { printf '%s\n' "$OUT" >&2; die "good file: exit $RC, want 0"; }
[ "$(lastline)" = "compile-commands: 1 kc commands [ok]" ] || { printf '%s\n' "$OUT" >&2; die "good file: last line '$(lastline)'"; }
n=$((n + 1))

# 2: -mfma exits 1 and prints a [FAIL: line
mk /x/build "$GOOD -mfma"
run
[ "$RC" -eq 1 ] || { printf '%s\n' "$OUT" >&2; die "-mfma: exit $RC, want 1"; }
printf '%s\n' "$OUT" | grep -qF '[FAIL:' || { printf '%s\n' "$OUT" >&2; die "-mfma: no [FAIL: text"; }
n=$((n + 1))

# 3: a kc object without -ffp-contract=off exits 1 and prints a [FAIL: line
mk /x/build 'g++ -O2 -o CMakeFiles/ph_kc_x.dir/a.cpp.o -c a.cpp'
run
[ "$RC" -eq 1 ] || { printf '%s\n' "$OUT" >&2; die "no -ffp-contract=off: exit $RC, want 1"; }
printf '%s\n' "$OUT" | grep -qF '[FAIL:' || { printf '%s\n' "$OUT" >&2; die "no -ffp-contract=off: no [FAIL: text"; }
n=$((n + 1))

# 4: -flto in a directory named build exits 1 and prints a [FAIL: line
mk /x/build "$GOOD -flto"
run
[ "$RC" -eq 1 ] || { printf '%s\n' "$OUT" >&2; die "-flto in build: exit $RC, want 1"; }
printf '%s\n' "$OUT" | grep -qF '[FAIL:' || { printf '%s\n' "$OUT" >&2; die "-flto in build: no [FAIL: text"; }
n=$((n + 1))

[ "$n" -eq 4 ] || die "ran $n cases, want 4"
echo "cc_check tests: ok ($n cases)"
