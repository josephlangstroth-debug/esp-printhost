# SPDX-License-Identifier: GPL-3.0-only
"""kc_chan: the channel normaliser (contract 4.2, D6). Standard library only, no Klipper import.

Producers (kc_ref, later kc_run) write raw M records; this module derives the rest for both sides: the class, the decoded text and the
canonical order, and it is the one JSON-lines writer and reader of the M channels.

  hexfloat(x)                       the canonical 13-digit hex float (CPython float.hex)
  derive_class(rec, state)          'C' | 'S' | 'T<n>' | 'D<oid>' | 'X<oid>' (SPEC 5.1); `state` is the dict that learns endstop -> trsync
  class_sizes(recs)                 {class: count} of raw or canonical records, in canonical class order
  normalise_records(recs, cmds)     (canonical records, sizes); cmds = load_dict(path) or None (no dictionary check)
  normalise_dir(dir, dict_path)     rewrite m.jsonl and m2.jsonl in place, set meta.class_sizes, return the sizes
  read_channel(path) / write_channel(path, recs)
  CLI: kc_chan.py normalise --dir <d> --dict <f>      exit 0; 2 usage or unreadable input; 4 malformed

Text rule (contract 4.2 and amendment 63): text = `name k=v k=v` in dictionary order. An integer prints in decimal, a string argument
verbatim without quotes: an enumeration key (`pin=PB12`, which a Python-sent record carries as the key string and a decoded one
carries too) and a `%*s` buffer, which is a lowercase hex string in args (`write=0a0b`, an empty buffer `write=`). Text is derived data;
the bytes are the authority.
"""
import argparse
import json
import os
import re
import sys

KEYS = ('i', 'q', 'phase', 'py', 'name', 'bytes', 'args', 'min_clock', 'req_clock', 'notify_id', 'fo', 'cls', 'text', 'case')
RAW_KEYS = KEYS[:10]
STEP_NAMES = frozenset(('queue_step', 'set_next_step_dir', 'reset_step_clock'))
TRSYNC_NAMES = frozenset(('trsync_start', 'trsync_set_timeout', 'trsync_trigger'))
_HEX = re.compile(r'^(?:[0-9a-f]{2})*$')
_PARAM = re.compile(r'(\w+)=(%\S*)')
_RANK = {'C': 0, 'S': 1, 'T': 2, 'D': 3, 'X': 4}


class ChanError(ValueError):
    """A malformed channel, record or dictionary (the CLI's exit 4)."""


def hexfloat(x):
    return float(x).hex()


def _args_dict(rec):
    return {k: v for k, v in rec['args']}


def derive_class(rec, state):
    """Class of one record (SPEC 5.1 table). Phase C is C whatever the name. `endstop_home` carries its trsync only in the start message;
    the stop message has trsync_oid=0, so the first non-zero value of an endstop oid is learned in `state` (one dict per case, records fed
    in producer order). A record that cannot be placed raises ValueError('unclassifiable ...')."""
    phase = rec.get('phase')
    if phase == 'C':
        return 'C'
    if phase != 'R':
        raise ValueError('unclassifiable: phase %r is neither C nor R' % (phase,))
    name = rec['name']
    a = _args_dict(rec)
    try:
        if name in STEP_NAMES:
            return 'S'
        if name in TRSYNC_NAMES:
            return 'T%d' % a['oid']
        if name == 'stepper_stop_on_trigger':
            return 'T%d' % a['trsync_oid']
        if name == 'endstop_home':
            oid, t = a['oid'], a['trsync_oid']
            if t != 0:
                state[oid] = t
            elif oid in state:
                t = state[oid]
            else:
                raise ValueError('unclassifiable: endstop_home oid=%d stops before any start taught its trsync' % oid)
            return 'T%d' % t
        if 'tmcuart' in name or 'adxl345' in name:
            return 'X%d' % a['oid']
        return 'D%d' % a['oid']
    except KeyError as e:
        raise ValueError('unclassifiable: %s has no argument %s' % (name, e))
    except TypeError:
        raise ValueError('unclassifiable: %s has a non-integer oid argument' % name)


