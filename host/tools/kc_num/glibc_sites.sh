#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Tasks NU.10, NU.11 (plan 3): list the fused multiply-add instructions of glibc 2.39's FMA variant of a function, the plan 1 method of sites.sh
# applied to the glibc sources. glibc builds that variant as the multiarch file sysdeps/x86_64/fpu/multiarch/<src>-fma.c, which renames the
# entry point and includes the dbl-64 source, with CFLAGS -mfma -mavx2 (multiarch/Makefile); this script compiles that same translation unit
# from $KC_GLIBC_SRC the way glibc's own build does (-O2 -frounding-math -mfma -mavx2; UNVERIFIED beyond those, the differential of the
# twin is the judge) to find the instructions. It builds no object of the kc target (whose sources keep -std=gnu99, contract 3.6).
#
#   KC_GLIBC_SRC=<glibc-2.39 tree> sh host/tools/kc_num/glibc_sites.sh tan|acos
#
# Prints one line "site <function> <file>:<line> <mnemonic>" per instruction that matches vf(n)?m(add|sub)[0-9]*s[ds] (the location is the
# last file:line label of objdump -dl before it), then one line "<function> <count>" per function of the object. Runs in noble:
# kc_noble.sh --name <n> --sync host/src/kc/pynum --sync host/third_party/klipper_libm -- "KC_GLIBC_SRC=$GS sh host/tools/kc_num/glibc_sites.sh tan"
# (kc_noble.sh copies host/tools/kc_num by default, not the compat header, the stubs or the vendored copies); never on the laptop.
set -eu
[ $# -eq 1 ] || { echo "usage: KC_GLIBC_SRC=<glibc-2.39 tree> glibc_sites.sh tan|acos" >&2; exit 2; }
: "${KC_GLIBC_SRC:?KC_GLIBC_SRC is not set (the glibc 2.39 source tree)}"
case $1 in
tan) tus="s_tan-fma.c" ;;
acos) tus="e_asin-fma.c" ;;   # one object: __ieee754_acos_fma and __ieee754_asin_fma
*) echo "glibc_sites.sh: unknown function '$1' (known: tan, acos)" >&2; exit 2 ;;
esac
R=${KC_SRC:-.}/host
C=$R/src/kc/pynum/kc_glibc_compat.h
V=$R/third_party/klipper_libm/glibc/sysdeps/ieee754/dbl-64
ST=$R/src/kc/pynum/glibc_stubs
M=$KC_GLIBC_SRC/sysdeps/x86_64/fpu/multiarch
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
# the multiarch file includes <sysdeps/ieee754/dbl-64/<src>.c>: only the tree's sysdeps/ is put on the path (a -I of the tree root would put
# glibc's generic bits/ headers before the system's); the other includes resolve to the vendored dbl-64 copies (byte equal to the tree) and
# to the forwarding stubs of NU.8, as in the kc build. The compat header's rename of __tan is overridden by the multiarch file (a warning).
mkdir "$T/inc"
ln -s "$KC_GLIBC_SRC/sysdeps" "$T/inc/sysdeps"
for tu in $tus; do
	gcc -g -O2 -frounding-math -mfma -mavx2 -std=gnu11 -include "$C" -I "$V" -I "$ST" -I "$T/inc" -c "$M/$tu" -o "$T/${tu%.c}.o"
	# objdump writes a file first: under set -e a failing objdump stops the script (in a pipe its status would be lost)
	objdump -dl --no-show-raw-insn "$T/${tu%.c}.o" > "$T/${tu%.c}.dis"
	awk '
		/^[0-9a-f]+ <.*>:$/ { fn = substr($2, 2, length($2) - 3); if (!(fn in n)) { n[fn] = 0; order[++k] = fn } next }
		/^[^ \t].*:[0-9]+( \(discriminator [0-9]+\))?$/ { loc = $1; sub(/^.*\//, "", loc); next }
		$2 ~ /^vfn?m(add|sub)[0-9]*s[ds]$/ { printf "site %s %s %s\n", fn, loc, $2; n[fn]++ }
		END { for (i = 1; i <= k; i++) printf "%s %d\n", order[i], n[order[i]] }' "$T/${tu%.c}.dis"
done
