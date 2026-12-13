# usage (inside sandbox): f2_run.sh NAME [GAP] [R2F]
set -e
R=/shared/home/hpc/ratos-esp; U=$R/s2u; F=$R/s2p/f2; N=$1
export KCREF_KLIPPY=$F/k/klippy KCREF_CFG=/home/pi/printer_data/config/printer.cfg KCREF_OUT=$F/out/$N \
  KCREF_FEED=$U/print.gcode KCREF_DICT=$U/skr2.dict KCREF_RPIDICT=$U/out-linux/klipper.dict KCREF_GAP=${2:-0} KCREF_R2F=${3:-5.0} KCREF_COST_MS=${4:-0}
rm -f $F/out/$N.*
S0=$(date +%s.%N)
python $F/kc_ref_poc.py; echo "klippy exit $?"
S1=$(date +%s.%N)
echo "wall $(echo "$S1 - $S0" | bc 2>/dev/null || python -c "print($S1-$S0)")"
cat $F/out/$N.vtime
python $F/k/klippy/parsedump.py $U/skr2.dict $F/out/$N.serial > $F/out/$N.dump.txt
wc -l $F/out/$N.dump.txt
