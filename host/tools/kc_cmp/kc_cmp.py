#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""kc_cmp: the comparator of the kc reference harness (contract 5.2, 5.4, 5.5, SPEC 5.1). Standard library only; siblings rules, allow, manifest, kc_chan.

  kc_cmp.py compare   --ref <dir> --got <dir> [--channels m,m2,t,e,k,s,cfg,obj] [--classes S,C,...] [--cut config] [--p1-only] [--diff-count]
                      [--allow <allow.json>] [--gate Gn] [--manifest <refs.sha256>] [--context 20] [--s-objects <list>]
  kc_cmp.py self      --ref <dir>
  kc_cmp.py manifest  (--check | --update | --add <key>...) [--manifest <file>] [--inputs <dir>]
  kc_cmp.py normalise --dir <dir> --dict <dictionary file>
  kc_cmp.py neg-suite [--out <dir>]      the 45 mutations of neg_suite.py: each must make compare fail; prints `neg-suite: ok (45 mutations rejected, self-compare pass)`
  kc_cmp.py labels    [--cut config] --ref <dir>...      the distinct labels of the e.jsonl of each directory: `label <text>` lines in bytewise order,
                      then `labels: <n> distinct`; with --cut config only the rows up to the first config_end row (a file without one: exit 4)
  kc_cmp.py rekey-check --old <dir> --new <dir> [--ids a,b,...] [--strict]      a pre-re-key reference directory against the regenerated
                      one, per id: channels m, m2, k, s, t as `compare` does; e after dropping the rows load_hit, add_object, invoke,
                      config_end of the new side and the `i` key of both; meta.json without its volatile keys; one line
                      `kc_cmp rekey <id> [ok]` or `[FAIL: <tag>]` per id, then `kc_cmp: rekey PASS ids=<n>` or `kc_cmp: rekey FAIL (<n> ids)`.
                      --strict (both sides current references, contract 5.3): channels cfg and obj too (on both sides or neither, else
                      exit 4), and the whole e rows of both sides with only the `i` key removed

`compare` reads only the channel files named by --channels (m.jsonl, m2.jsonl, t.tape.jsonl, e.jsonl, k.jsonl, s.jsonl, settings.jsonl for cfg,
objects.jsonl for obj) from directories that are already normalised (`normalise` first); meta.json is optional. Default channels: all eight.
A channel file absent on both sides is `kc_cmp <ch> absent on both [ok]` (channel m excepted, below), on one side only exit 4; rule P6 applies
only where m2 exists. Channel m absent or empty on both sides is exit 4 (`malformed input: channel m is absent or empty on both sides`).
Output: the tape first, then m, m2, e, k, s, cfg, obj;
`kc_cmp <ch> <cls> <n>/<n> [ok]` or `... FAIL at class index <k>: ref `..` got `..` [FAIL: <tag>]` per class (a failing class is followed by
indented context lines: the role of the oid, the position, the tape row and G-code line behind a Python-sent record, `--context` records of
both sides), whole-channel rule lines, informational `[info]` lines (never decide), `diff-lines <n>` with --diff-count, and the verdict
`kc_cmp: PASS channels=<the compared channels> [classes=<..> when m was compared] [s-objects=<list> with --s-objects] [cut=config]` or
`kc_cmp: FAIL (<n> failing rules)`.
The failure tags of the line channels are `T tape`, `E events`, `K text`, `S status`, `CFG settings`, `OBJ objects`. A failing `t` line is
followed by `  gline: <i>` (PH9: the `i` of the last GLINE row of the reference tape before the failing row, `-` before the first).

