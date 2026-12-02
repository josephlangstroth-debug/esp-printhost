#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Build and test host/ on the jogelab cluster, on whichever x86 node has room. Never compile host/ on the laptop: it has 2 cores.
#
#   host/tools/jogelab-test.sh                      build the test programs (incl. gcode_rt_diff), run ctest
#   host/tools/jogelab-test.sh --target ph_tests    build only that target (repeatable)
#   host/tools/jogelab-test.sh --run './ph_tests'   after the build, run this in the build dir
#                                                   ($HOSTSRC = the host/ sources); its output is printed
#   host/tools/jogelab-test.sh --name NAME          use a separate source copy and build dir, so two
#                                                   people or agents can build at the same time
# Exit status is the job's. The Slurm log is /shared/home/hpc/ratos-esp/logs/slurm-<job>.out
set -euo pipefail
NAME=main; TARGETS=(); RUNCMD=""
while [ $# -gt 0 ]; do
	case "$1" in
		--name) NAME=$2; shift 2 ;;
		--target) TARGETS+=("$2"); shift 2 ;;
		--run) RUNCMD=$2; shift 2 ;;
		*) echo "unknown argument: $1" >&2; exit 2 ;;
	esac
done
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
S=/shared/home/hpc/ratos-esp
H=jogelab
SSH="ssh -o BatchMode=yes"
$SSH $H "mkdir -p $S/$NAME/src/host $S/$NAME/src/firmware/esp32s3/components/ktft_oled $S/logs"
rsync -a --delete -e "$SSH" --exclude build/ --exclude .venv/ --exclude test/ratos/ref/ --exclude __pycache__/ \
	"$ROOT/host/" "$H:$S/$NAME/src/host/"
rsync -a --delete -e "$SSH" "$ROOT/firmware/esp32s3/components/ktft_oled/" \
	"$H:$S/$NAME/src/firmware/esp32s3/components/ktft_oled/"
# the tests read sample configs and G-code from docs/ (repo_file() in host/test/test_toolhead.cpp)
for d in docs/configs docs/bench; do
	$SSH $H "mkdir -p $S/$NAME/src/$d"
	rsync -a --delete -e "$SSH" "$ROOT/$d/" "$H:$S/$NAME/src/$d/"
done
printf '%s\n' "${TARGETS[*]:-}" | $SSH $H "cat > $S/$NAME/targets.txt"
printf '%s\n' "$RUNCMD" | $SSH $H "cat > $S/$NAME/runcmd.sh; [ -n '$RUNCMD' ] || : > $S/$NAME/runcmd.sh; rm -f $S/$NAME/run.out"
# Which node: the one this NAME last built on if it has room (its build dir makes the build incremental), otherwise the
# first with room in order of speed (full build from scratch: jogewindows 79 s on 8 cores, macstudio 95 s, jogelab-vm
# 106 s, beelink 230 s); if none has room, queue on jogewindows. JOGELAB_NODE / JOGELAB_CPUS / JOGELAB_MEM override.
PICK=$($SSH $H "S=$S NAME=$NAME bash -s" <<'PICKSCRIPT'
declare -A C=( [jogewindows]=8 [macstudio]=5 [jogelab-vm]=4 [beelink]=4 [mini-s]=4 )
declare -A M=( [jogewindows]=9000 [macstudio]=6000 [jogelab-vm]=3000 [beelink]=5000 [mini-s]=2300 )
last=$(cat "$S/$NAME/lastnode" 2>/dev/null || true)
for n in $last jogewindows macstudio jogelab-vm beelink mini-s; do
	[ -n "${C[$n]:-}" ] || continue
	i=$(sinfo -h -n "$n" -o "%C %t" | awk '{split($1,a,"/"); print ($2 ~ /^(idle|mix)/) ? a[2] : 0}')
	p=$(squeue -h -t PD -O "ReqNodes:40,NumCPUs:8" | awk -v n="$n" '$1 == n {s += $2} END {print s + 0}')   # queued for it already
	if [ $(( ${i:-0} - p )) -ge "${C[$n]}" ]; then echo "$n ${C[$n]} ${M[$n]}"; exit 0; fi
done
echo "jogewindows 8 9000"
PICKSCRIPT
)
read -r NODE CPUS MEM <<< "$PICK"
NODE=${JOGELAB_NODE:-$NODE}; CPUS=${JOGELAB_CPUS:-$CPUS}; MEM=${JOGELAB_MEM:-$MEM}
$SSH $H "echo $NODE > $S/$NAME/lastnode"
JOB=$($SSH $H "sbatch --parsable -p all -w $NODE -c $CPUS --mem=$MEM --export=ALL,NAME=$NAME $S/$NAME/src/host/tools/jogelab-build.sbatch")
echo "jogelab job $JOB (name $NAME, node $NODE, $CPUS cpus)"
STATE=$($SSH $H "while :; do s=\$(sacct -j $JOB -X -n -o State | tr -d ' '); case \"\$s\" in ''|PENDING|RUNNING|COMPLETING) sleep 3 ;; *) break ;; esac; done; sacct -j $JOB -X -n -o State,Elapsed | tr -s ' '")
echo "job $JOB: $STATE"
$SSH $H "tail -n 60 $S/logs/slurm-$JOB.out; if [ -s $S/$NAME/run.out ]; then echo '----- run output -----'; cat $S/$NAME/run.out; fi"
case "$STATE" in *COMPLETED*) exit 0 ;; *) exit 1 ;; esac
