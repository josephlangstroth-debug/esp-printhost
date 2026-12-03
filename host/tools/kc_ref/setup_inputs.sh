#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# One-time population of KC_INPUTS on the jogelab cluster (contract 7.3, 4.5 and amendments 49 and 59).
#
#   host/tools/kc_ref/setup_inputs.sh            create or refresh $KC_INPUTS (default /shared/home/hpc/ratos-esp/kc/inputs)
#   host/tools/kc_ref/setup_inputs.sh --check    recompute $KC_INPUTS/inputs.sha256; prints STALE <key> and exits 5 on a difference
#
# The laptop is only the driver: it runs ssh and rsync. Every cp -a, every sha256sum and the c_helper.so build run on the cluster
# (Slurm jobs s2-p0-in-prep, s2-p0-in-hash, s2-p0-in-chelper), never on the 2-core laptop, which could not hash the 286 MB RatOS tree.
#
# What it builds (create mode; every step is idempotent):
#   $KC_INPUTS/venv, klipper, ratos-configuration   cp -a of the R4 kit /shared/home/hpc/ratos-esp/s2u (copied once; an existing copy is kept)
#   $KC_INPUTS/klipper/klippy/extras|kinematics     the nine RatOS symlinks of r4/run1.sh, pointing into $KC_INPUTS/ratos-configuration
#   $KC_INPUTS/klipper/klippy/chelper/c_helper.so   prebuilt by one chelper.get_ffi() call inside the noble sandbox (kc_noble.sh)
#   $KC_INPUTS/owner/{printer.cfg,RatOS.cfg,ratos-variables.cfg}   rsync from the laptop Configurator output
#   $KC_INPUTS/dict/skr2.dict, dict/linux.dict       rsync from the laptop (skr2-firmware/klipper.dict, evidence/dicts/linux-process.dict)
#   $KC_INPUTS/baseline/{t4,base,gap0.02,gap0.5,gap2.0}.serial   the real-time baselines of G0 stages 4 and 6, copied once from
#                                                    s2u/out and s2d/out and made read-only (a later job that overwrites the originals
#                                                    cannot change what is compared)
#   $KC_INPUTS/inputs.sha256                         "<sha256>  <key>" lines sorted by key, keys of contract 4.5:
#                                                    input:owner/<f> input:ratos-tree input:dict/<f> input:klipper-tree
#                                                    input:klipper/klippy/<f> input:baseline/<f>
# Tree hash (input:ratos-tree and input:klipper-tree): sha256 of the listing "<sha256>  <relative path>" of every regular file and file
# symlink below the directory (symlinks hashed through the link), sorted bytewise by relative path, no leading "./", one line each.
# input:klipper-tree is taken over $KC_INPUTS/klipper/klippy as it stands (symlinks and c_helper.so included, no __pycache__).
#
# Q8 (F2 1.4): the Configurator tree stage2-groundwork/configurator/src/configuration exists only on the laptop. It is rsynced to
# /shared/home/hpc/ratos-esp/kc/scratch/q8-configurator/ and hashed there. The line
#     ratos-tree: R4 <sha256> configurator <sha256> [same|DIFFER]
# compares it with the R4 tree that produced the reference (the R4 tree is the reference either way). --check does not rsync again; it
# prints the line only while the scratch copy exists.
# Last line on success: "setup_inputs: ok (<n> inputs)". Exit 0 ok; 1 a step failed; 2 usage; 5 STALE (--check).
set -uo pipefail

HERE=$(cd "$(dirname "$0")" && pwd)
S=/shared/home/hpc/ratos-esp
KC_INPUTS=${KC_INPUTS:-$S/kc/inputs}
LAP=${KC_LAPTOP_BASE:-/home/joseph/klipper-esp32-full}
H=jogelab
SSH="ssh -o BatchMode=yes"
SCRATCH=$S/kc/scratch
REMOTE=$SCRATCH/setup_inputs.remote.sh

die() { echo "setup_inputs: $*" >&2; exit 1; }
MODE=create
case "${1:-}" in
	"") ;;
	--check) MODE=check ;;
	*) echo "usage: setup_inputs.sh [--check]" >&2; exit 2 ;;
