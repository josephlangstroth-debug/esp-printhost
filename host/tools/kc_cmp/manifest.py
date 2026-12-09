# SPDX-License-Identifier: GPL-3.0-only
"""refs.sha256 handling for kc_cmp (contract 4.5, amendments 49, 61, 64, 65). Standard library only.

  run(mode, manifest_path, inputs=None, keys=()) -> (stdout lines, exit code)     mode: 'check' | 'update' | 'add'
  check_ref(manifest_path, ref_dir) -> [line]                                     STALE/MISSING lines of one reference directory
  tree_hash(top), file_hash(path), meta_hash(path), mjsonl_hash(path), cmds_hash(path)

The manifest is `# python 3.12.3` first, more `# <label>: <value>` header lines, then `<64 hex>  <key>` entries sorted bytewise by key.
Layout: the manifest file lives in `<host>/test/kc/`; a repo key is a path below that directory (`ref/<id>/m.jsonl`, `tape/<id>.tape.jsonl`,
`scenarios/<class>/<id>.json`, `configs/<name>.kcfg`, `vectors/...`); `third_party/klipper_chelper/<f>` and
`third_party/klipper_libm/<f>` resolve against `<host>/`; `input:harness/<f>` is `<host>/tools/kc_ref/<f>`. The other `input:` keys need
`--inputs <dir>` ($KC_INPUTS) and are `UNCHECKED` without it: `input:owner/<f>`, `input:dict/<f>`, `input:klipper/<path>`,
`input:baseline/<f>` (files below the inputs directory), `input:ratos-tree` (tree hash of <inputs>/ratos-configuration),
`input:klipper-tree` (tree hash of <inputs>/klipper/klippy), `input:dict/<f>#cmds` (below).

Hash definitions
  file             sha256 of the bytes.
  tree             sha256 of the listing `<sha256>  <relative path>\\n` of every regular file and file symlink below the directory (a
                   symlink is hashed through the link), sorted bytewise by relative path, no leading `./`; the same as the `treehash`
                   function of host/tools/kc_ref/setup_inputs.sh (pinned by test_manifest.py), so `--check` agrees with inputs.sha256.
  meta.json        sha256 of the canonical JSON (sorted keys, compact) without `wall_s`, `blocks`, `drain_waited_ms`, `rss_kb`.
  m.jsonl, m2.jsonl  (`mjsonl_hash`, keys `ref/<id>/m.jsonl` and `ref/<id>/m2.jsonl`) each line parsed as JSON, the key `fo` (the
                   producer's position, which a re-run may change) removed, the line written again with
                   `json.dumps(obj, separators=(',',':'), ensure_ascii=True)`, sha256 of the lines each followed by one `\\n`.
  <dict>#cmds      sha256 of the canonical JSON (sorted keys, compact, ASCII) of the object {commands, responses, config, enumerations}
                   taken from the dictionary file (the version string, which holds build time and host, is left out).

Output: `STALE <key>` (hash differs), `MISSING <key>` (a repo-class file is absent), `UNKEYED <key>` (a present file of the key kinds
has no line), `UNCHECKED <key>` (an input key without --inputs: no failure), `UNKNOWN <key>`; last line `manifest: ok (...)` or
`manifest: FAIL (<n> problems)` for --check. Exit 0 ok; 3 a problem; 4 a malformed manifest; 2 an unreadable manifest or a bad call.
"""
import hashlib
import json
import os
import re

HEADER = '# python 3.12.3'
VOLATILE = ('wall_s', 'blocks', 'drain_waited_ms', 'rss_kb')
ENTRY = re.compile(r'^([0-9a-f]{64})  (\S.*)$')
REF_FILES = ('m.jsonl', 'm2.jsonl', 'k.jsonl', 's.jsonl', 'e.jsonl', 'settings.jsonl', 'objects.jsonl', 'meta.json')
MJSONL = ('m.jsonl', 'm2.jsonl')
VENDORED = ('klipper_chelper', 'klipper_libm')
INPUT_DIRS = ('owner', 'dict', 'baseline', 'klipper')
DICT_PARTS = ('commands', 'responses', 'config', 'enumerations')


class ManifestError(ValueError):
    """A malformed manifest (exit 4)."""


class Missing(Exception):
    """A file the key names is absent."""


class Unreachable(Exception):
    """The key needs --inputs and none was given."""


class Unknown(Exception):
    """A key of no known kind."""


# ---- hashes -------------------------------------------------------------------------------------------------------------------

