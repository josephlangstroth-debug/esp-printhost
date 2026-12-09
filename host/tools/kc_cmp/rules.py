# SPDX-License-Identifier: GPL-3.0-only
"""kc_cmp pass rules (SPEC 5.1 P1-P6, contract 5.2). Standard library plus the sibling kc_chan; no Klipper import.

  check_m(ref, got, p1_only=False, classes=None, ch='m') -> [Failure]    rules of channel m (or m2) over canonical records
  class_table(ref, got, classes=None) -> [(cls, n_ref, n_got)]            the classes that were compared, canonical order
  compare_lines(ch, ref_lines, got_lines, allow=None) -> (n, Failure|None, only_numbering)
  project_s(lines, objects) -> [line]                                     channel s projected on the --s-objects list (contract 5.3)
  s_unknown(ref_lines, got_lines, objects) -> name|None                   a listed object that no S record of either side holds
  diff_count(ref, got, classes=None) -> int                               the F2 metric of --diff-count (informational)
  format_failure(f) / ok_line(ch, cls, n)                                 the stdout lines

Per class (the `cls` field of the canonical records, file order inside a class, all cases of a twin file one after the other):
  P1 payload bytes equal in order; P2 same count, then name, argument names and values (for a record whose reference side is `py` true
  each integer value is compared modulo 2^32 on both sides: the reference holds the Python int of the command text, the other side the
  value decoded from the payload; names, order and non-integer values stay exact: contract Changes 65); P3 `min_clock`/`req_clock`
  equal where both sides are non-null, and a null on the got side is a P3 failure when the reference record was sent by Python (`py` true) and its clock is
  non-null (PH3: a core that drops the clocks of Python-sent records must not pass). The first failing position of a class selects the
  tag (P1 before P2 before P3 at one position; counts last: a class present on one side only fails at class index 0 with `<none>` for
  the missing side). Whole-channel rules, skipped under
  `classes` (they need every class) and under `p1_only`: P5 (allocate_oids count, finalize_config crc equal; channel m), P6 (every m2
  record is exactly allocate_oids count=0 then finalize_config crc=3912464276; both sides; channel m2) and the queue partition (the `q` of
  non-null records is a bijection with the classes, per side). P4 (the allow-list) is checked by kc_cmp.py through allow.py.
"""
import collections
import json
import re

import kc_chan

CLASS_RE = re.compile(r'^(?:C|S|T[0-9]+|D[0-9]+|X[0-9]+)$')
NONE = '<none>'
MOD32 = 2 ** 32
RPI_RECORDS = (('allocate_oids', [['count', 0]]), ('finalize_config', [['crc', 3912464276]]))
LINE_TAGS = {'t': 'T tape', 'e': 'E events', 'k': 'K text', 's': 'S status', 'cfg': 'CFG settings', 'obj': 'OBJ objects'}

# kind: 'class' (label = class, index = class index), 'line' (label '', index = line number), 'rule' (label = rule name, msg)
Failure = collections.namedtuple('Failure', 'ch tag kind label index ref got msg')


def _canon(obj):
    return json.dumps(obj, sort_keys=False, separators=(',', ':'), ensure_ascii=True)


def _reduced(args):
    """The argument pairs with every integer value reduced modulo 2^32 (Python's modulo: -1 gives 4294967295). A name, the order of the
    pairs and every value that is not an integer (a buffer is a hex string) are kept as they are. The pairs are valid here: read_m
    (kc_cmp.py) has checked that each one is a [name, int or str] list, so a malformed pair is a bug of the caller and raises."""
    return [[name, value % MOD32 if isinstance(value, int) else value] for name, value in args]


def _args_differ(r, g):
    """P2 on the arguments of one record pair. Exact, except that a class-C reference record sent by Python (`py` true, class `C`)
    holds the Python ints of the command text (`invert_step=-1`) while `kc_run` writes the value decoded from the payload (the unsigned
    32-bit `4294967295`): both sides are then compared with each integer reduced modulo 2^32 (contract Changes 65). Records of every
    other class stay exact. P1 has already seen equal bytes."""
    if r['py'] and r['cls'] == 'C':
        return _canon(_reduced(r['args'])) != _canon(_reduced(g['args']))
    return _canon(r['args']) != _canon(g['args'])


def text_of(rec):
    t = rec.get('text')
    if isinstance(t, str):
        return t
    return ' '.join([str(rec['name'])] + ['%s=%s' % (k, v) for k, v in rec['args']])


def group(recs):
    """{class: [records]} in file order."""
    out = {}
    for r in recs:
        out.setdefault(r['cls'], []).append(r)
    return out


def class_names(rg, gg, classes=None):
    names = set(rg) | set(gg) if classes is None else set(classes)
    return sorted(names, key=kc_chan.class_order_key)


