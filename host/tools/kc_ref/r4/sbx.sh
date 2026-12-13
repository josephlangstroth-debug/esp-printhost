#!/bin/bash
# usage: sbx.sh '<shell command run inside sandbox, cwd /shared/home/hpc/ratos-esp/s2u>'
ENVD=/var/tmp/ratos-esp-env-noble; S=/shared/home/hpc/ratos-esp/s2u
exec bwrap --unshare-user --uid 1000 --gid 1000 --bind $ENVD/root / --dev /dev --proc /proc --tmpfs /tmp \
 --bind /shared/home/hpc/ratos-esp /shared/home/hpc/ratos-esp --bind $S/pi /home/pi --unshare-pid --die-with-parent \
 --setenv HOME /home/pi --setenv PATH $S/venv/bin:/usr/bin:/bin --setenv PYTHONDONTWRITEBYTECODE 1 --chdir $S sh -c "$1"