esac
[ $# -le 1 ] || { echo "usage: setup_inputs.sh [--check]" >&2; exit 2; }
case $KC_INPUTS in /shared/home/hpc/ratos-esp/*) ;; *) die "KC_INPUTS must be below $S" ;; esac

# the script that runs on the cluster nodes (sent fresh on every call, so it never drifts from this driver)
read -r -d '' REMOTE_SCRIPT <<'EOS'
#!/bin/bash
# runs on a cluster node: setup_inputs.remote.sh prep|hash <KC_INPUTS> <S> [create|check]
set -euo pipefail
CMD=$1; KI=$2; S=$3; MODE=${4:-create}
export LC_ALL=C

# sha256 of the sorted "<sha256>  <relative path>" listing of a directory (files and file symlinks)
treehash() { (cd "$1" && find . \( -type f -o -type l \) -printf '%P\n' | sort | xargs -d '\n' sha256sum | sha256sum | cut -d' ' -f1); }
filehash() { sha256sum "$1" | cut -d' ' -f1; }

case $CMD in
prep)
	cp_once() { # src dst: copy only when dst is absent; a temp name makes an interrupted copy invisible
		if [ ! -d "$2" ]; then rm -rf "$2.tmp"; cp -a "$1" "$2.tmp"; mv "$2.tmp" "$2"; echo "copied $1 -> $2"; else echo "kept $2"; fi
	}
	mkdir -p "$KI/owner" "$KI/dict" "$KI/baseline"
	cp_once "$S/s2u/venv" "$KI/venv"
	cp_once "$S/s2u/klipper" "$KI/klipper"
	cp_once "$S/s2u/ratos-configuration" "$KI/ratos-configuration"
	# the nine RatOS symlinks of r4/run1.sh, into the private copy and the private ratos-configuration
	cd "$KI/klipper/klippy/extras"
	for f in ratos ratos_homing named_offsets fastconfig gcode_shell_command resonance_generator z_offset_probe ratos_dual_carriage_extras; do
		[ -f "$KI/ratos-configuration/klippy/$f.py" ] || { echo "setup_inputs: missing $KI/ratos-configuration/klippy/$f.py" >&2; exit 1; }
		ln -sfn "$KI/ratos-configuration/klippy/$f.py" "$f.py"
	done
	[ -f "$KI/ratos-configuration/klippy/kinematics/ratos_hybrid_corexy.py" ] || { echo "setup_inputs: missing ratos_hybrid_corexy.py" >&2; exit 1; }
	ln -sfn "$KI/ratos-configuration/klippy/kinematics/ratos_hybrid_corexy.py" ../kinematics/ratos_hybrid_corexy.py
	find "$KI/klipper/klippy" -name __pycache__ -prune -exec rm -rf {} +
	# real-time baselines: copied once, then read-only
	for pair in t4:s2u/out/t4 base:s2d/out/base gap0.02:s2d/out/gap0.02 gap0.5:s2d/out/gap0.5 gap2.0:s2d/out/gap2.0; do
		n=${pair%%:*}; src=$S/${pair#*:}.serial
		[ -f "$src" ] || { echo "setup_inputs: missing baseline $src" >&2; exit 1; }
		if [ ! -e "$KI/baseline/$n.serial" ]; then cp -a "$src" "$KI/baseline/$n.serial.tmp"; chmod a-w "$KI/baseline/$n.serial.tmp"; mv "$KI/baseline/$n.serial.tmp" "$KI/baseline/$n.serial"; fi
	done
	echo "prep done"
	;;
hash)
	T=$(mktemp -d "${TMPDIR:-/tmp}/kc-in.XXXXXX"); trap 'rm -rf "$T"' EXIT
	for d in ratos-configuration klipper/klippy; do [ -d "$KI/$d" ] || { echo "setup_inputs: $KI/$d is missing (run setup_inputs.sh without --check)" >&2; exit 1; }; done
	PIDS=()
	treehash "$KI/ratos-configuration" > "$T/ratos" & PIDS+=($!)
	treehash "$KI/klipper/klippy" > "$T/klippy" & PIDS+=($!)
	Q8=$S/kc/scratch/q8-configurator
	if [ -d "$Q8" ]; then treehash "$Q8" > "$T/conf" & PIDS+=($!); fi
	for p in "${PIDS[@]}"; do wait "$p" || { echo "setup_inputs: a tree hash failed" >&2; exit 1; }; done
	{
		for f in printer.cfg RatOS.cfg ratos-variables.cfg; do echo "input:owner/$f $(filehash "$KI/owner/$f")"; done
		echo "input:ratos-tree $(cat "$T/ratos")"
		echo "input:klipper-tree $(cat "$T/klippy")"
		for f in skr2.dict linux.dict; do echo "input:dict/$f $(filehash "$KI/dict/$f")"; done
		for f in mcu.py klippy.py reactor.py serialhdl.py chelper/__init__.py; do echo "input:klipper/klippy/$f $(filehash "$KI/klipper/klippy/$f")"; done
		for f in t4 base gap0.02 gap0.5 gap2.0; do echo "input:baseline/$f.serial $(filehash "$KI/baseline/$f.serial")"; done
	} | sort | awk '{print $2 "  " $1}' > "$T/new"
	# differences between the freshly computed listing and the stored one, as "<word> <key>" lines
	diffkeys() { # word
		awk -v w="$1" 'NR==FNR {old[$2]=$1; next} {new[$2]=$1} END {for (k in old) if (!(k in new) || new[k] != old[k]) print w, k; for (k in new) if (!(k in old)) print w, k}' \
			"$KI/inputs.sha256" "$T/new" | sort -u
	}
	if [ "$MODE" = check ]; then
		[ -f "$KI/inputs.sha256" ] || { echo "STALE inputs.sha256 (absent)"; exit 5; }
		d=$(diffkeys STALE)
		if [ -n "$d" ]; then echo "$d"; exit 5; fi
	else
		if [ -f "$KI/inputs.sha256" ]; then diffkeys CHANGED || true; fi
		cp "$T/new" "$KI/inputs.sha256.tmp"; mv "$KI/inputs.sha256.tmp" "$KI/inputs.sha256"
	fi
	if [ -s "$T/conf" ]; then
		r=$(cat "$T/ratos"); c=$(cat "$T/conf")
		if [ "$r" = "$c" ]; then v=same; else v=DIFFER; fi
		echo "ratos-tree: R4 $r configurator $c [$v]"
	fi
	echo "setup_inputs: ok ($(wc -l < "$KI/inputs.sha256") inputs)"
	;;
*) echo "usage: prep|hash" >&2; exit 2 ;;
esac
EOS

srun_job() { # name, then the remote arguments
	local n=$1; shift
	$SSH $H "srun -p x86 -N1 -n1 -c 3 --mem=2000 --time=20 -J $n bash $REMOTE $*" < /dev/null
}

$SSH $H "mkdir -p $SCRATCH" || die "cannot reach $H"
printf '%s\n' "$REMOTE_SCRIPT" | $SSH $H "cat > $REMOTE" || die "cannot write $REMOTE"

if [ $MODE = check ]; then
	srun_job s2-p0-in-hash "hash $KC_INPUTS $S check"
	exit $?
fi

# laptop-only sources: owner files, dictionaries, the Configurator tree (rsync only; nothing is computed here)
OWNER=$LAP/stage2-groundwork/configurator/out/owner
CONF=$LAP/stage2-groundwork/configurator/src/configuration
for f in "$OWNER/printer.cfg" "$OWNER/RatOS.cfg" "$OWNER/ratos-variables.cfg" "$LAP/skr2-firmware/klipper.dict" \
	"$LAP/stage2-groundwork/evidence/dicts/linux-process.dict"; do [ -f "$f" ] || die "missing laptop file $f"; done
[ -d "$CONF" ] || die "missing laptop directory $CONF"
$SSH $H "mkdir -p $KC_INPUTS/owner $KC_INPUTS/dict $SCRATCH/q8-configurator" || die "cannot create $KC_INPUTS"
rsync -a -e "$SSH" "$OWNER/printer.cfg" "$OWNER/RatOS.cfg" "$OWNER/ratos-variables.cfg" "$H:$KC_INPUTS/owner/" || die "rsync of the owner files failed"
rsync -a -e "$SSH" "$LAP/skr2-firmware/klipper.dict" "$H:$KC_INPUTS/dict/skr2.dict" || die "rsync of skr2.dict failed"
rsync -a -e "$SSH" "$LAP/stage2-groundwork/evidence/dicts/linux-process.dict" "$H:$KC_INPUTS/dict/linux.dict" || die "rsync of linux.dict failed"
rsync -a --delete -e "$SSH" "$CONF/" "$H:$SCRATCH/q8-configurator/" || die "rsync of the Configurator tree failed"

srun_job s2-p0-in-prep "prep $KC_INPUTS $S" || die "prep job failed"

# one get_ffi() call so that the first Klipper run does not rebuild c_helper.so (F2 7); it must happen before the tree is hashed
CHELPER=$(cat <<'EOC'
python -c "import sys; sys.path.insert(0, sys.argv[1] + '/klipper/klippy'); import chelper; chelper.get_ffi(); print('c_helper.so ready')" "$KC_INPUTS"
ls -l "$KC_INPUTS/klipper/klippy/chelper/c_helper.so"
EOC
)
KC_INPUTS=$KC_INPUTS "$HERE/kc_noble.sh" --name s2-p0-in-chelper --cpus 1 --mem 1500 --time 5 -- "$CHELPER" || die "c_helper.so prebuild failed"

srun_job s2-p0-in-hash "hash $KC_INPUTS $S create"
