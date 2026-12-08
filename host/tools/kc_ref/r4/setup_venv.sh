#!/bin/bash
ENVD=/var/tmp/ratos-esp-env-noble; S=/shared/home/hpc/ratos-esp/s2u; O=/shared/home/hpc/ratos-esp/py312-noble-oracle
mkdir -p $S
bwrap --unshare-user --uid 1000 --gid 1000 --bind $ENVD/root / --dev /dev --proc /proc --tmpfs /tmp --bind /shared/home/hpc/ratos-esp /shared/home/hpc/ratos-esp --unshare-pid --die-with-parent --setenv HOME /tmp --setenv PATH /usr/bin:/bin sh -c '
set -e
rm -rf '$S'/venv
python3.12 -m venv --without-pip '$S'/venv
CC=/bin/false '$O'/bin/python -m pip --python '$S'/venv/bin/python install --no-cache-dir "cffi==1.17.1" "greenlet==3.0.3" "pyserial==3.4" "Jinja2==2.11.3" "markupsafe==1.1.1" numpy 2>&1 | tail -8
'$S'/venv/bin/python -m pip list 2>&1 | tail -3 || '$O'/bin/python -m pip --python '$S'/venv/bin/python list
'
