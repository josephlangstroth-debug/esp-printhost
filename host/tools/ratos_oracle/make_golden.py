#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Rebuild everything the RatOS oracle needs from nothing.

  python3 host/tools/ratos_oracle/make_golden.py            fetch + verify refs, build venv, generate, verify golden.sha256
  python3 host/tools/ratos_oracle/make_golden.py --update   same, but (re)write golden.sha256 instead of verifying it

Steps:
  1. fetch_refs.py: download the pinned RatOS config files and Klipper modules into host/test/ratos/ref/
     and verify them against refs.sha256 (needs the authenticated `gh` CLI the first time).
  2. create host/tools/ratos_oracle/.venv if missing, with the Jinja2 and MarkupSafe versions that the pinned
     Klipper lists in scripts/klippy-requirements.txt (no C compiler is used: see README).
  3. oracle.py --generate: write host/test/ratos/golden/{macros.json,ctx_*.json,cases.jsonl}.
  4. runtime_oracle.py --ratos --generate: write host/test/ratos/golden/{macros_raw.json,scenarios.json,streams.jsonl,
     streams_noeffects.jsonl} (the RatOS world of the macro runtime oracle; a few minutes).
  5. verify (or with --update, rewrite) golden.sha256.
Generation is deterministic: the same pinned inputs give byte-identical files.
"""
import argparse, hashlib, os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
REF_DIR = os.path.join(REPO_ROOT, 'host', 'test', 'ratos', 'ref')
GOLDEN_DIR = os.path.join(REPO_ROOT, 'host', 'test', 'ratos', 'golden')
VENV = os.path.join(HERE, '.venv')
VENV_PY = os.path.join(VENV, 'bin', 'python')
MANIFEST = os.path.join(HERE, 'golden.sha256')
GOLDEN_FILES = ['cases.jsonl', 'ctx_cold.json', 'ctx_printing.json', 'ctx_ready.json', 'macros.json',
                # the runtime oracle's RatOS world (runtime_oracle.py --ratos --generate)
                'macros_raw.json', 'scenarios.json', 'streams.jsonl', 'streams_noeffects.jsonl']

sys.path.insert(0, HERE)
import fetch_refs


def pins():
    """{'jinja2': '2.11.3', 'markupsafe': '1.1.1'} from the pinned Klipper's klippy-requirements.txt."""
    out = {}
    for line in open(os.path.join(REF_DIR, 'klippy', 'klippy-requirements.txt')):
        m = re.match(r'^(jinja2|markupsafe)==([0-9.]+)\s*$', line.strip(), re.I)
        if m:
            out[m.group(1).lower()] = m.group(2)
    if sorted(out) != ['jinja2', 'markupsafe']:
        raise SystemExit('could not read the Jinja2/MarkupSafe pins from klippy-requirements.txt')
    return out


def installed():
    try:
        r = subprocess.run([VENV_PY, '-I', '-c',
                            'import jinja2, markupsafe; print(jinja2.__version__, markupsafe.__version__, '
                            'markupsafe.escape.__module__)'], capture_output=True, text=True)
    except OSError:
        return None
    return r.stdout.split() if r.returncode == 0 else None


def ensure_venv(want):
    cur = installed()
    if cur and cur[0] == want['jinja2'] and cur[1] == want['markupsafe']:
        print('venv: ok (jinja2 %s, markupsafe %s, %s)' % tuple(cur))
        return
    if not os.path.exists(VENV_PY):
        print('venv: creating %s' % os.path.relpath(VENV, REPO_ROOT))
        subprocess.check_call([sys.executable, '-m', 'venv', VENV])
    env = dict(os.environ, PIP_DISABLE_PIP_VERSION_CHECK='1',
               CC='/bin/false', CXX='/bin/false')    # MarkupSafe 1.1.1 then falls back to pure Python: nothing is compiled here
    subprocess.check_call([VENV_PY, '-m', 'pip', 'install', '-q', '--no-cache-dir', '--force-reinstall', '--no-deps',
                           'Jinja2==' + want['jinja2'], 'MarkupSafe==' + want['markupsafe']], env=env)
    cur = installed()
    if not cur or cur[0] != want['jinja2'] or cur[1] != want['markupsafe']:
        raise SystemExit('venv: wrong versions installed: %s' % cur)
    if cur[2] != 'markupsafe._native':
        raise SystemExit('venv: MarkupSafe loaded a compiled speedups module (%s); remove %s and retry'
                         % (cur[2], VENV))
    print('venv: installed jinja2 %s, markupsafe %s (%s)' % tuple(cur))


def sha(path):
    return hashlib.sha256(open(path, 'rb').read()).hexdigest()


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--update', action='store_true', help='rewrite golden.sha256 instead of verifying it')
    args = ap.parse_args(argv)
    sys.stdout.reconfigure(line_buffering=True)    # keep our lines in order with the subprocesses' output

    # 1. references
    fetch_refs.main([])
    # 2. venv
    ensure_venv(pins())
    # 3. golden files
    subprocess.check_call([VENV_PY, '-I', os.path.join(HERE, 'oracle.py'), '--generate'])
    # 4. the runtime oracle's RatOS world
    subprocess.check_call([VENV_PY, '-I', os.path.join(HERE, 'runtime_oracle.py'), '--ratos', '--generate'])
    # 5. manifest
    got = {n: sha(os.path.join(GOLDEN_DIR, n)) for n in GOLDEN_FILES}
    if args.update:
        with open(MANIFEST, 'w') as f:
            f.write('# sha256 of the generated golden files (host/test/ratos/golden/, not committed: RatOS text).\n')
            f.write('# Rebuild and verify with: python3 host/tools/ratos_oracle/make_golden.py\n')
            for n in GOLDEN_FILES:
                f.write('%s  %s\n' % (got[n], n))
        print('golden.sha256 written')
        return 0
    if not os.path.exists(MANIFEST):
        raise SystemExit('golden.sha256 is missing: run with --update to create it')
    want = {}
    for line in open(MANIFEST):
        if line.strip() and not line.startswith('#'):
            h, n = line.rstrip('\n').split('  ', 1)
            want[n] = h
    bad = [n for n in GOLDEN_FILES if want.get(n) != got[n]]
    for n in GOLDEN_FILES:
        print('golden.sha256: %-16s %s  %s' % (n, got[n][:16], 'ok' if n not in bad else 'MISMATCH'))
    if bad or sorted(want) != sorted(GOLDEN_FILES):
        raise SystemExit('golden.sha256: verification FAILED: %s' % (bad or 'file list differs'))
    print('golden.sha256: verified (%d files)' % len(GOLDEN_FILES))
    return 0


if __name__ == '__main__':
    sys.exit(main())