def class_order_key(cls):
    return (_RANK[cls[0]], int(cls[1:]) if len(cls) > 1 else 0)


def _derive_all(recs):
    """Classes of the records in producer order, state kept per case."""
    states, out = {}, []
    for idx, rec in enumerate(recs):
        try:
            cls = derive_class(rec, states.setdefault(rec.get('case', 0), {}))
        except ValueError as e:
            raise ChanError('record %d: %s' % (idx, e))
        out.append(cls)
    return out


def class_sizes(recs):
    """{class: count} over all records (all cases together), keys in canonical class order."""
    counts = {}
    for cls in _derive_all(recs):
        counts[cls] = counts.get(cls, 0) + 1
    return {c: counts[c] for c in sorted(counts, key=class_order_key)}


def load_dict(path):
    """{command name: [(argument name, is_buffer), ...]} from a dictionary file (the JSON identify data)."""
    with open(path, 'rb') as f:
        data = json.loads(f.read().decode('utf-8'))
    cmds = {}
    for fmt in data['commands']:
        name = fmt.split(' ', 1)[0]
        cmds[name] = [(m.group(1), m.group(2) == '%*s') for m in _PARAM.finditer(fmt)]
    return cmds


def _check(rec, idx, cmds):
    """Shape of one input record, and its name and argument names against the dictionary."""
    where = 'record %d' % idx
    if not isinstance(rec, dict):
        raise ChanError('%s is not an object' % where)
    for k in rec:
        if k not in KEYS:
            raise ChanError('%s has the unknown key %r' % (where, k))
    for k in RAW_KEYS:
        if k not in rec:
            raise ChanError('%s lacks the key %r' % (where, k))
    args = rec['args']
    if not isinstance(rec['name'], str) or not isinstance(args, list) or not all(
            isinstance(p, list) and len(p) == 2 and isinstance(p[0], str) and isinstance(p[1], (int, str)) and not isinstance(p[1], bool)
            for p in args):
        raise ChanError('%s has a malformed name or args' % where)
    if not isinstance(rec['bytes'], str) or not _HEX.match(rec['bytes']):
        raise ChanError('%s: bytes is not a lowercase hex string' % where)
    if cmds is None:
        return
    if rec['name'] not in cmds:
        raise ChanError('%s: %s is not in the dictionary' % (where, rec['name']))
    want = cmds[rec['name']]
    if [p[0] for p in args] != [w[0] for w in want]:
        raise ChanError('%s: %s has arguments %s, the dictionary has %s' % (where, rec['name'], [p[0] for p in args], [w[0] for w in want]))
    for (k, v), (_, is_buffer) in zip(args, want):
        if is_buffer and not (isinstance(v, str) and _HEX.match(v)):
            raise ChanError('%s: argument %s of %s is a buffer and must be a lowercase hex string' % (where, k, rec['name']))


def _text(rec):
    return ' '.join([rec['name']] + ['%s=%s' % (k, v) for k, v in rec['args']])


def normalise_records(recs, cmds=None):
    """Canonical records and class sizes. `fo` keeps the producer position (an existing one is kept, so a second pass changes nothing),
    `cls` is derived (a recorded one that differs is an error), `text` is rebuilt, `i` is the index in the canonical order, which groups
    by case, then class (C, S, T ascending, D ascending, X ascending), arrival order inside a class."""
    for idx, rec in enumerate(recs):
        _check(rec, idx, cmds)
    classes = _derive_all(recs)
    keyed = []
    for idx, (rec, cls) in enumerate(zip(recs, classes)):
        if 'cls' in rec and rec['cls'] != cls:
            raise ChanError('record %d: recorded class %r but it derives %r' % (idx, rec['cls'], cls))
        keyed.append(((rec.get('case', 0),) + class_order_key(cls), idx, cls))
    keyed.sort()                                    # the index is the tie-break: arrival order inside a class
    out = []
    for new_i, (_, idx, cls) in enumerate(keyed):
        rec = recs[idx]
        fo = rec.get('fo', idx)
        if isinstance(fo, bool) or not isinstance(fo, int):
            raise ChanError('record %d: fo is not an integer' % idx)
        o = {'i': new_i, 'q': rec['q'], 'phase': rec['phase'], 'py': rec['py'], 'name': rec['name'], 'bytes': rec['bytes'],
             'args': rec['args'], 'min_clock': rec['min_clock'], 'req_clock': rec['req_clock'], 'notify_id': rec['notify_id'],
             'fo': fo, 'cls': cls, 'text': _text(rec)}
        if 'case' in rec:
            o['case'] = rec['case']
        out.append(o)
    return out, class_sizes(out)


