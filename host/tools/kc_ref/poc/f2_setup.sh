set -e
R=/shared/home/hpc/ratos-esp; U=$R/s2u; F=$R/s2p/f2
mkdir -p $F/k $F/out $F/pi/printer_data/config $F/pi/printer_data/gcodes $F/pi/printer_data/logs
[ -d $F/k/klippy ] || cp -a $U/klipper/klippy $F/k/klippy
for f in printer.cfg RatOS.cfg ratos-variables.cfg; do cp -a $U/pi/printer_data/config/$f $F/pi/printer_data/config/$f; done
ln -sfn $U/ratos-configuration $F/pi/printer_data/config/RatOS
ls -la $F $F/pi/printer_data/config