def file_hash(path):
    h = hashlib.sha256()
    try:
        with open(path, 'rb') as f:
            for b in iter(lambda: f.read(1 << 20), b''):
                h.update(b)
    except (FileNotFoundError, NotADirectoryError, IsADirectoryError):
        raise Missing(path)
    return h.hexdigest()


def tree_hash(top):
    if not os.path.isdir(top):
        raise Missing(top)
    rels = []
    for dp, dns, fns in os.walk(top):
        for n in dns + fns:
            p = os.path.join(dp, n)
            if os.path.islink(p) and not os.path.exists(p):
                raise Missing(p)
            if os.path.isfile(p):
                rels.append(os.path.relpath(p, top))
    rels.sort(key=lambda s: s.encode('utf-8', 'surrogateescape'))
    listing = ''.join('%s  %s\n' % (file_hash(os.path.join(top, r)), r) for r in rels)
    return hashlib.sha256(listing.encode('utf-8', 'surrogateescape')).hexdigest()


def _canon(obj):
    return json.dumps(obj, sort_keys=True, separators=(',', ':'), ensure_ascii=True).encode('ascii')


def _json_file(path):
    try:
        with open(path, 'rb') as f:
            return json.loads(f.read().decode('utf-8'))
    except (FileNotFoundError, NotADirectoryError, IsADirectoryError):
        raise Missing(path)


def meta_hash(path):
    obj = _json_file(path)
    if isinstance(obj, dict):
        obj = {k: v for k, v in obj.items() if k not in VOLATILE}
    return hashlib.sha256(_canon(obj)).hexdigest()


def mjsonl_hash(path):
    """Hash of an m or m2 channel file without the `fo` key of its lines (contract 5.5). ValueError for a line that is not JSON."""
    try:
        with open(path, 'rb') as f:
            text = f.read().decode('utf-8')
    except (FileNotFoundError, NotADirectoryError, IsADirectoryError):
        raise Missing(path)
    lines = text.split('\n')
    if lines and lines[-1] == '':
        lines.pop()
    h = hashlib.sha256()
    for n, line in enumerate(lines, 1):
        try:
            obj = json.loads(line)
        except ValueError:
            raise ValueError('%s line %d is not JSON' % (path, n))
        if isinstance(obj, dict):
            obj.pop('fo', None)
        h.update((json.dumps(obj, separators=(',', ':'), ensure_ascii=True) + '\n').encode('ascii'))
    return h.hexdigest()


def cmds_hash(path):
    obj = _json_file(path)
    if not isinstance(obj, dict) or any(p not in obj for p in DICT_PARTS):
        raise ValueError('%s lacks one of %s' % (path, ', '.join(DICT_PARTS)))
    return hashlib.sha256(_canon({p: obj[p] for p in DICT_PARTS})).hexdigest()


# ---- keys -----------------------------------------------------------------------------------------------------------------------

class Layout:
    def __init__(self, manifest_path, inputs=None):
        self.kcdir = os.path.dirname(os.path.abspath(manifest_path))
        self.host = os.path.normpath(os.path.join(self.kcdir, '..', '..'))
        self.inputs = inputs


def _rel_ok(rel):
    return bool(rel) and not rel.startswith('/') and all(p not in ('', '.', '..') for p in rel.split('/'))


def key_ok(key):
    return bool(key) and key == key.strip() and '\n' not in key and '  ' not in key and (
        _rel_ok(key[len('input:'):]) if key.startswith('input:') else _rel_ok(key))


def compute(key, lay):
    """Hash of a key from the files on this machine. Raises Missing, Unreachable (needs --inputs), Unknown, or ValueError (cannot be hashed)."""
    if key.startswith('input:'):
        k = key[len('input:'):]
        if k.startswith('harness/'):
            return file_hash(os.path.join(lay.host, 'tools', 'kc_ref', k[len('harness/'):]))
        top = k.split('/', 1)[0]
        if k not in ('ratos-tree', 'klipper-tree') and top not in INPUT_DIRS:
            raise Unknown(key)
        if lay.inputs is None:
            raise Unreachable(key)
        if k == 'ratos-tree':
            return tree_hash(os.path.join(lay.inputs, 'ratos-configuration'))
        if k == 'klipper-tree':
            return tree_hash(os.path.join(lay.inputs, 'klipper', 'klippy'))
        if k.endswith('#cmds'):
            return cmds_hash(os.path.join(lay.inputs, k[:-len('#cmds')]))
        return file_hash(os.path.join(lay.inputs, k))
    if key.startswith(tuple('third_party/%s/' % d for d in VENDORED)):
        return file_hash(os.path.join(lay.host, key))
    if re.match(r'^ref/[^/]+/meta\.json$', key):
        return meta_hash(os.path.join(lay.kcdir, key))
    if re.match(r'^ref/[^/]+/m2?\.jsonl$', key):
        return mjsonl_hash(os.path.join(lay.kcdir, key))
    return file_hash(os.path.join(lay.kcdir, key))