def class_table(ref, got, classes=None):
    rg, gg = group(ref), group(got)
    return [(c, len(rg.get(c, ())), len(gg.get(c, ()))) for c in class_names(rg, gg, classes)]


def _shown(rec, tag):
    """The record as printed in a failure line: its text, plus what the tag needs and the text may not show."""
    t = text_of(rec)
    if tag == 'P1 payload':
        t += ' bytes=%s' % rec['bytes']
    elif tag == 'P3 clock':
        t += ' min_clock=%s req_clock=%s' % (rec['min_clock'], rec['req_clock'])
    return t


def _clock_differs(r, g, field):
    """P3 for one clock field: equal where both sides are non-null; a null on the got side also fails (PH3) when the reference record
    was sent by Python (py true) and has a clock. A null in the reference is never compared."""
    if r[field] is None:
        return False
    return r[field] != g[field] if g[field] is not None else bool(r['py'])


def check_class(ch, cls, R, G, p1_only):
    for k in range(min(len(R), len(G))):
        r, g = R[k], G[k]
        tag = None
        if r['bytes'] != g['bytes']:
            tag = 'P1 payload'
        elif not p1_only:
            if r['name'] != g['name'] or _args_differ(r, g):
                tag = 'P2 args'
            elif any(_clock_differs(r, g, f) for f in ('min_clock', 'req_clock')):
                tag = 'P3 clock'
        if tag:
            return Failure(ch, tag, 'class', cls, k, _shown(r, tag), _shown(g, tag), None)
    if len(R) != len(G) or not R:
        k = min(len(R), len(G))
        return Failure(ch, 'P2 count', 'class', cls, k, _shown(R[k], 'P2 count') if k < len(R) else NONE,
                       _shown(G[k], 'P2 count') if k < len(G) else NONE, None)
    return None


def _derived(recs):
    """[(name, value)] of every allocate_oids count and finalize_config crc, in file order."""
    out = []
    for r in recs:
        want = {'allocate_oids': 'count', 'finalize_config': 'crc'}.get(r['name'])
        if want:
            out.append((r['name'], dict((k, v) for k, v in r['args']).get(want)))
    return out


def _derived_text(items):
    return ' '.join('%s %s=%s' % (n, {'allocate_oids': 'count', 'finalize_config': 'crc'}[n], v) for n, v in items) or NONE


def check_p5(ref, got):
    a, b = _derived(ref), _derived(got)
    if a != b:
        return [Failure('m', 'P5 derived', 'rule', 'derived', None, None, None, 'ref `%s` got `%s`' % (_derived_text(a), _derived_text(b)))]
    return []


def check_p6(recs, side):
    ok = len(recs) == len(RPI_RECORDS) and all(r['name'] == n and r['args'] == a for r, (n, a) in zip(recs, RPI_RECORDS))
    if ok:
        return []
    have = ' then '.join('`%s`' % text_of(r) for r in recs) or NONE
    return [Failure('m2', 'P6 rpi', 'rule', 'rpi', None, None, None,
                    '%s has %s, want `allocate_oids count=0` then `finalize_config crc=3912464276`' % (side, have))]


def check_partition(recs, side, ch):
    """The `q` of the non-null records is a bijection with the classes (a null q, as of a reference S record, is ignored)."""
    q2c, c2q = {}, {}
    for r in recs:
        if r['q'] is None:
            continue
        q2c.setdefault(r['q'], set()).add(r['cls'])
        c2q.setdefault(r['cls'], set()).add(r['q'])
    out = []
    for q in sorted(q2c, key=lambda x: (str(type(x)), x)):
        if len(q2c[q]) > 1:
            out.append('%s: queue %s carries the classes %s' % (side, q, ','.join(sorted(q2c[q], key=kc_chan.class_order_key))))
    for c in sorted(c2q, key=kc_chan.class_order_key):
        if len(c2q[c]) > 1:
            out.append('%s: class %s is spread over the queues %s' % (side, c, ','.join(str(q) for q in sorted(c2q[c], key=lambda x: (str(type(x)), x)))))
    return [Failure(ch, 'partition', 'rule', 'queues', None, None, None, m) for m in out]


def check_m(ref, got, p1_only=False, classes=None, ch='m'):
    """Failures of channel `ch` ('m' or 'm2') over canonical records, per-class failures first (canonical class order), then the
    whole-channel rules. `classes` restricts the per-class rules to the named classes and skips the whole-channel rules."""
    rg, gg = group(ref), group(got)
    fails = []
    for cls in class_names(rg, gg, classes):
        f = check_class(ch, cls, rg.get(cls, []), gg.get(cls, []), p1_only)
        if f:
            fails.append(f)
    if classes is None and not p1_only:
        if ch == 'm':
            fails += check_p5(ref, got)
        else:
            fails += check_p6(ref, 'ref') + check_p6(got, 'got')
        fails += check_partition(ref, 'ref', ch) + check_partition(got, 'got', ch)
    return fails


