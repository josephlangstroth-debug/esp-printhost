# R4 reference scripts and the invented W1 input

These are the scripts that produced the real-Klipper runs of R4 (stage 2 groundwork, `evidence/s2u/`), copied verbatim; they are the
record of how real Klipper was run, not part of the harness. They run only on the jogelab cluster (paths are those of the R4 kit
`/shared/home/hpc/ratos-esp/s2u`, which stays as it is) and never on the laptop. `sbx.sh` wraps one shell command in the noble sandbox
(bwrap: Ubuntu 24.04 rootfs with Python 3.12.3 and glibc 2.39, uid 1000, `/shared/home/hpc/ratos-esp` bound at the same path, a private
`/home/pi` bound from `s2u/pi`, PATH led by the R4 venv). `setup_venv.sh` built that venv (cffi 1.17.1, greenlet 3.0.3, pyserial 3.4,
Jinja2 2.11.3, markupsafe 1.1.1 and an unpinned numpy, binary wheels only). `run1.sh` makes the nine RatOS symlinks in the Klipper
checkout (eight `klippy/extras` modules and one kinematics module, all pointing into `s2u/ratos-configuration`) and starts klippy with a
plain G-code file as `-i`; `run2.sh` starts klippy with `-i` a FIFO whose writer sleeps five seconds first (the delay lets the boot timers
fire before the G-code arrives), which is how the t4 and t5 reference runs were made. `dec.sh` decodes `out/<name>.serial` and
`.serial-rpi` with Klipper's `parsedump.py` and the two dictionaries; `mklinux.sh` built the Linux-process MCU dictionary
(`out-linux/klipper.dict`, the source of `dict/linux.dict`) from a two-line Kconfig. `print.gcode` is the invented 13-line W1 input (no
macro bodies; it calls two macros by name), also committed as `host/test/kc/scenarios/w/w1.gcode`. `kc_ref.py` replaces all of this with a
virtual-time launcher; `setup_inputs.sh` copies the R4 kit into `$KC_INPUTS` once.
