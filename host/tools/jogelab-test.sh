#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Build and test host/ on the jogelab cluster. Never compile host/ on the laptop: it has 2 cores.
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
# 8 of the node's 16 cores per job (JOGELAB_CPUS overrides): with -c 16 every job took the whole node, and on 2026-12-01
# 312 jobs spent 6.0 h queued against 3.8 h running; most builds are incremental and take seconds
JOB=$($SSH $H "sbatch --parsable -c ${JOGELAB_CPUS:-8} --mem=${JOGELAB_MEM:-9000} --export=ALL,NAME=$NAME $S/$NAME/src/host/tools/jogelab-build.sbatch")
echo "jogelab job $JOB (name $NAME)"
STATE=$($SSH $H "while :; do s=\$(sacct -j $JOB -X -n -o State | tr -d ' '); case \"\$s\" in ''|PENDING|RUNNING|COMPLETING) sleep 3 ;; *) break ;; esac; done; sacct -j $JOB -X -n -o State,Elapsed | tr -s ' '")
echo "job $JOB: $STATE"
$SSH $H "tail -n 60 $S/logs/slurm-$JOB.out; if [ -s $S/$NAME/run.out ]; then echo '----- run output -----'; cat $S/$NAME/run.out; fi"
case "$STATE" in *COMPLETED*) exit 0 ;; *) exit 1 ;; esac
