#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Builds and tests host/ on the jogelab cluster instead of the 2-core laptop, on whichever x86 node
# host/tools/jogelab-test.sh picks (jogewindows, jogelab-vm, beelink, mini-s). It copies the sources to
# /shared/home/hpc/ratos-esp/<NAME>/src first. No sudo anywhere. Two ways to build:
#   - jogewindows (bwrap and user namespaces work there): g++ from an Alpine rootfs entered through bwrap;
#   - the other nodes (user namespaces are blocked there): the node's own g++ with cmake and ninja from
#     /shared/home/hpc/ratos-esp/x86tools (PyPI wheels); on macstudio (aarch64, no compiler) g++ 15.3, cmake and ninja
#     from conda-forge in /shared/home/hpc/ratos-esp/arm64/env. Same tests, same counts (checked 2026-12-01).
#
#   NAME      which source copy to build (default "main"); build dir is kept per NAME on the
#             node's /tmp so the next job is incremental
#   <NAME>/targets.txt   cmake targets, one line (empty = all)
#   <NAME>/runcmd.sh     run in the build dir after the build; without it, ctest runs.
#                        $HOSTSRC is the host/ source dir. Its stdout is kept in <NAME>/run.out
#SBATCH -J ratos-esp
#SBATCH -p all
#SBATCH -c 8
#SBATCH --mem=9000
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
if command -v bwrap >/dev/null 2>&1 && unshare -Ur true 2>/dev/null; then MODE=bwrap; WD=/work; else MODE=native; WD=$W; fi
ROOTFS=alpine-minirootfs-20260805-x86_64.tar.gz
ROOTFS_SHA256=5acac12c425a0817c1b6a79bdd5df4c73756fc8dc268eab32f8ba830872b835d
CACHE=$S/cache/alpine-hostbuild-v1.tar.gz
echo "job $SLURM_JOB_ID on $(hostname), $(nproc) cpus, name=$NAME, start $(date)"
mkdir -p "$ENVD" "$W" "$S/cache"
touch "$W"   # marks this name as in use for the 3-day pruning

if [ $MODE = bwrap ]; then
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
else
if [ "$(uname -m)" = aarch64 ]; then   # macstudio: g++, cmake and ninja from conda-forge on /shared (no compiler on the node)
	TOOLS="$S/arm64/env/bin"; XENV="CC=$S/arm64/env/bin/gcc CXX=$S/arm64/env/bin/g++"
else                                    # x86: the node's own g++, cmake and ninja from /shared
	TOOLS="$S/x86tools/bin"; XENV=""
fi
enter() {  # native (user namespaces are blocked on this node)
	(cd "$W" && env HOME="$W" HOSTSRC="$W/src/host" PATH="$TOOLS:/usr/local/bin:/usr/bin:/bin" $XENV "$@")
}
fi
enter sh -c 'echo "mode '$MODE', compiler: $(g++ --version | head -1); cmake $(cmake --version | head -1 | cut -d" " -f3)"'

# sources: copied with their timestamps so the build stays incremental
mkdir -p "$W/src"
cp -r --preserve=timestamps "$S/$NAME/src/." "$W/src/"
TARGETS=$(cat "$S/$NAME/targets.txt" 2>/dev/null || true)
# Default: everything ctest needs. mcu_probe and klink_probe are left out: they are serial-port
# tools for the laptop and use glibc-only termios2 ioctls that musl (this rootfs) does not have.
[ -n "$TARGETS" ] || TARGETS="ph_tests ph_tests_fixed oled_tests bench_gcode ratos_diff gcode_rt_tests gcode_rt_diff cfg_tests plan_dump"
JOBS=$(nproc); MEMJ=$(( ${SLURM_MEM_PER_NODE:-9000} / 1200 )); [ $MEMJ -lt 1 ] && MEMJ=1; [ $MEMJ -lt $JOBS ] && JOBS=$MEMJ
T0=$(date +%s)
enter sh -c "cmake -S src/host -B build -G Ninja >$WD/cmake.log 2>&1 || { cat $WD/cmake.log; exit 1; }
	ninja -C build -j$JOBS ${TARGETS}"
echo "=== build ok in $(( $(date +%s) - T0 )) s"
if [ -s "$S/$NAME/runcmd.sh" ]; then
	cp "$S/$NAME/runcmd.sh" "$W/runcmd.sh"
	set +e
	enter sh -c "cd build && sh $WD/runcmd.sh" > "$S/$NAME/run.out" 2>&1
	RC=$?
	set -e
	echo "=== run exit $RC ($(wc -l < "$S/$NAME/run.out") lines in run.out)"
	exit $RC
else
	enter sh -c 'cd build && ctest --output-on-failure -j4'
fi
echo "JOB-OK $(date)"