def _repo_class(key):
    return not key.startswith('input:') or key.startswith('input:harness/')


def scan_keys(lay):
    """Keys of the key kinds of contract 4.5 for the files that are present."""
    out = []

    def listdir(p):
        try:
            return sorted(os.listdir(p), key=lambda s: s.encode('utf-8', 'surrogateescape'))
        except OSError:
            return []

    for d in listdir(os.path.join(lay.kcdir, 'ref')):
        for f in REF_FILES:
            if os.path.isfile(os.path.join(lay.kcdir, 'ref', d, f)):
                out.append('ref/%s/%s' % (d, f))
    for f in listdir(os.path.join(lay.kcdir, 'tape')):
        if f.endswith('.tape.jsonl') and os.path.isfile(os.path.join(lay.kcdir, 'tape', f)):
            out.append('tape/' + f)
    for c in listdir(os.path.join(lay.kcdir, 'scenarios')):
        for f in listdir(os.path.join(lay.kcdir, 'scenarios', c)):
            if f.endswith(('.json', '.gcode')) and os.path.isfile(os.path.join(lay.kcdir, 'scenarios', c, f)):
                out.append('scenarios/%s/%s' % (c, f))
    for f in listdir(os.path.join(lay.kcdir, 'configs')):                   # the scenario configs (contract 5.3, 5.5: D24)
        if f.endswith('.kcfg') and os.path.isfile(os.path.join(lay.kcdir, 'configs', f)):
            out.append('configs/' + f)
    for f in listdir(os.path.join(lay.host, 'tools', 'kc_ref')):
        if f.endswith('.py') and os.path.isfile(os.path.join(lay.host, 'tools', 'kc_ref', f)):
            out.append('input:harness/' + f)
    for d in VENDORED:
        mf = os.path.join(lay.host, 'third_party', d, 'MANIFEST.sha256')
        if not os.path.isfile(mf):
            continue
        out.append('third_party/%s/MANIFEST.sha256' % d)
        with open(mf, 'rb') as f:
            for line in f.read().decode('utf-8', 'replace').split('\n'):
                m = ENTRY.match(line)
                if m:
                    out.append('third_party/%s/%s' % (d, m.group(2)))
    return out


# ---- the file -------------------------------------------------------------------------------------------------------------------

def read(path):
    """(header lines, {key: hash}). ManifestError for a bad first line, a malformed or duplicate entry; OSError if unreadable."""
    with open(path, 'rb') as f:
        text = f.read().decode('utf-8')
    lines = text.split('\n')
    if lines and lines[-1] == '':
        lines.pop()
    if not lines or lines[0] != HEADER:
        raise ManifestError("%s: the first line is not '%s'" % (path, HEADER))
    headers, entries = [], {}
    for n, line in enumerate(lines, 1):
        if line.startswith('#'):
            headers.append(line)
            continue
        m = ENTRY.match(line)
        if not m:
            raise ManifestError('%s line %d is malformed' % (path, n))
        if m.group(2) in entries:
            raise ManifestError('%s line %d: duplicate key %s' % (path, n, m.group(2)))
        entries[m.group(2)] = m.group(1)
    return headers, entries


def render(headers, entries):
    keys = sorted(entries, key=lambda s: s.encode('utf-8', 'surrogateescape'))
    return ''.join(h + '\n' for h in headers) + ''.join('%s  %s\n' % (entries[k], k) for k in keys)


def write(path, headers, entries):
    data = render(headers, entries).encode('utf-8')
    try:
        with open(path, 'rb') as f:
            if f.read() == data:
                return
    except FileNotFoundError:
        pass
    tmp = path + '.tmp'
    with open(tmp, 'wb') as f:
        f.write(data)
    os.replace(tmp, path)


def _hash_or_problem(key, lay):
    """(hash, None) | (None, output line). The line starts with the word of the problem."""
    try:
        return compute(key, lay), None
    except Missing as e:
        word = 'MISSING' if _repo_class(key) else 'STALE'
        return None, '%s %s' % (word, key)
    except Unreachable:
        return None, 'UNCHECKED %s' % key
    except Unknown:
        return None, 'UNKNOWN %s' % key
    except (ValueError, OSError):
        return None, 'STALE %s' % key


