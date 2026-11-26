#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Build the ESP32-S3 firmware on the jogelab cluster and bring the images back. Never build the
# firmware on the laptop: it has 2 cores.
#
#   host/tools/jogelab-fw-build.sh --setup        one-time: install ESP-IDF v5.4.1 on the cluster
#   host/tools/jogelab-fw-build.sh                build the SKIPPER tier; images land in
#                                                 firmware/esp32s3/build-cluster/<name>/
#   host/tools/jogelab-fw-build.sh --name NAME    separate source copy and build dir (default main)
#
# The gitignored firmware/esp32s3/main/wifi_secrets.h is NOT sent to the cluster, so a cluster
# image has no Wi-Fi name or password compiled in. Set Wi-Fi on the board's /settings page; a
# board that already has it saved keeps it across an app update.
# components/klipper/klipper (gitignored, see fetch_klipper.sh) must exist locally; it is sent.
set -euo pipefail
NAME=main; SETUP=0
while [ $# -gt 0 ]; do
	case "$1" in
		--name) NAME=$2; shift 2 ;;
		--setup) SETUP=1; shift ;;
		*) echo "unknown argument: $1" >&2; exit 2 ;;
	esac
done
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
S=/shared/home/hpc/ratos-esp
H=jogelab
SSH="ssh -o BatchMode=yes"
wait_job() {  # prints the final state, returns 0 when COMPLETED
	local job=$1 state
	state=$($SSH $H "while :; do s=\$(sacct -j $job -X -n -o State | tr -d ' '); case \"\$s\" in ''|PENDING|RUNNING|COMPLETING) sleep 5 ;; *) break ;; esac; done; sacct -j $job -X -n -o State,Elapsed | tr -s ' '")
	echo "job $job: $state"
	$SSH $H "tail -n 45 $S/logs/slurm-$job.out"
	case "$state" in *COMPLETED*) return 0 ;; *) return 1 ;; esac
}
if [ "$SETUP" = 1 ]; then
	$SSH $H "mkdir -p $S/idf $S/logs"
	scp -q -o BatchMode=yes "$ROOT/host/tools/jogelab-idf-setup.sbatch" "$H:$S/idf/"
	wait_job "$($SSH $H "sbatch --parsable $S/idf/jogelab-idf-setup.sbatch")"
	exit $?
fi
[ -f "$ROOT/firmware/esp32s3/components/klipper/klipper/src/sched.c" ] || {
	echo "components/klipper/klipper is missing: run firmware/esp32s3/components/klipper/fetch_klipper.sh" >&2; exit 2; }
$SSH $H "mkdir -p $S/fw/$NAME/src/host $S/fw/$NAME/src/firmware/esp32s3 $S/logs"
rsync -a --delete -e "$SSH" --exclude build/ --exclude .venv/ --exclude test/ratos/ --exclude third_party/nlohmann/ \
	--exclude __pycache__/ "$ROOT/host/" "$H:$S/fw/$NAME/src/host/"
rsync -a --delete -e "$SSH" --exclude 'build*/' --exclude wifi_secrets.h --exclude sdkconfig --exclude sdkconfig.old \
	--exclude managed_components/ --exclude __pycache__/ --exclude '.git' \
	--exclude 'components/klipper/klipper/docs/' --exclude 'components/klipper/klipper/test/' \
	--exclude 'components/klipper/klipper/config/' --exclude 'components/klipper/klipper/lib/' \
	"$ROOT/firmware/esp32s3/" "$H:$S/fw/$NAME/src/firmware/esp32s3/"
JOB=$($SSH $H "sbatch --parsable --export=ALL,NAME=$NAME $S/fw/$NAME/src/host/tools/jogelab-fw.sbatch")
echo "jogelab firmware job $JOB (name $NAME)"
if wait_job "$JOB"; then
	OUT="$ROOT/firmware/esp32s3/build-cluster/$NAME"
	mkdir -p "$OUT"
	rsync -a --delete -e "$SSH" "$H:$S/fw/$NAME/out/" "$OUT/"
	(cd "$OUT" && sha256sum -c --quiet SHA256SUMS) && echo "images in $OUT (checksums verified)"
else
	exit 1
fi
