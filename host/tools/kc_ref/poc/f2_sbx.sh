#!/bin/bash
# usage: f2_sbx.sh '<cmd>'   (noble bwrap, same as s2u/sbx.sh but private /home/pi)
ENVD=/var/tmp/ratos-esp-env-noble; R=/shared/home/hpc/ratos-esp; F=$R/s2p/f2
exec bwrap --unshare-user --uid 1000 --gid 1000 --bind $ENVD/root / --dev /dev --proc /proc --tmpfs /tmp \
 --bind $R $R --bind $F/pi /home/pi --unshare-pid --die-with-parent \
 --setenv HOME /home/pi --setenv PATH $R/s2u/venv/bin:/usr/bin:/bin --setenv PYTHONDONTWRITEBYTECODE 1 --chdir $F sh -c "$1"
