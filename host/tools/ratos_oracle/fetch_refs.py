#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Fetch the pinned reference files and verify them against refs.sha256.

The RatOS configuration files carry no licence, so they are never committed: they are
downloaded at a pinned commit into the gitignored host/test/ratos/ref/ and checked against
the committed SHA-256 manifest (refs.sha256, hashes only).

  python3 fetch_refs.py            fetch what is missing, verify everything against refs.sha256
  python3 fetch_refs.py --update   (re)write refs.sha256 from what was fetched (first run only)

Network access goes through the authenticated `gh` CLI (gh api .../contents/PATH?ref=SHA).
"""
import argparse, base64, hashlib, json, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
REF_DIR = os.path.join(REPO_ROOT, 'host', 'test', 'ratos', 'ref')
MANIFEST = os.path.join(HERE, 'refs.sha256')

RATOS_REPO = 'Rat-OS/RatOS-configurator'
RATOS_COMMIT = '9a820c035a4f112a5c78087ab343b5523be62831'
KLIPPER_REPO = 'Rat-OS/klipper'
KLIPPER_COMMIT = '2817b348e23c779b68ae5f27f2b9b9af8cfcf0da'   # = 2817b348 (branch ratos/v2.1.x)

# The default V-Minion + BTT SKR 2 (STM32F429) set; paths relative to configuration/.
RATOS_FILES = """
4pin-fans/part-cooling-fan-25khz.cfg
boards/btt-skr-2-429/config-3z.cfg
boards/btt-skr-2-429/config.cfg
boards/rpi/config.cfg
extruders/lgx-lite.cfg
homing.cfg
hotends/dragonfly.cfg
macros.cfg
macros/calibration.cfg
macros/chamber_filter.cfg
macros/chamber_heater.cfg
macros/heatsoaking.cfg
macros/led_control.cfg
macros/load_filament.cfg
macros/mesh.cfg
macros/overrides.cfg
macros/parking.cfg
macros/priming.cfg
macros/unload_filament.cfg
macros/user-hooks.cfg
macros/util.cfg
printers/base.cfg
printers/v-minion/input-shaper-xy.cfg
printers/v-minion/macros.cfg
printers/v-minion/v-minion.cfg
sensors/adxl345.cfg
sensors/rpi-adxl345.cfg
shell-macros.cfg
steppers/ldo/36sth20-1004ahg/24v-0.7a-e.cfg
z-probe/probe.cfg
""".split()

KLIPPER_FILES = {   # local name under ref/klippy/  ->  path in the Klipper repo
    'gcode_macro.py': 'klippy/extras/gcode_macro.py',
    'configfile.py': 'klippy/configfile.py',
    'delayed_gcode.py': 'klippy/extras/delayed_gcode.py',
    'gcode.py': 'klippy/gcode.py',
    'toolhead.py': 'klippy/toolhead.py',
    'klippy.py': 'klippy/klippy.py',
    'pins.py': 'klippy/pins.py',
    'board_pins.py': 'klippy/extras/board_pins.py',
    'mcu.py': 'klippy/mcu.py',
    'stepper.py': 'klippy/stepper.py',
    'msgproto.py': 'klippy/msgproto.py',
    'reactor.py': 'klippy/reactor.py',
    'klippy-requirements.txt': 'scripts/klippy-requirements.txt',
}
for _n in ('heaters', 'gcode_move', 'pause_resume', 'virtual_sdcard', 'save_variables', 'respond',
           'display_status', 'idle_timeout', 'homing', 'homing_override', 'print_stats'):
    KLIPPER_FILES[_n + '.py'] = 'klippy/extras/' + _n + '.py'

# RatOS's own Python extensions (RatOS-configurator configuration/klippy/<name>), kept under ref/klippy/ratos/
RATOS_PY_FILES = ['ratos.py', 'named_offsets.py', 'ratos_homing.py', 'gcode_shell_command.py']


def targets():
    """[(local path relative to REF_DIR, repo, commit, path in repo)]"""
    out = [('config/' + p, RATOS_REPO, RATOS_COMMIT, 'configuration/' + p) for p in RATOS_FILES]
    out += [('klippy/' + k, KLIPPER_REPO, KLIPPER_COMMIT, v) for k, v in sorted(KLIPPER_FILES.items())]
    out += [('klippy/ratos/' + n, RATOS_REPO, RATOS_COMMIT, 'configuration/klippy/' + n) for n in RATOS_PY_FILES]
    return out


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def gh_fetch(repo, commit, path):
    r = subprocess.run(['gh', 'api', 'repos/%s/contents/%s?ref=%s' % (repo, path, commit), '--jq', '.content'],
                       capture_output=True)
    if r.returncode != 0:
        raise SystemExit('gh api failed for %s@%s:%s\n%s' % (repo, commit[:8], path, r.stderr.decode()))
    return base64.b64decode(r.stdout)


def read_manifest():
    if not os.path.exists(MANIFEST):
        return None
    m = {}
    for line in open(MANIFEST):
        line = line.rstrip('\n')
        if line and not line.startswith('#'):
            h, p = line.split('  ', 1)
            m[p] = h
    return m


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument('--update', action='store_true', help='write refs.sha256 from the fetched files')
    args = ap.parse_args(argv)
    manifest = None if args.update else read_manifest()
    fetched = cached = 0
    got = {}
    bad = []
    for local, repo, commit, path in targets():
        dest = os.path.join(REF_DIR, local)
        data = None
        if os.path.exists(dest):
            data = open(dest, 'rb').read()
            if manifest is not None and sha256(data) != manifest.get(local):
                data = None          # stale or tampered: fetch again
        if data is None:
            data = gh_fetch(repo, commit, path)
            os.makedirs(os.path.dirname(dest), exist_ok=True)
            with open(dest, 'wb') as f:
                f.write(data)
            fetched += 1
        else:
            cached += 1
        got[local] = sha256(data)
        if manifest is not None and got[local] != manifest.get(local):
            bad.append(local)
    if args.update or manifest is None:
        with open(MANIFEST, 'w') as f:
            f.write('# sha256 of the pinned reference files (fetch_refs.py). Hashes only: the files themselves are not committed.\n')
            f.write('# %s@%s  configuration/\n' % (RATOS_REPO, RATOS_COMMIT))
            f.write('# %s@%s\n' % (KLIPPER_REPO, KLIPPER_COMMIT))
            for local in sorted(got):
                f.write('%s  %s\n' % (got[local], local))
        print('refs.sha256 written (%d entries)' % len(got))
    else:
        extra = sorted(set(manifest) - set(got))
        if bad or extra:
            raise SystemExit('refs.sha256 MISMATCH: %s %s' % (bad, extra))
    print('refs: %d files fetched, %d already cached, %d total; hash check %s' %
          (fetched, cached, len(got), 'ok' if not bad else 'FAILED'))
    return 0


if __name__ == '__main__':
    sys.exit(main())
