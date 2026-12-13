S=/shared/home/hpc/ratos-esp/s2u
cd $S/klipper/klippy
python parsedump.py $S/skr2.dict $S/out/$1.serial > $S/out/$1.dump.txt 2>$S/out/$1.dump.err
python parsedump.py $S/out-linux/klipper.dict $S/out/$1.serial-rpi > $S/out/$1.dump-rpi.txt 2>>$S/out/$1.dump.err
wc -l $S/out/$1.dump*.txt
