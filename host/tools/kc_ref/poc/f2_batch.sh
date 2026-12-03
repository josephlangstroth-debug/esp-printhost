set -e; mkdir -p /shared/home/hpc/ratos-esp/s2p/f2/logs
F=/shared/home/hpc/ratos-esp/s2p/f2
for spec in "v2 0 5.0" "v3 0 5.0" "g002r4 0.02 4.0" "g002r5 0.02 5.0" "g05r4 0.5 4.0" "g05r5 0.5 5.0" "g20r4 2.0 4.0" "g20r5 2.0 5.0" "r05 0 0.5" "r25 0 2.5"; do
  set -- $spec
  sh $F/f2_run.sh $1 $2 $3 > $F/logs/$1.runlog 2>&1 || echo "FAILED $1"
  echo "$1 gap=$2 r2f=$3: $(tail -3 $F/logs/$1.runlog | tr '\n' ' ')"
done
