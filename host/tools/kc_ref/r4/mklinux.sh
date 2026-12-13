set -e
cd /shared/home/hpc/ratos-esp/s2u/klipper
printf 'CONFIG_LOW_LEVEL_OPTIONS=y\nCONFIG_MACH_LINUX=y\n' > ../linux.config
make KCONFIG_CONFIG=../linux.config OUT=../out-linux/ olddefconfig >/dev/null
make KCONFIG_CONFIG=../linux.config OUT=../out-linux/ -j8 2>&1 | tail -5
ls -la ../out-linux/klipper.dict