def diff_count(ref, got, classes=None):
    """F2 metric: summed over classes, indices below the shorter length whose payload bytes differ, plus the difference of the lengths."""
    rg, gg = group(ref), group(got)
    total = 0
    for cls in class_names(rg, gg, classes):
        R, G = rg.get(cls, []), gg.get(cls, [])
        total += sum(1 for r, g in zip(R, G) if r['bytes'] != g['bytes']) + abs(len(R) - len(G))
    return total


def role_of(recs, oid):
    """Name of the first config_* record of `oid` (the role of the oid), or None."""
    for r in recs:
        if r['name'].startswith('config_') and dict((k, v) for k, v in r['args']).get('oid') == oid:
            return r['name']
    return None


def _drop(line, key):
    try:
        o = json.loads(line)
    except ValueError:
        return line
    if isinstance(o, dict):
        o.pop(key, None)
    return _canon(o)


def compare_lines(ch, ref, got, allow=None):
    """Exact line equality of a channel t, e, k or s (lists of JSON lines). Channel k first drops the records whose text fullmatches an
    allow-list regex (both sides; the remaining records are then compared without their `i`). Returns (compared line count, Failure or
    None, whether the two sides differ only by numbering: `n` of t, `i` of e, k and s; informational)."""
    tag = LINE_TAGS[ch]
    if ch == 'k' and allow:
        def keep(lines):
            out = []
            for ln in lines:
                t = json.loads(ln).get('text')
                if not (isinstance(t, str) and any(rx.fullmatch(t) for rx in allow)):
                    out.append(_drop(ln, 'i'))
            return out
        ref, got = keep(ref), keep(got)
    for k in range(min(len(ref), len(got))):
        if ref[k] != got[k]:
            return len(ref), Failure(ch, tag, 'line', '', k, ref[k], got[k], None), _numbering_only(ch, ref, got)
    if len(ref) != len(got):
        k = min(len(ref), len(got))
        return len(ref), Failure(ch, tag, 'line', '', k, ref[k] if k < len(ref) else NONE, got[k] if k < len(got) else NONE, None), False
    return len(ref), None, False


S_FRAMING = ('i', 'cmd', 'status', 'pt', 'cpos')         # the fields of an S record that every projection keeps (contract 5.3)
S_CFG = 'cfg'                                            # the token of --s-objects that keeps the cfg hash; never an object name


def _s_record(line):
    """The parsed S line; ChanError when it is not an object or its `status` is not one."""
    o = json.loads(line)
    if not isinstance(o, dict) or not isinstance(o.get('status', {}), dict):
        raise kc_chan.ChanError('malformed input: an S line is not an object with an object status: %s' % line)
    return o


def project_s(lines, objects):
    """The S lines projected on `objects` (contract 5.3): each record keeps `i`, `cmd`, `pt`, `cpos` and a `status` of only the listed
    objects, all in the record's own order, and `cfg` only when the token `cfg` is listed; re-serialised with _canon."""
    keep = set(S_FRAMING) | ({S_CFG} if S_CFG in objects else set())
    out = []
    for ln in lines:
        o = _s_record(ln)
        p = {}
        for key, val in o.items():
            if key == 'status':
                p[key] = {name: v for name, v in val.items() if name in objects}
            elif key in keep:
                p[key] = val
        out.append(_canon(p))
    return out


def s_unknown(ref_lines, got_lines, objects):
    """The first listed name other than the token `cfg` that no S record of either side holds in its status, or None."""
    held = set()
    for ln in list(ref_lines) + list(got_lines):
        held.update(_s_record(ln).get('status', {}))
    return next((name for name in objects if name != S_CFG and name not in held), None)


def _numbering_only(ch, ref, got):
    key = 'n' if ch == 't' else 'i'
    return len(ref) == len(got) and all(_drop(a, key) == _drop(b, key) for a, b in zip(ref, got))


def ok_line(ch, cls, n):
    return 'kc_cmp %s %-3s %d/%d [ok]' % (ch, cls, n, n)


def format_failure(f):
    if f.kind == 'rule':
        return 'kc_cmp %s %s FAIL: %s [FAIL: %s]' % (f.ch, f.label, f.msg, f.tag)
    what = 'class index' if f.kind == 'class' else 'line'
    return 'kc_cmp %s %-3s FAIL at %s %d: ref `%s` got `%s` [FAIL: %s]' % (f.ch, f.label, what, f.index, f.ref, f.got, f.tag)
