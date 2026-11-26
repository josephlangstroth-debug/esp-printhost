#!/usr/bin/env bash
# Recreate components/klipper/klipper (gitignored): the Klipper MCU source at the commit the
# ESP32 port was written against, plus the local changes recorded in klipper-local.patch.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
. "$here/KLIPPER_COMMIT"
if [ -e "$here/klipper/src/sched.c" ]; then
    echo "components/klipper/klipper already present; delete it first to refetch" >&2
    exit 0
fi
rm -rf "$here/klipper"
git clone --no-checkout "$url" "$here/klipper"
git -C "$here/klipper" checkout --detach "$commit"
git -C "$here/klipper" apply "$here/klipper-local.patch"
echo "klipper at $commit with local patch applied"
