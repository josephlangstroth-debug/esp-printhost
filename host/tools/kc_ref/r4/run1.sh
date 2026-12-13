set -e
S=/shared/home/hpc/ratos-esp/s2u
cd $S/klipper/klippy/extras
for f in ratos ratos_homing named_offsets fastconfig gcode_shell_command resonance_generator z_offset_probe ratos_dual_carriage_extras; do ln -sfn $S/ratos-configuration/klippy/$f.py $f.py; done
ln -sfn $S/ratos-configuration/klippy/kinematics/ratos_hybrid_corexy.py ../kinematics/ratos_hybrid_corexy.py
cd $S
NAME=$1; GC=$2
cd klipper
python klippy/klippy.py /home/pi/printer_data/config/printer.cfg -i $GC -o $S/out/$NAME.serial -d $S/skr2.dict -d rpi=$S/out-linux/klipper.dict -v -l $S/out/$NAME.log; echo "klippy exit $?"