--s-objects <list> (contract 5.3; needs channel s, else exit 2): each S line of both sides is projected before the line compare: it keeps
`i`, `cmd`, `pt`, `cpos` and a `status` of only the listed objects (the record's own order), and `cfg` only when the token `cfg` is listed;
`''` is the empty list (framing fields only, verdict `s-objects=-`). A listed name that no S record of either side holds is exit 4
(`malformed input: object <name> is in no S record`). The failing line prints the projected texts.

--p1-only: payload bytes and counts per class only (a side that comes from a raw serial file has no Python ints, clocks or queue ids).
--classes: channels m and m2 are restricted to the named classes (per-class rules and lines only; P5, P6 and the partition check need every
class and are skipped); a named class that is absent on both sides fails at class index 0 as `P2 count`.
--cut config: the config-phase compare of gate G4 (contract 5.4). It selects class C for m and m2 (an explicit --classes other than C is a
usage error), the e rows up to and including the first `config_end` row of each side (a side without one is exit 4; the class column of the
line is `cut`), the first K rows of k (K = the `k` field of that side's config_end row; a shorter file is exit 4; channel k needs channel e),
and the whole files of cfg and obj; channels s and t have no cut and are a usage error.
The reference directory is checked first against --manifest (default host/test/kc/refs.sha256 when that file exists; by default only a --ref
under <manifest dir>/ref/ is checked, so a scratch run dir named like a scenario is not; "under" is the path as written, made absolute, with no
link resolved, so host/test/kc/ref/<id> is checked although `ref` is a link to the cluster; an explicit --manifest checks any --ref): the
`ref/<dir name>/<f>` entries of files it holds or of channels being compared, and `tape/<dir name>.tape.jsonl` against `t.tape.jsonl`; a mismatch
prints `STALE <key>`, an absent file `MISSING <key>`, exit 3.

Exit codes: 0 pass; 1 differences; 2 usage; 3 stale reference or manifest; 4 malformed input (unparsable JSON, a channel file on one side
only, an unknown class, a malformed manifest or allow file, channel m absent or empty, a cut without its config_end row, an id on one side only,
an --s-objects name in no S record).
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import argparse  # noqa: E402
import json  # noqa: E402
import re  # noqa: E402

import allow as allow_mod  # noqa: E402
import kc_chan  # noqa: E402
import manifest as manifest_mod  # noqa: E402
import rules  # noqa: E402

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..'))
DEFAULT_ALLOW = os.path.join(ROOT, 'host', 'test', 'kc', 'allow.json')
DEFAULT_MANIFEST = os.path.join(ROOT, 'host', 'test', 'kc', 'refs.sha256')
FILES = {'m': 'm.jsonl', 'm2': 'm2.jsonl', 't': 't.tape.jsonl', 'e': 'e.jsonl', 'k': 'k.jsonl', 's': 's.jsonl',
         'cfg': 'settings.jsonl', 'obj': 'objects.jsonl'}
CANON = ('m', 'm2', 't', 'e', 'k', 's', 'cfg', 'obj')
REPORT = ('t', 'm', 'm2', 'e', 'k', 's', 'cfg', 'obj')
TAPE = FILES['t']
CUT_LABEL = 'cut'                                       # the class column of the e and k lines under --cut config
E_ADDED_BY_REKEY = frozenset(('load_hit', 'add_object', 'invoke', 'config_end'))     # the E row kinds the re-key adds (contract 5.3)
LABEL_FIELDS = {'event_handler': 'owner', 'invoke': 'owner', 'gcode_cmd': 'owner', 'timer': 'owner',
                'load_object': 'by', 'load_hit': 'by', 'add_object': 'by'}
CHANNEL_NAMES = ', '.join(CANON)
REKEY_TAG = re.compile(r'\[FAIL: ([^\]]+)\]\s*$')


class Usage(Exception):
    pass


class Stale(Exception):
    def __init__(self, lines):
        super().__init__('stale')
        self.lines = lines


# ---- loading --------------------------------------------------------------------------------------------------------------------

def read_lines(path):
    with open(path, 'rb') as f:
        data = f.read()
    try:
        text = data.decode('utf-8')
    except UnicodeDecodeError:
        raise kc_chan.ChanError('%s is not UTF-8' % path)
    lines = text.split('\n')
    if lines and lines[-1] == '':
        lines.pop()
    for n, ln in enumerate(lines):
        try:
            json.loads(ln)
        except ValueError:
            raise kc_chan.ChanError('%s line %d is not JSON' % (path, n + 1))
    return lines


def _int_or_none(v):
    return v is None or (isinstance(v, int) and not isinstance(v, bool))


def read_m(path):
    """The canonical records of an m or m2 file, checked for the fields the rules read."""
    recs = kc_chan.read_channel(path)
    for n, r in enumerate(recs):
        where = '%s record %d' % (path, n)
        if not isinstance(r, dict):
            raise kc_chan.ChanError('%s is not an object' % where)
        for k in ('q', 'phase', 'py', 'name', 'bytes', 'args', 'min_clock', 'req_clock', 'cls'):
            if k not in r:
                raise kc_chan.ChanError('%s lacks the key %r (is the directory normalised?)' % (where, k))
        if not isinstance(r['cls'], str) or not rules.CLASS_RE.match(r['cls']):
            raise kc_chan.ChanError('%s: unknown class %r' % (where, r['cls']))
        if not (isinstance(r['name'], str) and isinstance(r['bytes'], str) and isinstance(r['args'], list)
                and all(isinstance(p, list) and len(p) == 2 and isinstance(p[0], str) and isinstance(p[1], (int, str)) and not isinstance(p[1], bool)
                        for p in r['args'])):
            raise kc_chan.ChanError('%s has a malformed name, bytes or args' % where)
        if not (_int_or_none(r['q']) and _int_or_none(r['min_clock']) and _int_or_none(r['req_clock'])):
            raise kc_chan.ChanError('%s has a non-integer q or clock' % where)
    return recs


def check_canonical(path, recs):
    """`self`: i is the file index, cls is the derived class, and the file is in canonical order (case, then class)."""
    states, last = {}, None
    for idx, r in enumerate(recs):
        where = '%s record %d' % (path, idx)
        if r.get('i') != idx:
            raise kc_chan.ChanError('%s: i is %r, the file index is %d' % (where, r.get('i'), idx))
        try:
            cls = kc_chan.derive_class(r, states.setdefault(r.get('case', 0), {}))
        except (ValueError, KeyError) as e:
            raise kc_chan.ChanError('%s: %s' % (where, e))
        if cls != r['cls']:
            raise kc_chan.ChanError('%s: cls is %r but the record derives %r' % (where, r['cls'], cls))
        key = (r.get('case', 0),) + kc_chan.class_order_key(cls)
        if last is not None and key < last:
            raise kc_chan.ChanError('%s: out of canonical order (class %s after a later class)' % (where, cls))
        last = key


def load_channel(d, ch, canonical=False):
    path = os.path.join(d, FILES[ch])
    if ch in ('m', 'm2'):
        recs = read_m(path)
        if canonical:
            check_canonical(path, recs)
        return recs
    return read_lines(path)


# ---- context of a failing class -------------------------------------------------------------------------------------------------

class Tape:
    """The reference tape, read once when the first failing class needs it."""

    def __init__(self, path):
        self.sends, self.glines = {}, []
        with open(path, 'rb') as f:
            lines = f.read().decode('utf-8').split('\n')
        for ln in lines[1:]:
            if not ln:
                continue
            try:
                row = json.loads(ln)
            except ValueError:
                continue
            if row.get('fn') == 'serialqueue_send':
                try:
                    self.sends.setdefault(bytes(row['a'][2]).hex(), []).append(row['n'])
                except (KeyError, IndexError, TypeError, ValueError):
                    pass
            elif row.get('ev') == 'GLINE':
                self.glines.append((row['n'], row.get('i')))

    def behind(self, recs, rec):
        """(tape row n, GLINE i) behind a Python-sent record: its serialqueue_send row (the j-th row of its bytes for the j-th such record in
        producer order), and the last GLINE row before it. (None, None) for a record the C code made or one that has no row."""
        if not rec['py']:
            return None, None
        same = sorted((r for r in recs if r['py'] and r['bytes'] == rec['bytes']), key=lambda r: r.get('fo', r.get('i', 0)))
        j = next((x for x, r in enumerate(same) if r is rec), None)
        rows = self.sends.get(rec['bytes'], [])
        if j is None or j >= len(rows):
            return None, None
        n = rows[j]
        gl = None
        for gn, gi in self.glines:
            if gn >= n:
                break
            gl = gi
        return n, gl


def context_lines(f, ref, got, ref_dir, context, tape_box):
    R, G = rules.group(ref).get(f.label, []), rules.group(got).get(f.label, [])
    k = f.index
    rec = R[k] if k < len(R) else (G[k] if k < len(G) else None)
    out = []
    if rec is not None:
        args = dict((a, v) for a, v in rec['args'])
        oid = args.get('oid')
        if oid is None and f.label[0] in 'TDX':
            oid = int(f.label[1:])
        if oid is None:
            out.append('  role: the record has no oid')
        else:
            role = rules.role_of(ref, oid) or rules.role_of(got, oid)
            out.append('  role: oid %s is %s' % (oid, role or 'not named by any config_* record'))
    pos = []
    for side, L in (('ref', R), ('got', G)):
        if k < len(L):
            pos.append('%s i=%s fo=%s' % (side, L[k].get('i'), L[k].get('fo')))
    out.append('  position: class %s index %d (%s)' % (f.label, k, ', '.join(pos) or 'on neither side'))
    tape_path = os.path.join(ref_dir, TAPE)
    if os.path.isfile(tape_path) and k < len(R):
        if tape_box[0] is None:
            tape_box[0] = Tape(tape_path)
        n, gl = tape_box[0].behind(ref, R[k])
        out.append('  tape: n=%s GLINE=%s' % ('-' if n is None else n, '-' if gl is None else gl))
    before = context // 2
    for side, L in (('ref', R), ('got', G)):
        lo, hi = max(0, k - before), min(len(L), k + context - before)
        if context == 0 or lo >= hi:
            continue
        out.append('  %s records %d..%d of class %s:' % (side, lo, hi - 1, f.label))
        for idx in range(lo, hi):
            out.append('  %s %6d  %s' % ('*' if idx == k else ' ', idx, rules.text_of(L[idx])))
    return out


# ---- compare --------------------------------------------------------------------------------------------------------------------

def _timed_order(recs):
    py = [r for r in recs if r['py'] and r['req_clock'] is not None]
    return [r['cls'] for r in sorted(py, key=lambda r: (r['req_clock'], r.get('fo', r.get('i', 0))))] if py else None


def _blocks(d):
    try:
        with open(os.path.join(d, 'meta.json'), 'rb') as f:
            b = json.loads(f.read().decode('utf-8')).get('blocks')
        return b if isinstance(b, int) and not isinstance(b, bool) else None
    except (OSError, ValueError, AttributeError):
        return None


def _check_cut(cut, channels, classes):
    """The usage rules of --cut config (contract 5.4, amendment 7); returns the classes the cut selects."""
    if cut != 'config':
        raise Usage('--cut takes config')
    if 's' in channels or 't' in channels:
        raise Usage('--cut config does not apply to channel s or t')
    if 'k' in channels and 'e' not in channels:
        raise Usage('--cut config needs channel e when k is compared')
    if classes is not None and classes != ['C']:
        raise Usage('--cut config selects class C only')
    return ['C']


def _config_end(side, lines):
    """(index of the first config_end row, its `k`) of the lines of an e.jsonl; ChanError when there is none."""
    for n, ln in enumerate(lines):
        row = json.loads(ln)
        if isinstance(row, dict) and row.get('ev') == 'config_end':
            k = row.get('k')
            if isinstance(k, bool) or not isinstance(k, int) or k < 0:
                raise kc_chan.ChanError('malformed input: the config_end row of %s e.jsonl has no count k' % side)
            return n, k
    raise kc_chan.ChanError('malformed input: %s e.jsonl has no config_end row' % side)


def apply_cut(data, channels):
    """Replace the e and k lines of `data` by the config-phase slices (contract 5.4); cfg, obj, m and m2 are not touched here."""
    if 'e' not in channels:
        return
    er, eg = data['e'] if data['e'] is not None else ([], [])
    (nr, kr), (ng, kg) = _config_end('ref', er), _config_end('got', eg)
    data['e'] = (er[:nr + 1], eg[:ng + 1])
    if 'k' not in channels:
        return
    kref, kgot = data['k'] if data['k'] is not None else ([], [])
    for side, count, lines in (('ref', kr, kref), ('got', kg, kgot)):
        if count > len(lines):
            raise kc_chan.ChanError('malformed input: %s k.jsonl has %d lines, config_end says %d' % (side, len(lines), count))
    if data['k'] is not None:
        data['k'] = (kref[:kr], kgot[:kg])


def _gline_before(tape, row):
    """PH9: the `i` of the last GLINE row of the reference tape whose `n` is below `row`, as text; `-` when there is none."""
    gl = '-'
    for gn, gi in tape.glines:
        if gn >= row:
            break
        gl = str(gi)
    return gl


def compare(ref, got, channels, classes=None, p1_only=False, diff=False, allow_path=None, gate=None, manifest=None, context=20,
            canonical=False, strict_manifest=False, cut=None, s_objects=None):
    """Returns (stdout lines, exit code). Raises Usage, Stale, kc_chan.ChanError, allow.AllowError, manifest.ManifestError.
    `s_objects` (a list, possibly empty, or None) projects channel s on those objects first (contract 5.3)."""
    out, nfail = [], 0
    if s_objects is not None and 's' not in channels:
        raise Usage('--s-objects needs channel s')
    if cut is not None:
        classes = _check_cut(cut, channels, classes)
    if manifest is not None:
        stale = manifest_mod.check_ref(manifest, ref, {FILES[c] for c in channels}, strict_manifest)
        if stale:
            raise Stale(stale)
    data = {}
    for ch in channels:
        pr, pg = os.path.join(ref, FILES[ch]), os.path.join(got, FILES[ch])
        er, eg = os.path.isfile(pr), os.path.isfile(pg)
        if er != eg:
            raise kc_chan.ChanError('channel %s: %s exists on the %s side only' % (ch, FILES[ch], 'ref' if er else 'got'))
        if er:
            data[ch] = (load_channel(ref, ch, canonical), load_channel(got, ch, canonical))
        else:
            data[ch] = None
    if 'm' in data and (data['m'] is None or not (data['m'][0] or data['m'][1])):
        raise kc_chan.ChanError('malformed input: channel m is absent or empty on both sides')           # PH4
    if cut is not None:
        apply_cut(data, channels)
    patterns = []
    allow_errs = []
    if allow_path is None and os.path.isfile(DEFAULT_ALLOW):
        allow_path = DEFAULT_ALLOW
    if allow_path is not None:
        allow_mod.load(allow_path)
        allow_errs = allow_mod.validate(allow_path, gate)
        if not allow_errs:
            patterns = allow_mod.k_patterns(allow_path)
    tape_box = [None]
    sizes = None
    for ch in REPORT:
        if ch not in data:
            continue
        if data[ch] is None:
            out.append('kc_cmp %s absent on both [ok]' % ch)
            continue
        r, g = data[ch]
        if ch in ('m', 'm2'):
            fails = rules.check_m(r, g, p1_only, classes, ch)
            by_class = {f.label: f for f in fails if f.kind == 'class'}
            table = rules.class_table(r, g, classes)
            for cls, nr, _ in table:
                if cls in by_class:
                    out.append(rules.format_failure(by_class[cls]))
                    out += context_lines(by_class[cls], r, g, ref, context, tape_box)
                else:
                    out.append(rules.ok_line(ch, cls, nr))
            for f in fails:
                if f.kind == 'rule':
                    out.append(rules.format_failure(f))
            nfail += len(fails)
            if ch == 'm':
                sizes = [c for c, _, _ in table]
                if classes is None and not p1_only and _timed_order(r) != _timed_order(g):
                    out.append('kc_cmp m info cross-queue timed order differs [info]')
        else:
            if ch == 's' and s_objects is not None:
                unknown = rules.s_unknown(r, g, s_objects)
                if unknown is not None:
                    raise kc_chan.ChanError('malformed input: object %s is in no S record' % unknown)
                r, g = rules.project_s(r, s_objects), rules.project_s(g, s_objects)
            n, f, only_numbering = rules.compare_lines(ch, r, g, patterns if ch == 'k' else None)
            column = CUT_LABEL if cut is not None and ch in ('e', 'k') else ''
            if f:
                out.append(rules.format_failure(f._replace(label=column)))
                if ch == 't':                                                   # PH9: line 0 is the header, so line k is row k - 1
                    if tape_box[0] is None:
                        tape_box[0] = Tape(os.path.join(ref, TAPE))
                    out.append('  gline: %s' % _gline_before(tape_box[0], f.index - 1))
                if only_numbering:
                    out.append('kc_cmp %s %-3s differs only by numbering [info]' % (ch, column))
                nfail += 1
            else:
                out.append(rules.ok_line(ch, column, n))
    br, bg = _blocks(ref), _blocks(got)
    if br is not None and bg is not None:
        out.append('kc_cmp info blocks ref %d got %d [info]' % (br, bg))
    for msg in allow_errs:
        out.append('kc_cmp allow FAIL: %s [FAIL: P4 allow]' % msg)
        nfail += 1
    if diff:
        out.append('diff-lines %d' % (rules.diff_count(*data['m'], classes) if data.get('m') else 0))
    if nfail:
        out.append('kc_cmp: FAIL (%d failing rules)' % nfail)
        return out, 1
    shown = ','.join(c for c in CANON if data.get(c) is not None)           # PH4: only the channels that were compared
    out.append('kc_cmp: PASS channels=%s%s%s%s' % (shown, '' if sizes is None else ' classes=' + ','.join(sizes),
                                                     '' if s_objects is None else ' s-objects=' + (','.join(s_objects) or '-'),
                                                     '' if cut is None else ' cut=' + cut))
    return out, 0


# ---- labels ---------------------------------------------------------------------------------------------------------------------

def e_labels(d, cut):
    """The set of labels named by the rows of d/e.jsonl (contract 5.5); with cut config only the rows up to the first config_end row."""
    path = os.path.join(d, FILES['e'])
    if not os.path.isfile(path):
        raise kc_chan.ChanError('malformed input: %s has no e.jsonl' % d)
    try:
        lines = read_lines(path)
    except OSError as e:
        raise kc_chan.ChanError('malformed input: cannot read %s: %s' % (path, e))
    found, ended = set(), False
    for n, ln in enumerate(lines):
        row = json.loads(ln)
        if not isinstance(row, dict):
            raise kc_chan.ChanError('malformed input: %s line %d is not an object' % (path, n + 1))
        ev = row.get('ev')
        field = LABEL_FIELDS.get(ev)
        if field is not None:
            found.add(row.get(field))
        elif ev == 'send_event' and isinstance(row.get('handlers'), list):
            found.update(row['handlers'])
        elif ev == 'config_end':
            ended = True
            if cut:
                break
    if cut and not ended:
        raise kc_chan.ChanError('malformed input: %s has no config_end row' % path)
    return {x for x in found if isinstance(x, str)}


def labels(dirs, cut):
    """(stdout lines, exit code) of `kc_cmp.py labels`."""
    union = set()
    for d in dirs:
        if not os.path.isdir(d):
            raise Usage('%s is not a directory' % d)
    for d in dirs:
        union |= e_labels(d, cut)
    ordered = sorted(union, key=lambda s: s.encode('utf-8'))
    return ['label ' + x for x in ordered] + ['labels: %d distinct' % len(ordered)], 0


# ---- rekey-check ----------------------------------------------------------------------------------------------------------------

def _e_without(lines, drop_added):
    """The rows of an e.jsonl without their `i` key, re-serialised; `drop_added` first drops the row kinds the re-key adds."""
    out = []
    for ln in lines:
        row = json.loads(ln)
        if isinstance(row, dict):
            if drop_added and row.get('ev') in E_ADDED_BY_REKEY:
                continue
            row.pop('i', None)
        out.append(json.dumps(row, separators=(',', ':'), ensure_ascii=True))
    return out


def _both_or_neither(old, new, name):
    """Whether the file exists on both sides; ChanError when on one side only."""
    a, b = os.path.isfile(os.path.join(old, name)), os.path.isfile(os.path.join(new, name))
    if a != b:
        raise kc_chan.ChanError('malformed input: %s exists on the %s side only (%s, %s)' % (name, 'old' if a else 'new', old, new))
    return a


def _first_tag(lines):
    for ln in lines:
        m = REKEY_TAG.search(ln) if ln.startswith('kc_cmp') else None
        if m:
            return m.group(1)
    return 'compare'


def rekey_id(old, new, strict=False):
    """The failure tag of one id (None when the new reference is the old one plus the allowed differences). `strict` (contract 5.3:
    both sides are current references) also compares cfg and obj and the whole e rows, dropping only `i` on both sides."""
    lines, rc = compare(old, new, ['m', 'm2', 'k', 's', 't'] + (['cfg', 'obj'] if strict else []))
    if rc != 0:
        return _first_tag(lines)
    if _both_or_neither(old, new, FILES['e']):
        a = _e_without(read_lines(os.path.join(old, FILES['e'])), False)
        b = _e_without(read_lines(os.path.join(new, FILES['e'])), not strict)
        if a != b:
            return 'E events'
    if _both_or_neither(old, new, 'meta.json'):
        try:
            if manifest_mod.meta_hash(os.path.join(old, 'meta.json')) != manifest_mod.meta_hash(os.path.join(new, 'meta.json')):
                return 'META'
        except (ValueError, manifest_mod.Missing) as e:
            raise kc_chan.ChanError('malformed input: %s' % e)
    return None


def rekey_check(old, new, ids, strict=False):
    """(stdout lines, exit code) of `kc_cmp.py rekey-check`; ids None means every directory of `old`, bytewise; `strict` as rekey_id."""
    for d in (old, new):
        if not os.path.isdir(d):
            raise Usage('%s is not a directory' % d)
    if ids is None:
        ids = sorted((n for n in os.listdir(old) if os.path.isdir(os.path.join(old, n))), key=lambda s: s.encode('utf-8', 'surrogateescape'))
    for i in ids:
        for side, top in (('old', old), ('new', new)):
            if not os.path.isdir(os.path.join(top, i)):
                raise kc_chan.ChanError('malformed input: id %s is not a directory of --%s' % (i, side))
    out, failed = [], 0
    for i in ids:
        tag = rekey_id(os.path.join(old, i), os.path.join(new, i), strict)
        if tag is None:
            out.append('kc_cmp rekey %s [ok]' % i)
        else:
            out.append('kc_cmp rekey %s [FAIL: %s]' % (i, tag))
            failed += 1
    if failed:
        return out + ['kc_cmp: rekey FAIL (%d ids)' % failed], 1
    return out + ['kc_cmp: rekey PASS ids=%d' % len(ids)], 0


# ---- CLI --------------------------------------------------------------------------------------------------------------------------

def _csv(text, what):
    items = [x for x in text.split(',')]
    if not text or any(not x for x in items):
        raise Usage('%s: empty item in %r' % (what, text))
    return list(dict.fromkeys(items))


def build_parser():
    p = argparse.ArgumentParser(prog='kc_cmp.py', description='kc comparator (contract 5.2)')
    sub = p.add_subparsers(dest='cmd', required=True)
    c = sub.add_parser('compare', help='compare two normalised scenario output directories')
    c.add_argument('--ref', required=True)
    c.add_argument('--got', required=True)
    c.add_argument('--channels', default=','.join(CANON))
    c.add_argument('--classes')
    c.add_argument('--cut', choices=['config'], help='compare the config phase only (it selects class C; channels s and t cannot be cut)')
    c.add_argument('--p1-only', action='store_true')
    c.add_argument('--diff-count', action='store_true')
    c.add_argument('--allow')
    c.add_argument('--gate')
    c.add_argument('--manifest')
    c.add_argument('--context', type=int, default=20)
    c.add_argument('--s-objects', help="channel s keeps the framing fields and only these status objects (comma list; '' keeps none; "
                                       "the token cfg keeps the cfg hash); needs channel s")
    s = sub.add_parser('self', help='compare a directory with itself and check cls/i consistency')
    s.add_argument('--ref', required=True)
    m = sub.add_parser('manifest', help='check, update or add entries of refs.sha256')
    g = m.add_mutually_exclusive_group(required=True)
    g.add_argument('--check', action='store_true')
    g.add_argument('--update', action='store_true')
    g.add_argument('--add', nargs='+', metavar='KEY')
    m.add_argument('--manifest', default=DEFAULT_MANIFEST)
    m.add_argument('--inputs')
    n = sub.add_parser('normalise', help='canonical order, class and text for m.jsonl and m2.jsonl of a directory')
    n.add_argument('--dir', required=True)
    n.add_argument('--dict', required=True)
    z = sub.add_parser('neg-suite', help='apply the 45 mutations of neg_suite.py to an invented stream; each must make compare fail')
    z.add_argument('--out', help='keep the generated reference and mutated directories here; must be new, empty or a directory an earlier neg-suite run created (default: a temporary directory)')
    lb = sub.add_parser('labels', help='the distinct labels of the e.jsonl of each directory')
    lb.add_argument('--cut', choices=['config'], help='only the rows up to the first config_end row of each file')
    lb.add_argument('--ref', required=True, nargs='+', metavar='DIR')
    rk = sub.add_parser('rekey-check', help='compare a pre-re-key reference directory with the regenerated one')
    rk.add_argument('--old', required=True)
    rk.add_argument('--new', required=True)
    rk.add_argument('--ids', help='comma-separated scenario ids (default: every directory of --old)')
    rk.add_argument('--strict', action='store_true', help='both sides are current: whole e rows (only i dropped), also cfg and obj')
    return p


def _emit(lines):
    sys.stdout.write(''.join(ln + '\n' for ln in lines))
    sys.stdout.flush()


def main(argv=None):
    parser = build_parser()
    try:
        a = parser.parse_args(argv)
    except SystemExit as e:
        return e.code if isinstance(e.code, int) else 2
    try:
        if a.cmd == 'normalise':
            return kc_chan.main(['normalise', '--dir', a.dir, '--dict', a.dict])
        if a.cmd == 'neg-suite':
            import neg_suite
            try:
                lines, rc = neg_suite.main(a.out)
            except neg_suite.OutDirError as e:
                raise Usage('neg-suite --out: %s' % e)
            _emit(lines)
            return rc
        if a.cmd == 'labels':
            lines, rc = labels(a.ref, a.cut)
            _emit(lines)
            return rc
        if a.cmd == 'rekey-check':
            lines, rc = rekey_check(a.old, a.new, None if a.ids is None else _csv(a.ids, '--ids'), a.strict)
            _emit(lines)
            return rc
        if a.cmd == 'manifest':
            mode = 'check' if a.check else 'update' if a.update else 'add'
            lines, rc = manifest_mod.run(mode, a.manifest, a.inputs, a.add or ())
            _emit(lines)
            return rc
        if a.cmd == 'self':
            if not os.path.isdir(a.ref):
                raise Usage('%s is not a directory' % a.ref)
            present = [ch for ch in CANON if os.path.isfile(os.path.join(a.ref, FILES[ch]))]
            if not present:
                raise kc_chan.ChanError('%s holds no channel file' % a.ref)
            lines, rc = compare(a.ref, a.ref, present, canonical=True)
            _emit(lines)
            return rc
        channels = _csv(a.channels, '--channels')
        bad = [c for c in channels if c not in FILES]
        if bad:
            raise Usage('unknown channel %s (%s)' % (','.join(bad), CHANNEL_NAMES))
        classes = None
        if a.classes is not None:
            classes = _csv(a.classes, '--classes')
            bad = [c for c in classes if not rules.CLASS_RE.match(c)]
            if bad:
                raise Usage('not a class: %s' % ','.join(bad))
        if a.context < 0:
            raise Usage('--context must not be negative')
        if a.gate is not None and a.gate not in allow_mod.GATES:
            raise Usage('--gate must be one of G0..G12')
        for d in (a.ref, a.got):
            if not os.path.isdir(d):
                raise Usage('%s is not a directory' % d)
        if a.allow is not None and not os.path.isfile(a.allow):
            raise Usage('cannot read %s' % a.allow)
        if a.manifest is not None and not os.path.isfile(a.manifest):
            raise Usage('cannot read %s' % a.manifest)
        s_objects = None if a.s_objects is None else ([] if a.s_objects == '' else _csv(a.s_objects, '--s-objects'))
        manifest = a.manifest if a.manifest is not None else (DEFAULT_MANIFEST if os.path.isfile(DEFAULT_MANIFEST) else None)
        lines, rc = compare(a.ref, a.got, channels, classes, a.p1_only, a.diff_count, a.allow, a.gate, manifest, a.context,
                             strict_manifest=a.manifest is not None, cut=a.cut, s_objects=s_objects)
        _emit(lines)
        return rc
    except Usage as e:
        print('kc_cmp: %s' % e, file=sys.stderr)
        return 2
    except Stale as e:
        _emit(e.lines)
        return 3
    except (kc_chan.ChanError, allow_mod.AllowError, manifest_mod.ManifestError) as e:
        print('kc_cmp: %s' % e, file=sys.stderr)
        return 4
    except OSError as e:
        print('kc_cmp: cannot read the inputs: %s' % e, file=sys.stderr)
        return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
