#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Run a command inside the "noble" sandbox (Ubuntu 24.04 rootfs, Python 3.12.3, glibc 2.39, Klipper 2817b348, cffi, greenlet) on the jogelab
# cluster. Never run Klipper, cffi or greenlet code on the 2-core laptop. Contract 5.3 and amendments 34 and 56.
#
#   host/tools/kc_ref/kc_noble.sh --name N [--cpus C=1] [--mem MB=3000] [--time MIN=10] [--sync PATH]... [--fetch REMOTE_REL:LOCAL_DIR]... \
#       -- '<command run under sh inside the sandbox>'
#
# What it does (run from anywhere; the worktree is the one that holds this script):
#   1. on the cluster: mkdir -p /shared/home/hpc/ratos-esp/kc/work/<name>/{src,pi,out} and touch <work>/pi/.kc_noble_home (the marker that
#      kc_ref.py's build_pi requires before it wipes /home/pi: PH8)
#   2. rsyncs host/tools/kc_ref host/tools/kc_cmp host/tools/kc_num host/tools/kc_g3 host/tools/kc_twin host/test/kc (excluding out/) and every
#      --sync PATH (relative to the worktree root) to <work>/src. A path that does not exist in the worktree yet is skipped (its stale copy
#      on the cluster is removed), so the call works before the other tracks have created their directories.
#   3. writes the command to <work>/cmd.sh and runs `sh cmd.sh` as `srun -p x86 -w jogewindows -N1 -n1 -c C --mem=MB --time=MIN` under the
#      bwrap of evidence/s2u/sbx.sh: uid 1000, the noble rootfs, /shared/home/hpc/ratos-esp bound at the same path, a PRIVATE /home/pi bound
#      from <work>/pi (parallel runs never share save_variables files), PATH=<KC_INPUTS>/venv/bin:/usr/bin:/bin, PYTHONDONTWRITEBYTECODE=1,
#      cwd = <work>/src. Environment inside: KC_SRC=<work>/src (the copy root: files at $KC_SRC/host/...), KC_WORK=<work>, KC_INPUTS.
#   4. rsyncs each --fetch pair back: REMOTE_REL is RELATIVE TO $KC_WORK (never to the copy root; a job that generates repo files writes
#      them below $KC_WORK/<dir> and the caller fetches <dir>:host/...), LOCAL_DIR is the directory that receives the directory's
#      contents and must be an ABSOLUTE path (a relative one exits 2: `kc_noble: --fetch LOCAL_DIR must be absolute`; write "$ROOT/<dir>"
#      or "$PWD/<dir>"). Files are never deleted in LOCAL_DIR.
# KC_INPUTS defaults to /shared/home/hpc/ratos-esp/kc/inputs (created by kc_ref/setup_inputs.sh); while $KC_INPUTS/venv is absent the R4 kit
# /shared/home/hpc/ratos-esp/s2u (venv/, klipper/) is used instead, and the script says so on stderr.
# Exit code = the command's (a failed fetch after a successful command exits 1). Output goes to the terminal.
set -uo pipefail

