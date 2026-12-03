#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Step 1 of task P1.3: count the fused multiply-add instructions that GCC puts into the vendored musl pow, exp and log when it builds them the
# way glibc 2.39 builds its FMA variants (-O2 -mfma -mavx2, contraction on: -std=gnu99 keeps -ffp-contract=fast; -mfma defines __FP_FAST_FMA,
# so the fused branches of the sources are the ones compiled). Prints "<fn> <count>" per function; expected pow 21, exp 9, log 23 (contract 3.1).
# Runs in noble: kc_noble.sh --sync host/third_party/klipper_libm --sync host/src/kc/pynum -- sh host/tools/kc_num/sites.sh; never on the laptop.
# The force-included kc_musl_compat.h is the shim the library itself is built with (it keeps the sources unchanged, so the counts are theirs).
set -eu
L=${KC_SRC:-.}/host/third_party/klipper_libm
C=${KC_SRC:-.}/host/src/kc/pynum/kc_musl_compat.h
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
for f in pow exp log; do
	gcc -O2 -mfma -mavx2 -std=gnu99 -include "$C" -I "$L/src/internal" -I "$L/arch/generic" -c "$L/src/math/$f.c" -o "$T/$f.o"
	# every symbol of the object is counted (a non-inlined helper would show up as its own line); the line "<fn> N" is the object's total
	objdump -d --no-show-raw-insn "$T/$f.o" | awk -v fn="$f" '/^[0-9a-f]+ <.*>:$/ { sym = $2 } $2 ~ /^vfn?m(add|sub)[0-9]*s[ds]$/ { n[sym]++; t++ } END { for (s in n) printf "  %s %d\n", s, n[s]; printf "%s %d\n", fn, t }'
done
