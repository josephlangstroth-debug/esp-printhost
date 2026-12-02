#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Builds and tests host/ on the jogelab cluster (node jogewindows, 16 threads) instead of the
# 2-core laptop. Submitted by host/tools/jogelab-test.sh, which copies the sources to
# /shared/home/hpc/ratos-esp/<NAME>/src first. No sudo: the compiler lives in an Alpine rootfs
# entered through a bwrap user namespace (same pattern as the pmOS kernel build).
#
#   NAME      which source copy to build (default "main"); build dir is kept per NAME on the
#             node's /tmp so the next job is incremental
#   <NAME>/targets.txt   cmake targets, one line (empty = all)
#   <NAME>/runcmd.sh     run in the build dir after the build; without it, ctest runs.
#                        $HOSTSRC is the host/ source dir. Its stdout is kept in <NAME>/run.out
#SBATCH -J ratos-esp
#SBATCH -p fast
#SBATCH -w jogewindows
#SBATCH -c 16
#SBATCH --mem=12000
#SBATCH --time=00:30:00
#SBATCH -o /shared/home/hpc/ratos-esp/logs/slurm-%j.out
set -eu
S=/shared/home/hpc/ratos-esp
NAME=${NAME:-main}
ENVD=/tmp/ratos-esp-env
# build dirs on the node's disk: /tmp there is a 12 GB tmpfs (RAM) and one dir per --name filled it (2026-12-01);
# dirs of names unused for 3 days are removed
W=/var/tmp/ratos-esp-build-$NAME
find /var/tmp -maxdepth 1 -name 'ratos-esp-build-*' -mtime +3 -exec rm -rf {} + 2>/dev/null || true
rm -rf /tmp/ratos-esp-build-* 2>/dev/null || true
ROOTFS=alpine-minirootfs-20260805-x86_64.tar.gz
ROOTFS_SHA256=5acac12c425a0817c1b6a79bdd5df4c73756fc8dc268eab32f8ba830872b835d
CACHE=$S/cache/alpine-hostbuild-v1.tar.gz
echo "job $SLURM_JOB_ID on $(hostname), $(nproc) cpus, name=$NAME, start $(date)"
mkdir -p "$ENVD" "$W" "$S/cache"
touch "$W"   # marks this name as in use for the 3-day pruning

enter() {  # run a command inside the rootfs, with the work dir at /work
	bwrap --unshare-user --uid 0 --gid 0 --bind "$ENVD/alpine" / --dev /dev --proc /proc --tmpfs /tmp \
		--bind "$W" /work --unshare-pid --die-with-parent \
		--setenv HOME /root --setenv PATH /usr/sbin:/usr/bin:/sbin:/bin \
		--setenv HOSTSRC /work/src/host --chdir /work "$@"
}

if [ ! -f "$ENVD/alpine/.ready" ]; then
	rm -rf "$ENVD/alpine"; mkdir -p "$ENVD/alpine" "$ENVD/dl"
	if [ -f "$CACHE" ]; then
		tar -xzf "$CACHE" -C "$ENVD/alpine"
		echo "toolchain: unpacked from $CACHE"
	else
		curl -sSfL -o "$ENVD/dl/$ROOTFS" "https://dl-cdn.alpinelinux.org/alpine/edge/releases/x86_64/$ROOTFS"
		echo "$ROOTFS_SHA256  $ENVD/dl/$ROOTFS" | sha256sum -c
		tar -xzf "$ENVD/dl/$ROOTFS" -C "$ENVD/alpine"
		printf 'https://dl-cdn.alpinelinux.org/alpine/edge/main\nhttps://dl-cdn.alpinelinux.org/alpine/edge/community\n' \
			> "$ENVD/alpine/etc/apk/repositories"
		cp /etc/resolv.conf "$ENVD/alpine/etc/resolv.conf"
		enter sh -c 'apk update -q && apk add -q build-base cmake samurai zlib-dev linux-headers'
		tar -czf "$CACHE.tmp" -C "$ENVD/alpine" . && mv "$CACHE.tmp" "$CACHE"
		echo "toolchain: built and cached at $CACHE"
	fi
	touch "$ENVD/alpine/.ready"
fi
enter sh -c 'echo "compiler: $(g++ --version | head -1); cmake $(cmake --version | head -1 | cut -d" " -f3)"'

# sources: copied with their timestamps so the build stays incremental
mkdir -p "$W/src"
cp -r --preserve=timestamps "$S/$NAME/src/." "$W/src/"
TARGETS=$(cat "$S/$NAME/targets.txt" 2>/dev/null || true)
# Default: everything ctest needs. mcu_probe and klink_probe are left out: they are serial-port
# tools for the laptop and use glibc-only termios2 ioctls that musl (this rootfs) does not have.
[ -n "$TARGETS" ] || TARGETS="ph_tests ph_tests_fixed oled_tests bench_gcode ratos_diff gcode_rt_tests gcode_rt_diff cfg_tests"
T0=$(date +%s)
enter sh -c "cmake -S src/host -B build -G Ninja >/work/cmake.log 2>&1 || { cat /work/cmake.log; exit 1; }
	ninja -C build -j$(nproc) ${TARGETS}"
echo "=== build ok in $(( $(date +%s) - T0 )) s"
if [ -s "$S/$NAME/runcmd.sh" ]; then
	cp "$S/$NAME/runcmd.sh" "$W/runcmd.sh"
	set +e
	enter sh -c 'cd build && sh /work/runcmd.sh' > "$S/$NAME/run.out" 2>&1
	RC=$?
	set -e
	echo "=== run exit $RC ($(wc -l < "$S/$NAME/run.out") lines in run.out)"
	exit $RC
else
	enter sh -c 'cd build && ctest --output-on-failure -j4'
fi
echo "JOB-OK $(date)"
