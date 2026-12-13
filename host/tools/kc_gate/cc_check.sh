#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Numerics check of the compile commands (spec guard 5.11-7, contract 5.4 "old" stage, amendment 50). POSIX sh and awk, no Python: the job image has none.
#   sh cc_check.sh <compile_commands.json>
# Reads the "command" lines of a CMake compile_commands.json (one command per entry, as CMake writes it). For every command whose object path
# matches CMakeFiles/(ph_kc|kc_)[a-z0-9_]*.dir it requires -ffp-contract=off and no -ffast-math. In every command it rejects -mfma,
# -march=native, -Ofast, -funsafe-math-optimizations, -ffp-contract=fast and -flto (any -flto option), except -flto in a build directory named lto
# (the "directory" field of the entry; the KC_CHELPER_LTO twin build). Prints one "compile-commands: ..." line per problem and a last line
# "compile-commands: <n> kc commands [ok]" (n >= 1) or one ending "[FAIL: ...]". Exit 0 ok, 1 failed, 2 usage.
f=${1:-}
[ -n "$f" ] || { echo "usage: cc_check.sh <compile_commands.json>" >&2; exit 2; }
[ -r "$f" ] || { echo "compile-commands: cannot read $f [FAIL: no compile_commands.json]"; exit 1; }
awk '
/^[ \t]*"directory":/ {
	d = $0
	sub(/^[ \t]*"directory":[ \t]*"/, "", d)
	sub(/",?[ \t]*$/, "", d)
	nd = split(d, parts, "/")
	base = parts[nd]
	next
}
/^[ \t]*"command":/ {
	cmd = $0
	sub(/^[ \t]*"command":[ \t]*"/, "", cmd)
	sub(/",?[ \t]*$/, "", cmd)
	total++
	n = split(cmd, w, " ")
	contract_off = 0; fast = 0; obj = ""
	for (i = 1; i <= n; i++) {
		a = w[i]
		if (a == "-o" && i < n) obj = w[i + 1]
		if (a == "-ffp-contract=off") contract_off = 1
		if (a == "-ffast-math") fast = 1
		if (a == "-mfma" || a == "-march=native" || a == "-Ofast" || a == "-funsafe-math-optimizations" || a == "-ffp-contract=fast") {
			printf "compile-commands: %s in a command of directory %s [FAIL: forbidden option %s]\n", a, base, a
			bad++
		}
		if (a ~ /^-flto/ && base != "lto") {
			printf "compile-commands: %s in build directory %s [FAIL: -flto outside a directory named lto]\n", a, base
			bad++
		}
	}
	if (obj ~ /CMakeFiles\/(ph_kc|kc_)[a-z0-9_]*\.dir/) {
		nkc++
		if (!contract_off) {
			printf "compile-commands: %s lacks -ffp-contract=off [FAIL: kc command without -ffp-contract=off]\n", obj
			bad++
		}
		if (fast) {
			printf "compile-commands: %s has -ffast-math [FAIL: kc command with -ffast-math]\n", obj
			bad++
		}
	}
}
END {
	if (total == 0) {
		print "compile-commands: no command found [FAIL: empty or unreadable compile_commands.json]"
		exit 1
	}
	if (nkc < 1) {
		printf "compile-commands: %d kc commands [FAIL: no kc command among %d]\n", nkc, total
		exit 1
	}
	if (bad > 0) {
		printf "compile-commands: %d kc commands, %d problems [FAIL: %d problems]\n", nkc, bad, bad
		exit 1
	}
	printf "compile-commands: %d kc commands [ok]\n", nkc
}
' "$f"