def read_channel(path):
    """The records of a JSON-lines channel file (integers stay exact: no float conversion)."""
    with open(path, 'rb') as f:
        data = f.read()
    try:
        text = data.decode('ascii')
    except UnicodeDecodeError:
        raise ChanError('%s is not ASCII' % path)
    lines = text.split('\n')
    if lines and lines[-1] == '':
        lines.pop()
    recs = []
    for n, line in enumerate(lines):
        try:
            recs.append(json.loads(line))
        except ValueError:
            raise ChanError('%s line %d is not JSON' % (path, n + 1))
    return recs


def _dump(obj):
    return (json.dumps(obj, separators=(',', ':'), ensure_ascii=True) + '\n').encode('ascii')


def _write_bytes(path, data):
    tmp = path + '.tmp'
    with open(tmp, 'wb') as f:
        f.write(data)
    os.replace(tmp, path)


def write_channel(path, recs):
    """One compact ASCII JSON object per line, keys as given; a temporary name is renamed over the file."""
    _write_bytes(path, b''.join(_dump(r) for r in recs))


def normalise_dir(d, dict_path):
    """Rewrite d/m.jsonl (and d/m2.jsonl when present) canonically; set `class_sizes` of d/meta.json (created with only that key when
    absent) to the sizes of m.jsonl, and return them. Nothing is written when any input is malformed. Both channels are checked against
    the one dictionary given."""
    cmds = load_dict(dict_path)
    results = {}
    for name in ('m', 'm2'):
        path = os.path.join(d, name + '.jsonl')
        if name == 'm2' and not os.path.exists(path):
            continue
        try:
            results[name] = normalise_records(read_channel(path), cmds)
        except ChanError as e:
            raise ChanError('%s: %s' % (path, e))
    meta_path = os.path.join(d, 'meta.json')
    meta = {}
    if os.path.exists(meta_path):
        with open(meta_path, 'rb') as f:
            meta = json.loads(f.read().decode('ascii'))
        if not isinstance(meta, dict):
            raise ChanError('%s is not an object' % meta_path)
    sizes = results['m'][1]
    meta['class_sizes'] = sizes
    for name, (recs, _) in results.items():
        write_channel(os.path.join(d, name + '.jsonl'), recs)
    _write_bytes(meta_path, _dump(meta))
    return sizes


def main(argv=None):
    p = argparse.ArgumentParser(prog='kc_chan.py')
    sub = p.add_subparsers(dest='cmd', required=True)
    n = sub.add_parser('normalise', help='canonical order, class and text for m.jsonl and m2.jsonl of a directory')
    n.add_argument('--dir', required=True)
    n.add_argument('--dict', required=True)
    try:
        a = p.parse_args(argv)
    except SystemExit as e:
        return e.code if isinstance(e.code, int) else 2
    try:
        sizes = normalise_dir(a.dir, a.dict)
    except ChanError as e:
        print('kc_chan: %s' % e, file=sys.stderr)
        return 4
    except (OSError, KeyError, ValueError) as e:
        print('kc_chan: cannot read the inputs: %s' % e, file=sys.stderr)
        return 2
    print('kc_chan: normalised %s (%d records, %d classes)' % (a.dir, sum(sizes.values()), len(sizes)))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