def run(mode, manifest_path, inputs=None, keys=()):
    """The manifest operations of contract 5.2. Returns (stdout lines, exit code)."""
    lay = Layout(manifest_path, inputs)
    out = []
    if mode == 'add' and not os.path.exists(manifest_path):
        headers, entries = [HEADER], {}
    else:
        try:
            headers, entries = read(manifest_path)
        except ManifestError as e:
            return ['manifest: %s' % e], 4
        except OSError as e:
            return ['manifest: cannot read %s: %s' % (manifest_path, e)], 2
    if mode == 'add':
        bad = [k for k in keys if not key_ok(k)]
        if bad:
            return ['manifest: not a key: %s' % ', '.join(repr(k) for k in bad)], 2
        problems = added = 0
        new = dict(entries)
        for k in keys:
            h, prob = _hash_or_problem(k, lay)
            if h is None:
                out.append(prob)
                if not prob.startswith('UNCHECKED'):
                    problems += 1
            else:
                new[k] = h
                added += 1
        if problems:
            return out + ['manifest: add FAIL (%d problems, nothing written)' % problems], 3
        write(manifest_path, headers, new)
        return out + ['manifest: added %d keys (%d unchecked)' % (added, len(keys) - added)], 0
    unchecked = problems = checked = changed = 0
    new = dict(entries)
    for k in sorted(entries, key=lambda s: s.encode('utf-8', 'surrogateescape')):
        h, prob = _hash_or_problem(k, lay)
        if h is None:
            out.append(prob)
            if prob.startswith('UNCHECKED'):
                unchecked += 1
            else:
                problems += 1
            continue
        checked += 1
        if h != entries[k]:
            changed += 1
            if mode == 'check':
                out.append('STALE %s' % k)
                problems += 1
            else:
                new[k] = h
    if mode == 'check':
        have = set(entries)
        for k in sorted(scan_keys(lay), key=lambda s: s.encode('utf-8', 'surrogateescape')):
            if k not in have:
                out.append('UNKEYED %s' % k)
                problems += 1
                have.add(k)
        if problems:
            return out + ['manifest: FAIL (%d problems)' % problems], 3
        return out + ['manifest: ok (%d keys checked, %d unchecked)' % (checked, unchecked)], 0
    if problems:
        return out + ['manifest: update FAIL (%d problems, nothing written)' % problems], 3
    write(manifest_path, headers, new)
    return out + ['manifest: updated (%d keys changed, %d unchecked)' % (changed, unchecked)], 0


def check_ref(manifest_path, ref_dir, wanted=(), strict=False):
    """STALE / MISSING lines for the entries of the manifest that name the files of one reference directory (`ref/<dir name>/<f>`, and
    `tape/<dir name>.tape.jsonl` against `t.tape.jsonl`). A file the directory holds is always checked; an absent one is `MISSING` only when
    its file name is in `wanted` (the channel files the caller is about to read; an unlisted absent file such as meta.json is optional).
    Unless `strict` (the caller named the manifest explicitly), only a directory whose path is under <manifest dir>/ref/ is checked: a
    scratch run directory that merely shares a scenario's name (a real-time run compared against a committed serial) is not a stale reference.
    "Under" is decided on the path as the caller wrote it, made absolute but with no link resolved (os.path.abspath, never realpath):
    host/test/kc/ref is a link to the cluster's run directory (contract amendment 84), so the realpath of ref/<id> is never below the
    literal ref/ and a stale reference reached through the link was silently not checked."""
    _, entries = read(manifest_path)
    if not strict:
        base = os.path.join(os.path.abspath(os.path.dirname(manifest_path)), 'ref') + os.sep
        if not (os.path.abspath(ref_dir) + os.sep).startswith(base):
            return []
    ref_dir = os.path.normpath(ref_dir)
    rid = os.path.basename(ref_dir)
    out = []
    for key in sorted(entries, key=lambda s: s.encode('utf-8', 'surrogateescape')):
        if key.startswith('ref/%s/' % rid):
            name = key[len('ref/%s/' % rid):]
        elif key == 'tape/%s.tape.jsonl' % rid:
            name = 't.tape.jsonl'
        else:
            continue
        path = os.path.join(ref_dir, name)
        if not os.path.isfile(path):
            if name in wanted:
                out.append('MISSING %s' % key)
            continue
        try:
            got = meta_hash(path) if name == 'meta.json' else mjsonl_hash(path) if name in MJSONL else file_hash(path)
        except (ValueError, OSError, Missing):
            got = None
        if got != entries[key]:
            out.append('STALE %s' % key)
    return out
