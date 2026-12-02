#!/bin/bash
# Runs ON a compute node (called by run_l2.sh through srun). SPDX-License-Identifier: GPL-3.0-only
# Builds a Python venv from wheels (cffi, pyserial, greenlet, jinja2, markupsafe), then starts real klippy.py in batch
# mode (-i empty.gcode -o "$R/out.bin" -d dictionary) over a copy of a chain, with the l2_dump extras module loaded.
#   l2_node.sh <workdir> <chain-name>      workdir holds klippy/, klipper.dict, chains/<name>/, l2_dump.py
set -eu
W=$1; CHAIN=$2
V=/tmp/cfgl2-venv-$(id -u)
if [ ! -x "$V/bin/python" ] || ! "$V/bin/python" -c 'import cffi, serial, greenlet, jinja2, numpy' 2>/dev/null; then
	rm -rf "$V"; python3 -m venv "$V"
	"$V/bin/pip" install --no-cache-dir -q cffi pyserial greenlet jinja2 markupsafe numpy 2>&1 | tail -5
fi
R=$W/run-$CHAIN
rm -rf "$R"; mkdir -p "$R/home/printer_data/config" "$R/home/printer_data/gcodes"
cp -r "$W/chains/$CHAIN/." "$R/home/printer_data/config/"
cp -r "$W/klippy" "$R/klippy"
cp "$W/l2_dump.py" "$R/klippy/extras/l2_dump.py"
# RatOS symlinks its own klippy extensions (tree klippy/*.py) into klippy/extras (scripts/ratos-common.sh); same here, as copies
cp "$W"/ratos-klippy/*.py "$R/klippy/extras/"
cp -r "$W"/ratos-klippy/kinematics/*.py "$R/klippy/kinematics/"
: > "$R/empty.gcode"
# the Configurator writes the absolute path of a real install (/home/pi/printer_data/...) into [save_variables]; point it at the run dir
sed -i "s#/home/pi/printer_data#$R/home/printer_data#g" "$R/home/printer_data/config/printer.cfg" "$R/home/printer_data/config/RatOS.cfg"
printf '\n[l2_dump]\n' >> "$R/home/printer_data/config/printer.cfg"
cd "$R"
export HOME=$R/home L2_OUT=$R/l2-settings.json
DICTS=(-d "$W/klipper.dict")
# the host MCU ([mcu rpi]) has no dictionary here (no Linux-process MCU build); the SKR dictionary stands in for it: in batch
# mode klippy only reads the dictionary to build its command table, nothing is sent to a real MCU
if [ -f "$W/rpi.dict" ]; then DICTS+=(-d "rpi=$W/rpi.dict"); else DICTS+=(-d "rpi=$W/klipper.dict"); fi
set +e
timeout 120 "$V/bin/python" klippy/klippy.py -i empty.gcode -o "$R/out.bin" "${DICTS[@]}" -l "$R/klippy.log" "$R/home/printer_data/config/printer.cfg"
echo "klippy exit status $?"
tail -n 25 "$R/klippy.log" | cut -c1-300
ls -la "$R/l2-settings.json" 2>&1
