#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The glibc libm reference binary of the numerics vectors. Runs inside the noble sandbox (kc_noble.sh sets KC_WORK); never on the laptop.
#
#   run_ref.sh build                                 compile kc_libm_ref.c to $KC_WORK/kc_libm_ref (gcc 13.3, glibc 2.39)
#   run_ref.sh vec --fn pow|exp|log|tan|acos --variant fma|sse2
#                                                    inputs on stdin, results on stdout (kc_libm_ref.c describes the formats);
#                                                    sse2 = the same binary under GLIBC_TUNABLES=glibc.cpu.hwcaps=-AVX2,-FMA
#   run_ref.sh stream --fn pow|exp|log|pow2|tan|acos --variant fma|sse2 --dist D0..D3 --seed S --n N [--block B=1000000]
#                                                    the V2 stream of contract 4.7 from kc_libm_ref (glibc 2.39), hashed in blocks by
#                                                    gen_streams.py hash-stdin: prints "<block-index>\t<count>\t<sha256>" lines
# vec and stream build the binary first when it is absent. The build holds flock on $KC_WORK/kc_libm_ref.lock and writes through a
# temporary name, so the workers of an xargs -P fan-out share one build instead of racing on the output file.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
: "${KC_WORK:?KC_WORK is not set: run this through kc_noble.sh}"
BIN=$KC_WORK/kc_libm_ref
LOCK=$KC_WORK/kc_libm_ref.lock

usage() {
	echo "usage: run_ref.sh build | vec --fn pow|exp|log|tan|acos --variant fma|sse2 < inputs" >&2
	echo "       run_ref.sh stream --fn pow|exp|log|pow2|tan|acos --variant fma|sse2 --dist D0..D3 --seed S --n N [--block B]" >&2
	exit 2
}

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
	case $2 in pow | exp | log | tan | acos) ;; *) usage ;; esac
	build_locked keep
	case $4 in
	fma) exec "$BIN" vec --fn "$2" ;;
	sse2) GLIBC_TUNABLES=glibc.cpu.hwcaps=-AVX2,-FMA exec "$BIN" vec --fn "$2" ;;
	*) usage ;;
	esac ;;
stream)
	fn= variant= dist= seed= n= block=1000000
	while [ $# -gt 0 ]; do
		[ $# -ge 2 ] || usage
		case $1 in
		--fn) fn=$2 ;;
		--variant) variant=$2 ;;
		--dist) dist=$2 ;;
		--seed) seed=$2 ;;
		--n) n=$2 ;;
		--block) block=$2 ;;
		*) usage ;;
		esac
		shift 2
	done
	case $fn in pow | exp | log | pow2 | tan | acos) ;; *) usage ;; esac
	[ -n "$dist" ] && [ -n "$seed" ] && [ -n "$n" ] || usage
	build_locked keep
	# the producer and the hasher run in a pipe; sh has no pipefail, so the producer reports its exit status through a file
	rcfile=$KC_WORK/kc_libm_ref.rc.$$
	trap 'rm -f "$rcfile"' EXIT
	case $variant in
	fma) tun= ;;
	sse2) tun=glibc.cpu.hwcaps=-AVX2,-FMA ;;
	*) usage ;;
	esac
	{
		rc=0
		if [ -n "$tun" ]; then GLIBC_TUNABLES=$tun "$BIN" stream --fn "$fn" --dist "$dist" --seed "$seed" --n "$n" || rc=$?
		else "$BIN" stream --fn "$fn" --dist "$dist" --seed "$seed" --n "$n" || rc=$?; fi
		echo "$rc" >"$rcfile"
	} | python3 "$HERE/gen_streams.py" hash-stdin --block "$block"
	[ "$(cat "$rcfile")" = 0 ] || { echo "run_ref.sh: kc_libm_ref stream failed" >&2; exit 1; } ;;
*) usage ;;
esac
