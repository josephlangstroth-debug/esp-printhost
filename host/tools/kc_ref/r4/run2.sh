set -e
S=/shared/home/hpc/ratos-esp/s2u
NAME=$1; GC=$2; WAIT=${3:-5}
cd $S/klipper
rm -f $S/out/$NAME.fifo; mkfifo $S/out/$NAME.fifo
{ sleep $WAIT; cat $GC; } > $S/out/$NAME.fifo &
python klippy/klippy.py /home/pi/printer_data/config/printer.cfg -i $S/out/$NAME.fifo -o $S/out/$NAME.serial -d $S/skr2.dict -d rpi=$S/out-linux/klipper.dict -v -l $S/out/$NAME.log; echo "klippy exit $?"
