#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The glibc libm reference binary of the numerics vectors. Runs inside the noble sandbox (kc_noble.sh sets KC_WORK); never on the laptop.
#
#   run_ref.sh build                                 compile kc_libm_ref.c to $KC_WORK/kc_libm_ref (gcc 13.3, glibc 2.39)
#   run_ref.sh vec --fn pow|exp|log --variant fma|sse2   inputs on stdin, results on stdout (kc_libm_ref.c describes the formats);
#                                                    sse2 = the same binary under GLIBC_TUNABLES=glibc.cpu.hwcaps=-AVX2,-FMA
#   run_ref.sh stream ...                            added by task P1.6
# vec (and stream) build the binary first when it is absent. The build holds flock on $KC_WORK/kc_libm_ref.lock and writes through a
# temporary name, so the workers of an xargs -P fan-out share one build instead of racing on the output file.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
: "${KC_WORK:?KC_WORK is not set: run this through kc_noble.sh}"
BIN=$KC_WORK/kc_libm_ref
LOCK=$KC_WORK/kc_libm_ref.lock

usage() { echo "usage: run_ref.sh build | vec --fn pow|exp|log --variant fma|sse2 < inputs" >&2; exit 2; }

compile() {
	gcc -O1 -fno-builtin -ffp-contract=off -o "$BIN.tmp.$$" "$HERE/kc_libm_ref.c" -lm
	mv -f "$BIN.tmp.$$" "$BIN"
}
# $1 = force: rebuild even when the binary exists
build_locked() {
	(
		flock 9
		if [ "$1" = force ] || [ ! -x "$BIN" ]; then compile; fi
	) 9>"$LOCK"
}

[ $# -ge 1 ] || usage
cmd=$1; shift
case $cmd in
build)
	[ $# -eq 0 ] || usage
	build_locked force
	echo "built $BIN" ;;
vec)
	[ $# -eq 4 ] && [ "$1" = --fn ] && [ "$3" = --variant ] || usage
	case $2 in pow | exp | log) ;; *) usage ;; esac
	build_locked keep
	case $4 in
	fma) exec "$BIN" vec --fn "$2" ;;
	sse2) GLIBC_TUNABLES=glibc.cpu.hwcaps=-AVX2,-FMA exec "$BIN" vec --fn "$2" ;;
	*) usage ;;
	esac ;;
stream)
	echo "run_ref.sh: stream is added by task P1.6" >&2; exit 2 ;;
*) usage ;;
esac
