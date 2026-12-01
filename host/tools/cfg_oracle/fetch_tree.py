#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Fetch the pinned RatOS configuration tree and verify it against ratos_tree.sha256.

The RatOS configuration carries no licence, so the tree is never committed: it is extracted from the tarball of
Rat-OS/RatOS-configurator at the pinned commit into the gitignored host/test/cfg/ref/tree/ and every file is checked
against the committed manifest (ratos_tree.sha256: SHA-256 and relative path only; design 12.4 / plan P4). The tarball
sha256 is printed as a hint only (GitHub does not promise byte-stable tarballs).

  python3 -I -X utf8 fetch_tree.py            fetch if the tree is missing or wrong, verify against the manifest
  python3 -I -X utf8 fetch_tree.py --update   write the manifest from what was fetched (first run only)
  python3 -I -X utf8 fetch_tree.py --tarball F  use the local tarball F instead of `gh api` (same verification)
"""
import hashlib, os, shutil, subprocess, sys, tarfile, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
HOST = os.path.dirname(os.path.dirname(HERE))
TREE = os.path.join(HOST, 'test', 'cfg', 'ref', 'tree')
MANIFEST = os.path.join(HERE, 'ratos_tree.sha256')
REPO = 'Rat-OS/RatOS-configurator'
COMMIT = '9a820c035a4f112a5c78087ab343b5523be62831'
TARBALL_HINT = 'fc34149e946ab9d8a661cf5b91b9fa5096e1cf268cd333db3ac2240363b60be9'


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


def walk(root):
    out = []
    for d, dirs, files in os.walk(root):
        dirs.sort()
        for n in sorted(files):
            p = os.path.join(d, n)
            out.append(os.path.relpath(p, root).replace(os.sep, '/'))
    return sorted(out)


def read_manifest():
    m = {}
    with open(MANIFEST, encoding='utf-8') as f:
        for line in f:
            if line.startswith('#') or not line.strip():
                continue
            sha, path = line.rstrip('\n').split('  ', 1)
            m[path] = sha
    return m


def verify(root):
    """Return a list of problems (empty = manifest ok)."""
    m = read_manifest()
    have = walk(root)
    bad = []
    for p in sorted(set(have) - set(m)):
        bad.append('extra file ' + p)
    for p in sorted(set(m) - set(have)):
        bad.append('missing file ' + p)
    for p in have:
        if p in m and sha256_file(os.path.join(root, p)) != m[p]:
            bad.append('sha256 differs ' + p)
    return bad


def fetch(tarball):
    scratch = tempfile.mkdtemp(prefix='cfgtree-')
    try:
        if tarball is None:
            tarball = os.path.join(scratch, 'src.tar.gz')
            with open(tarball, 'wb') as f:
                r = subprocess.run(['gh', 'api', 'repos/%s/tarball/%s' % (REPO, COMMIT)], stdout=f)
            if r.returncode != 0:
                raise SystemExit('gh api tarball failed (exit %d)' % r.returncode)
        tsha = sha256_file(tarball)
        print('tarball sha256 %s%s' % (tsha, '' if tsha == TARBALL_HINT else ' (differs from the hint %s; only a hint)' % TARBALL_HINT))
        ex = os.path.join(scratch, 'x')
        with tarfile.open(tarball) as t:
            members = [m for m in t.getmembers()]
            top = members[0].name.split('/')[0]
            for m in members:
                n = m.name.split('/', 1)[1] if '/' in m.name else ''
                if not (n == 'configuration' or n.startswith('configuration/')):
                    continue
                if m.issym() or m.islnk() or '..' in n.split('/'):
                    raise SystemExit('refusing link or path escape in tarball: ' + m.name)
                t.extract(m, ex)
        src = os.path.join(ex, top, 'configuration')
        if not os.path.isdir(src):
            raise SystemExit('tarball has no configuration/ directory')
        if os.path.isdir(TREE):
            shutil.rmtree(TREE)
        os.makedirs(os.path.dirname(TREE), exist_ok=True)
        shutil.move(src, TREE)
    finally:
        shutil.rmtree(scratch, ignore_errors=True)


def main(argv):
    update = '--update' in argv
    tarball = argv[argv.index('--tarball') + 1] if '--tarball' in argv else None
    if update or not os.path.isdir(TREE) or (os.path.exists(MANIFEST) and verify(TREE)):
        fetch(tarball)
    if update:
        with open(MANIFEST, 'w', encoding='utf-8', newline='\n') as f:
            f.write('# per-file SHA-256 of Rat-OS/RatOS-configurator %s configuration/ (plan P4)\n' % COMMIT)
            for p in walk(TREE):
                f.write('%s  %s\n' % (sha256_file(os.path.join(TREE, p)), p))
    bad = verify(TREE)
    if bad:
        print('\n'.join(bad[:20]))
        raise SystemExit('tree: manifest mismatch (%d problems)' % len(bad))
    ncfg = sum(1 for p in walk(TREE) if p.endswith('.cfg'))
    print('tree: %d cfg files, manifest ok' % ncfg)


if __name__ == '__main__':
    main(sys.argv[1:])