usage() {
	echo "usage: kc_noble.sh --name N [--cpus C] [--mem MB] [--time MIN] [--sync PATH]... [--fetch REMOTE_REL:LOCAL_DIR]... -- '<command>'" >&2
	exit 2
}
die() { echo "kc_noble: $*" >&2; exit 1; }
# a path below a base: relative, no .. component
rel_ok() { case $1 in "" | /* | .. | ../* | */.. | */../*) return 1 ;; *) return 0 ;; esac; }

NAME=""; CPUS=1; MEM=3000; TIME=10; CMD=""
SYNC=(); FETCH=()
while [ $# -gt 0 ]; do
	case "$1" in
		--name) [ $# -ge 2 ] || usage; NAME=$2; shift 2 ;;
		--cpus) [ $# -ge 2 ] || usage; CPUS=$2; shift 2 ;;
		--mem) [ $# -ge 2 ] || usage; MEM=$2; shift 2 ;;
		--time) [ $# -ge 2 ] || usage; TIME=$2; shift 2 ;;
		--sync) [ $# -ge 2 ] || usage; SYNC+=("$2"); shift 2 ;;
		--fetch) [ $# -ge 2 ] || usage; FETCH+=("$2"); shift 2 ;;
		--) shift; CMD="$*"; break ;;
		*) echo "kc_noble: unknown argument: $1 (the command goes after --)" >&2; usage ;;
	esac
done
[ -n "$NAME" ] && [ -n "$CMD" ] || usage
case $NAME in [A-Za-z0-9]*) ;; *) echo "kc_noble: bad --name '$NAME'" >&2; usage ;; esac
case $NAME in *[!A-Za-z0-9._-]*) echo "kc_noble: bad --name '$NAME'" >&2; usage ;; esac
case $CPUS$MEM$TIME in *[!0-9]* | "") echo "kc_noble: --cpus, --mem and --time are whole numbers" >&2; usage ;; esac
for p in ${SYNC[@]+"${SYNC[@]}"}; do rel_ok "${p%/}" || { echo "kc_noble: --sync '$p' must be a path below the worktree root" >&2; usage; }; done
for pair in ${FETCH[@]+"${FETCH[@]}"}; do
	case $pair in *:*) ;; *) echo "kc_noble: --fetch '$pair' is not REMOTE_REL:LOCAL_DIR" >&2; usage ;; esac
	rel_ok "${pair%%:*}" || { echo "kc_noble: --fetch '$pair': REMOTE_REL is relative to \$KC_WORK, no leading / and no .." >&2; usage; }
	[ -n "${pair#*:}" ] || { echo "kc_noble: --fetch '$pair': LOCAL_DIR is empty" >&2; usage; }
	case ${pair#*:} in /*) ;; *) echo "kc_noble: --fetch LOCAL_DIR must be absolute" >&2; usage ;; esac
done

ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
H=jogelab
S=/shared/home/hpc/ratos-esp
W=$S/kc/work/$NAME
KC_INPUTS=${KC_INPUTS:-$S/kc/inputs}
SSH="ssh -o BatchMode=yes"

# 1. work directories; the same call tells whether $KC_INPUTS holds the venv
HAVE=$($SSH $H "mkdir -p $W/src $W/pi $W/out && touch $W/pi/.kc_noble_home && { [ -d $KC_INPUTS/venv ] && echo yes || echo no; }") || die "cannot reach $H or create $W"
if [ "$HAVE" != yes ]; then
	echo "kc_noble: $KC_INPUTS/venv is absent (setup_inputs.sh has not run); using the R4 kit $S/s2u as KC_INPUTS" >&2
	KC_INPUTS=$S/s2u
fi

# 2. the source copy: existing paths in one rsync (relative to the worktree root, -R keeps the layout), missing ones are skipped
cd "$ROOT" || die "cannot cd to $ROOT"
HAVEP=()
for p in host/tools/kc_ref host/tools/kc_cmp host/tools/kc_num host/tools/kc_g3 host/tools/kc_twin host/test/kc ${SYNC[@]+"${SYNC[@]}"}; do
	p=${p%/}
	if [ -e "$p" ]; then
		HAVEP+=("$p")
	else
		$SSH $H "rm -rf $W/src/$p" || die "cannot remove the stale copy of $p"
	fi
done
if [ ${#HAVEP[@]} -gt 0 ]; then
	rsync -aR --delete --exclude out/ --exclude __pycache__/ --exclude '*.pyc' -e "$SSH" "${HAVEP[@]}" "$H:$W/src/" || die "rsync to $W/src failed"
fi

# 3. the command and the sandbox launcher
printf '%s\n' "$CMD" | $SSH $H "cat > $W/cmd.sh" || die "cannot write $W/cmd.sh"
cat <<EOF | $SSH $H "cat > $W/run.sh" || die "cannot write $W/run.sh"
#!/bin/sh
ENVD=/var/tmp/ratos-esp-env-noble
exec bwrap --unshare-user --uid 1000 --gid 1000 --bind \$ENVD/root / --dev /dev --proc /proc --tmpfs /tmp \\
 --bind $S $S --bind $W/pi /home/pi --unshare-pid --die-with-parent \\
 --setenv HOME /home/pi --setenv PATH $KC_INPUTS/venv/bin:/usr/bin:/bin --setenv PYTHONDONTWRITEBYTECODE 1 \\
 --setenv KC_SRC $W/src --setenv KC_WORK $W --setenv KC_INPUTS $KC_INPUTS --chdir $W/src sh $W/cmd.sh
EOF
$SSH $H "srun -p x86 -w jogewindows -N1 -n1 -c $CPUS --mem=$MEM --time=$TIME -J $NAME sh $W/run.sh" < /dev/null
rc=$?

# 4. fetch, also after a failed command (its partial output helps); a failed fetch fails a successful run
frc=0
for pair in ${FETCH[@]+"${FETCH[@]}"}; do
	rel=${pair%%:*}; loc=${pair#*:}
	mkdir -p "$loc" && rsync -a -e "$SSH" "$H:$W/$rel/" "$loc/" || { echo "kc_noble: fetch of $rel into $loc failed" >&2; frc=1; }
done
if [ "$rc" -ne 0 ]; then exit "$rc"; fi
exit "$frc"
