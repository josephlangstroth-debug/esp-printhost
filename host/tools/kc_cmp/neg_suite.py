# SPDX-License-Identifier: GPL-3.0-only
"""kc_cmp negative suite (contract 5.2 `neg-suite`, SPEC 5.1). Standard library plus the siblings kc_chan, manifest and, at run time, kc_cmp.

  build_stream(dir) -> dir          write an invented scenario directory (not RatOS-derived) that holds every class the pass rules know:
                                    channel m with C 11, S 8, T7 6, T10 3, D20 3, D22 2, X3 2 (an `allocate_oids count=29`, a
                                    `finalize_config crc=942140474`, two init `queue_digital_out` of phase C), channel m2 with the two
                                    rpi guard records, a tape, E, K and S records, a settings file (three lines) and an objects file
                                    (three lines), an empty allow.json, the invented dictionary
  MUTATIONS                         45 tuples (id, name, mutate_fn, expected); mutate_fn(copy of the stream) mutates that copy and returns it
  run(out_dir) -> (stdout lines, exit code)

`run` owns <out> only when it is new, empty or holds the marker file `.kc-neg-suite` that an earlier run wrote there: it rewrites ref/,
got/ and refs.sha256 in it. Any other non-empty directory (host/test/kc, say) is refused (OutDirError, exit 2 from the CLI), untouched.
`run` builds the stream in <out>/ref/neg, checks that reference versus reference passes (with a correct manifest), then copies it to
<out>/got/<id> for each mutation, applies the mutation and runs the real `kc_cmp.py compare` CLI (kc_cmp.main) on the pair. A mutation is
rejected when the exit code is 1 (3 for N30, the stale manifest) and, where `expected` is a tag, that tag is in the output. Options that a
compare needs besides the two directories travel inside the mutated copy: its allow.json (always passed as --allow), a file `gate` (the
--gate value), a file `s-objects` (its first line is the --s-objects value: N43-N45) and a file `refs.sha256` (passed as --manifest; the
reference directory is `ref/neg`, so its keys are `ref/neg/<file>`).
The output is exactly `neg-suite: ok (45 mutations rejected, self-compare pass)` (exit 0) or one `NOT REJECTED: <id> <name>` line per
mutation that got through (exit 1); the reason of each goes to stderr.
"""
import contextlib
import io
import json
import os
import re
import shutil
import struct
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import kc_chan  # noqa: E402
import manifest as manifest_mod  # noqa: E402

REF_ID = 'neg'
SUMMARY = 'neg-suite: ok (45 mutations rejected, self-compare pass)'


# ---- the invented dictionary and the VLQ encoder ---------------------------------------------------------------------------------

COMMANDS = (
    ('allocate_oids count=%c', 1),
    ('finalize_config crc=%u', 2),
    ('config_stepper oid=%c step_pin=%c dir_pin=%c min_stop_interval=%u invert_step=%c', 3),
    ('config_trsync oid=%c', 4),
    ('config_endstop oid=%c pin=%c pull_up=%c', 5),
    ('config_digital_out oid=%c pin=%c value=%c default_value=%c max_duration=%u', 6),
    ('config_tmcuart oid=%c rx_pin=%c pull_up=%c tx_pin=%c bit_time=%u', 7),
    ('queue_digital_out oid=%c clock=%u on_ticks=%u', 8),
    ('update_digital_out oid=%c value=%c', 9),
    ('queue_step oid=%c interval=%u count=%hu add=%hi', 10),
    ('set_next_step_dir oid=%c dir=%c', 11),
    ('reset_step_clock oid=%c clock=%u', 12),
    ('trsync_start oid=%c report_clock=%u report_ticks=%u expire_reason=%c', 13),
    ('trsync_set_timeout oid=%c clock=%u', 14),
    ('trsync_trigger oid=%c reason=%c', 15),
    ('stepper_stop_on_trigger oid=%c trsync_oid=%c', 16),
    ('endstop_home oid=%c clock=%u sample_ticks=%u sample_count=%c rest_ticks=%u pin_value=%c trsync_oid=%c trigger_reason=%c', 17),
    ('tmcuart_send oid=%c write=%*s read=%c', 18),
    ('get_clock', 19),
    ('emergency_stop', 20),
)
_PARAM = re.compile(r'(\w+)=(%\S*)')
FORMATS = {}
for _fmt, _id in COMMANDS:
    FORMATS[_fmt.split(' ', 1)[0]] = (_id, [(m.group(1), m.group(2)) for m in _PARAM.finditer(_fmt)])


def vlq(v):                                         # PT_uint32.encode, klippy/msgproto.py lines 42-47
    out = []
    if v >= 0xc000000 or v < -0x4000000: out.append((v>>28) & 0x7f | 0x80)
    if v >= 0x180000 or v < -0x80000:    out.append((v>>21) & 0x7f | 0x80)
    if v >= 0x3000 or v < -0x1000:       out.append((v>>14) & 0x7f | 0x80)
    if v >= 0x60 or v < -0x20:           out.append((v>>7)  & 0x7f | 0x80)
    out.append(v & 0x7f)
    return bytes(out)


def encode_msg(name, args):
    """Payload bytes of a message: the id, then each argument as a VLQ (a `%*s` buffer is a hex string: its length, then its bytes)."""
    mid, params = FORMATS[name]
    out = vlq(mid)
    for (_, v), (_, typ) in zip(args, params):
        if typ == '%*s':
            b = bytes.fromhex(v)
            out += vlq(len(b)) + b
        else:
            out += vlq(v)
    return out


def dict_text():
    lines = ['  "%s": %d' % (fmt, mid) for fmt, mid in COMMANDS]
    return '{"commands": {\n' + ',\n'.join(lines) + '\n}, "responses": {}, "config": {}, "enumerations": {}}\n'


# ---- the invented stream --------------------------------------------------------------------------------------------------------

def mk(name, args, phase='R', q=None, py=True, clocks=(0, 0)):
    """A raw M record. `args` is a list of (name, value); a Python-sent record carries (min_clock, req_clock), a C-made one nulls."""
    mn, rq = clocks if py else (None, None)
    return {'i': 0, 'q': q, 'phase': phase, 'py': py, 'name': name, 'bytes': encode_msg(name, args).hex(), 'args': [list(p) for p in args],
            'min_clock': mn, 'req_clock': rq, 'notify_id': 0 if py else None}


def _stream():
    c = [mk(n, a, 'C', 0) for n, a in (
        ('allocate_oids', [('count', 29)]),
        ('config_stepper', [('oid', 8), ('step_pin', 3), ('dir_pin', 4), ('min_stop_interval', 0), ('invert_step', 0)]),
        ('config_trsync', [('oid', 7)]),
        ('config_trsync', [('oid', 10)]),
        ('config_endstop', [('oid', 9), ('pin', 5), ('pull_up', 1)]),
        ('config_digital_out', [('oid', 20), ('pin', 6), ('value', 0), ('default_value', 0), ('max_duration', 0)]),
        ('config_digital_out', [('oid', 22), ('pin', 7), ('value', 1), ('default_value', 1), ('max_duration', 0)]),
        ('config_tmcuart', [('oid', 3), ('rx_pin', 8), ('pull_up', 0), ('tx_pin', 9), ('bit_time', 2500)]),
        ('finalize_config', [('crc', 942140474)]))]
    c += [mk('queue_digital_out', [('oid', o), ('clock', 0), ('on_ticks', t)], 'C', py=False) for o, t in ((20, 0), (22, 1))]
    s = [mk('set_next_step_dir', [('oid', 8), ('dir', 1)], py=False)]
    s += [mk('queue_step', [('oid', 8), ('interval', iv), ('count', 4), ('add', ad)], py=False)
          for iv, ad in ((30000, 0), (15000, -300), (10000, 120))]
    s += [mk('reset_step_clock', [('oid', 8), ('clock', 7085680000)], py=False)]
    s += [mk('queue_step', [('oid', 8), ('interval', iv), ('count', 6), ('add', 0)], py=False) for iv in (9000, 8500, 8000)]
    t7 = [mk(n, a, q=1, clocks=k) for n, a, k in (
        ('trsync_start', [('oid', 7), ('report_clock', 7085679999), ('report_ticks', 125000), ('expire_reason', 4)], (7085000000, 7085679999)),
        ('trsync_set_timeout', [('oid', 7), ('clock', 7085717499)], (7085000000, 7085717499)),
        ('endstop_home', [('oid', 9), ('clock', 7085679999), ('sample_ticks', 30), ('sample_count', 4), ('rest_ticks', 3000),
                          ('pin_value', 1), ('trsync_oid', 7), ('trigger_reason', 1)], (7085000000, 7085679999)),
        ('stepper_stop_on_trigger', [('oid', 8), ('trsync_oid', 7)], (7085000000, 7085700000)),
        ('trsync_trigger', [('oid', 7), ('reason', 1)], (7085000000, 7085710000)),
        ('endstop_home', [('oid', 9), ('clock', 0), ('sample_ticks', 0), ('sample_count', 0), ('rest_ticks', 0),
                          ('pin_value', 0), ('trsync_oid', 0), ('trigger_reason', 0)], (7085000000, 7085720000)))]
    t10 = [mk(n, a, q=2, clocks=k) for n, a, k in (
        ('trsync_start', [('oid', 10), ('report_clock', 7085700000), ('report_ticks', 125000), ('expire_reason', 4)], (7085000000, 7085700000)),
        ('trsync_set_timeout', [('oid', 10), ('clock', 7085737499)], (7085000000, 7085737499)),
        ('trsync_trigger', [('oid', 10), ('reason', 1)], (7085000000, 7085740000)))]
    d20 = [mk(n, a, q=3, clocks=k) for n, a, k in (
        ('queue_digital_out', [('oid', 20), ('clock', 7085680100), ('on_ticks', 1250)], (7085000000, 7085680100)),
        ('update_digital_out', [('oid', 20), ('value', 1)], (7085000000, 7085685000)),
        ('queue_digital_out', [('oid', 20), ('clock', 7085690100), ('on_ticks', 2500)], (7085000000, 7085690100)))]
    d22 = [mk('queue_digital_out', [('oid', 22), ('clock', ck), ('on_ticks', ot)], q=4, clocks=(7085000000, ck))
           for ck, ot in ((7085680200, 500), (7085690200, 0))]
    x3 = [mk('tmcuart_send', [('oid', 3), ('write', w), ('read', r)], q=5, clocks=(7085000000, 7085681000))
          for w, r in (('0a0b0c', 2), ('ff', 0))]
    lists = [s, t7, t10, d20, d22, x3]
    runtime = [lst[k] for k in range(max(len(x) for x in lists)) for lst in lists if k < len(lst)]    # producers write in any cross-queue order
    m2 = [mk('allocate_oids', [('count', 0)], 'C', 0), mk('finalize_config', [('crc', 3912464276)], 'C', 0)]
    return c + runtime, m2


def _jl(obj):
    return json.dumps(obj, separators=(',', ':'), ensure_ascii=True)


def _hexf(x):
    return float(x).hex()


def _tape(m):
    rows = [{'tape': 1}]
    n = 0

    def add(**kw):
        nonlocal n
        rows.append(dict([('n', n)] + list(kw.items())))
        n += 1
    last_c = max(k for k, r in enumerate(m) if r['phase'] == 'C' and r['py'])
    for k, r in enumerate(m):
        if k % 5 == 0 and k > last_c:
            add(ev='GLINE', i=k // 5)
        if r['py']:
            b = list(bytes.fromhex(r['bytes']))
            add(fn='serialqueue_send', a=['serialqueue:0', 'command_queue:%d' % r['q'], b, len(b), r['min_clock'], r['req_clock'], r['notify_id']])
        if k == last_c:
            add(ev='READY')
        if k > last_c and k % 7 == 0:
            add(fn='steppersync_flush', a=['steppersync:0', 5000 + k])
    return [_jl(r) for r in rows]


def _events():
    return [_jl(r) for r in (
        {'i': 0, 'ev': 'load_object', 'name': 'stepper_x', 'module': 'stepper', 'by': None},
        {'i': 1, 'ev': 'event_handler', 'event': 'klippy:connect', 'owner': 'MCU.handle_connect'},
        {'i': 2, 'ev': 'event_handler', 'event': 'klippy:connect', 'owner': 'ToolHead.handle_connect'},
        {'i': 3, 'ev': 'timer', 'op': 'register', 'owner': 'Heater.callback', 'wake': {'f': _hexf(1.0)}},
        {'i': 4, 'ev': 'send_event', 'event': 'klippy:connect', 'handlers': ['MCU.handle_connect', 'ToolHead.handle_connect']},
        {'i': 5, 'ev': 'gcode_cmd', 'op': 'register', 'cmd': 'G28', 'owner': 'Homing.cmd_G28'})]


def _console():
    return [_jl(r) for r in (
        {'i': 0, 'g': -1, 'text': '// Klipper state: Ready'},
        {'i': 1, 'g': 0, 'text': 'ok'},
        {'i': 2, 'g': 1, 'text': '// probe at 10.000,20.000 is z=1.250000'})]


def _status():
    cfg = '0' * 64
    return [_jl({'i': i, 'cmd': cmd, 'status': {'toolhead': {'print_time': {'f': _hexf(pt)}, 'homed_axes': 'xyz'}},
                 'pt': {'f': _hexf(pt)}, 'cpos': [{'f': _hexf(x)} for x in (10.0 * i, 20.0, 0.5, 0.0)], 'cfg': cfg})
            for i, (cmd, pt) in enumerate((('G28', 1.0), ('G1', 1.75), ('M114', 2.5)))]


def _settings():
    return [_jl(r) for r in (
        {'i': 0, 'sec': 'mcu', 'opt': 'serial', 'ty': 'str', 'val': '/dev/example', 'acc': 0, 'file': True},
        {'i': 1, 'sec': 'mcu', 'opt': 'baud', 'ty': 'int', 'val': 250000, 'acc': 1, 'file': False},
        {'i': 2, 'sec': 'stepper_x', 'opt': 'rotation_distance', 'ty': 'float', 'val': {'f': '0x1.4000000000000p+5'}, 'acc': 2, 'file': True})]


def _objects():
    return [_jl(r) for r in (
        {'i': 0, 'name': 'gcode', 'cls': 'GCodeDispatch'},
        {'i': 1, 'name': 'pins', 'cls': 'PrinterPins'},
        {'i': 2, 'name': 'mcu', 'cls': 'MCU'})]


def _write_lines(path, lines):
    with open(path, 'w', encoding='ascii', newline='\n') as f:
        for ln in lines:
            f.write(ln + '\n')


def build_stream(d):
    """Write the invented scenario directory `d` (created if needed) and return it."""
    os.makedirs(d, exist_ok=True)
    m, m2 = _stream()
    dict_path = os.path.join(d, 'invented.dict')
    with open(dict_path, 'w', encoding='ascii') as f:
        f.write(dict_text())
    kc_chan.write_channel(os.path.join(d, 'm.jsonl'), m)
    kc_chan.write_channel(os.path.join(d, 'm2.jsonl'), m2)
    kc_chan.normalise_dir(d, dict_path)
    _write_lines(os.path.join(d, 't.tape.jsonl'), _tape(m))
    _write_lines(os.path.join(d, 'e.jsonl'), _events())
    _write_lines(os.path.join(d, 'k.jsonl'), _console())
    _write_lines(os.path.join(d, 's.jsonl'), _status())
    _write_lines(os.path.join(d, 'settings.jsonl'), _settings())
    _write_lines(os.path.join(d, 'objects.jsonl'), _objects())
    _write_lines(os.path.join(d, 'allow.json'), ['{"version":1,"entries":[]}'])
    return d


# ---- helpers of the mutations -----------------------------------------------------------------------------------------------------

def _load(d, ch='m'):
    return kc_chan.read_channel(os.path.join(d, ch + '.jsonl'))


def _store(d, recs, ch='m'):
    """Write the records back canonically: the class is derived again (a mutation may move a record), `i` and `text` are rebuilt."""
    for r in recs:
        r.pop('cls', None)
    out, _ = kc_chan.normalise_records(recs)
    kc_chan.write_channel(os.path.join(d, ch + '.jsonl'), out)


def _lines(d, fname):
    with open(os.path.join(d, fname), encoding='ascii') as f:
        return f.read().split('\n')[:-1]


def _pos(recs, cls, k=0, name=None):
    """File position of the k-th record of a class (optionally only those with that name)."""
    hits = [x for x, r in enumerate(recs) if r['cls'] == cls and (name is None or r['name'] == name)]
    return hits[k]


def _arg(rec, name):
    return next(v for a, v in rec['args'] if a == name)


def _set(rec, **vals):
    """Change argument values and encode the payload again, so that the record is a different but well-formed message."""
    for p in rec['args']:
        if p[0] in vals:
            p[1] = vals[p[0]]
    rec['bytes'] = encode_msg(rec['name'], rec['args']).hex()


def _on_m(fn):
    def mutate(d):
        recs = _load(d)
        fn(recs)
        _store(d, recs)
        return d
    return mutate


def _swap(recs, cls, a, b):
    x, y = _pos(recs, cls, a), _pos(recs, cls, b)
    assert recs[x]['bytes'] != recs[y]['bytes'], 'a swap of equal messages would change nothing'
    recs[x], recs[y] = recs[y], recs[x]


def _tape_edit(d, fn):
    lines = _lines(d, 't.tape.jsonl')
    fn(lines)
    _write_lines(os.path.join(d, 't.tape.jsonl'), lines)
    return d


# ---- the 45 mutations (contract 5.2, 5.3) -----------------------------------------------------------------------------------------

def _n01(r): x = r[_pos(r, 'S', 2)]; _set(x, interval=_arg(x, 'interval') + 1)
def _n02(r): x = r[_pos(r, 'T7', 0)]; _set(x, report_ticks=_arg(x, 'report_ticks') + 1)
def _n03(r): _set(r[_pos(r, 'C', 1)], step_pin=13)
def _n04(r): del r[_pos(r, 'D20', 1)]
def _n05(r): x = _pos(r, 'D22', 0); r.insert(x, json.loads(json.dumps(r[x])))
def _n06(r): _swap(r, 'S', 1, 2)
def _n07(r): _swap(r, 'T7', 3, 4)
def _n08(r): _swap(r, 'C', 2, 3)
def _n09(r): _swap(r, 'D20', 0, 1)
def _n10(r): _set(r[_pos(r, 'S', 3)], oid=9)
def _n11(r): x = r[_pos(r, 'T7', 1)]; _set(x, clock=_arg(x, 'clock') + 1)
def _n12(r): r[_pos(r, 'D22', 0)]['req_clock'] += 1
def _n13(r): r[_pos(r, 'T10', 0)]['min_clock'] += 1
def _n14(r): r.append(mk('tmcuart_send', [('oid', 3), ('write', '0d'), ('read', 1)], q=5, clocks=(7085000000, 7085690000)))
def _n15(r): r.insert(_pos(r, 'S', 4), mk('queue_step', [('oid', 8), ('interval', 1111), ('count', 1), ('add', 0)], py=False))
def _n16(r): [r.pop(_pos(r, 'S', 3)) for _ in range(5)]                      # the last 5 of the 8 S messages
def _n17(r): x = r[_pos(r, 'T7', 1)]; x['q'] = 2; _set(x, oid=10)           # a T7 message sent on the T10 queue
def _n18(r): r[_pos(r, 'C', 9)]['phase'] = 'R'                              # the first init queue_digital_out
def _n19(r): x = r[_pos(r, 'D20', 0)]; x['bytes'] = x['bytes'][:-2] + '%02x' % (int(x['bytes'][-2:], 16) ^ 0x01)
def _n20(r): x = r[_pos(r, 'T7', 0)]; x['bytes'] = encode_msg(x['name'], [[a, v & 0xffffffff if a == 'report_clock' else v] for a, v in x['args']]).hex()
def _n21(r): x = r[_pos(r, 'S', 2)]; x['args'][1][0] = 'ival'


def _n22(r):                                                                # every oid and trsync_oid (0 is "no trsync", not an oid)
    for x in r:
        _set(x, **{a: v + 1 for a, v in x['args'] if a in ('oid', 'trsync_oid') and v != 0})


def _n23(r): _set(r[_pos(r, 'C', 0)], count=30)
def _n24(r): _set(r[_pos(r, 'C', 8)], crc=942140475)


def _n25(d):
    recs = _load(d, 'm2')
    recs.append(mk('queue_digital_out', [('oid', 1), ('clock', 7085680000), ('on_ticks', 1)], q=1, clocks=(7085000000, 7085680000)))
    _store(d, recs, 'm2')
    return d


def _n26(d):
    recs = _load(d, 'm2')
    _set(recs[1], crc=3912464277)
    _store(d, recs, 'm2')
    return d


def _allow(d, entries, gate=None):
    _write_lines(os.path.join(d, 'allow.json'), [_jl({'version': 1, 'entries': entries})])
    if gate:
        _write_lines(os.path.join(d, 'gate'), [gate])
    return d


def _entry(channel='k', removed_by='G9', n=0):
    return {'channel': channel, 'regex': 'neg %d' % n, 'reason': 'negative suite', 'removed_by': removed_by}


def _n27(d): return _allow(d, [_entry('m')])
def _n28(d): return _allow(d, [_entry('k', 'G2')], 'G3')
def _n29(d): return _allow(d, [_entry(n=n) for n in range(6)])


def manifest_text(d, stale=None):
    """A refs.sha256 for the reference directory named `neg` that holds a copy of `d`'s channel files; `stale` names a file whose hash is wrong."""
    entries = {}
    for f in ('m.jsonl', 'm2.jsonl'):
        entries['ref/%s/%s' % (REF_ID, f)] = manifest_mod.mjsonl_hash(os.path.join(d, f))
    for f in ('e.jsonl', 'k.jsonl', 's.jsonl', 'settings.jsonl', 'objects.jsonl'):
        entries['ref/%s/%s' % (REF_ID, f)] = manifest_mod.file_hash(os.path.join(d, f))
    entries['ref/%s/meta.json' % REF_ID] = manifest_mod.meta_hash(os.path.join(d, 'meta.json'))
    entries['tape/%s.tape.jsonl' % REF_ID] = manifest_mod.file_hash(os.path.join(d, 't.tape.jsonl'))
    if stale:
        entries[stale] = '0' * 63 + '1'
    return [manifest_mod.HEADER] + ['%s  %s' % (h, k) for k, h in sorted(entries.items(), key=lambda kv: kv[0].encode())]


def _n30(d):
    _write_lines(os.path.join(d, 'refs.sha256'), manifest_text(d, stale='ref/%s/m.jsonl' % REF_ID))
    return d


def _n31(d):
    def fn(lines):
        k = next(x for x, ln in enumerate(lines) if '"fn":"steppersync_flush"' in ln)
        row = json.loads(lines[k])
        row['a'][1] += 1
        lines[k] = _jl(row)
    return _tape_edit(d, fn)


def _n32(d): return _tape_edit(d, lambda lines: lines.pop(next(x for x, ln in enumerate(lines) if '"fn":"steppersync_flush"' in ln)))


def _n33(d):
    lines = _lines(d, 'e.jsonl')
    a, b = json.loads(lines[1]), json.loads(lines[2])
    a['owner'], b['owner'] = b['owner'], a['owner']
    lines[1], lines[2] = _jl(a), _jl(b)
    _write_lines(os.path.join(d, 'e.jsonl'), lines)
    return d


def _next_ulp(h):
    bits = struct.unpack('<q', struct.pack('<d', float.fromhex(h)))[0]
    return struct.unpack('<d', struct.pack('<q', bits + 1))[0].hex()


def _n34(d):
    lines = _lines(d, 's.jsonl')
    row = json.loads(lines[0])
    row['pt']['f'] = _next_ulp(row['pt']['f'])
    lines[0] = _jl(row)
    _write_lines(os.path.join(d, 's.jsonl'), lines)
    return d


def _n35(d):
    lines = _lines(d, 'k.jsonl')
    row = json.loads(lines[2])
    row['text'] = row['text'].replace('1.250000', '1.250001')
    lines[2] = _jl(row)
    _write_lines(os.path.join(d, 'k.jsonl'), lines)
    return d


def _n36(r): del r[_pos(r, 'S', 7)]


def _edit_line(d, fname, k, fn):
    """Change the k-th line of a JSON-lines file of the stream: fn(row) edits the parsed row in place."""
    lines = _lines(d, fname)
    row = json.loads(lines[k])
    fn(row)
    lines[k] = _jl(row)
    _write_lines(os.path.join(d, fname), lines)
    return d


def _n37(d): return _edit_line(d, 'settings.jsonl', 1, lambda row: row.update(val=250001))      # the baud value
def _n39(d): return _edit_line(d, 'settings.jsonl', 2, lambda row: row.update(acc=row['acc'] + 1))
def _n40(d): return _edit_line(d, 'settings.jsonl', 0, lambda row: row.update(file=not row['file']))
def _n42(d): return _edit_line(d, 'objects.jsonl', 2, lambda row: row.update(cls='MCUX'))


def _n38(d):
    lines = _lines(d, 'settings.jsonl')
    del lines[1]
    _write_lines(os.path.join(d, 'settings.jsonl'), lines)
    return d


def _n41(d):
    lines = _lines(d, 'objects.jsonl')
    lines[1], lines[2] = lines[2], lines[1]
    _write_lines(os.path.join(d, 'objects.jsonl'), lines)
    return d


def _s_objects(d, objects):
    """The --s-objects value of the compare of this copy (contract 5.3): the first line of its file `s-objects`."""
    _write_lines(os.path.join(d, 's-objects'), [objects])
    return d


def _n43(d):
    _edit_line(d, 's.jsonl', 0, lambda row: row['status']['toolhead'].update(homed_axes='xy'))
    return _s_objects(d, 'toolhead')


def _n44(d): return _s_objects(_n34(d), 'toolhead')


def _n45(d):
    _edit_line(d, 's.jsonl', 0, lambda row: row.update(cfg='0' * 63 + '1'))
    return _s_objects(d, 'toolhead,cfg')


MUTATIONS = [
    ('N01', 'changed value in S', _on_m(_n01), 'P1 payload'),
    ('N02', 'changed value in T', _on_m(_n02), 'P1 payload'),
    ('N03', 'changed value in C', _on_m(_n03), 'P1 payload'),
    ('N04', 'dropped message', _on_m(_n04), None),
    ('N05', 'duplicated message', _on_m(_n05), None),
    ('N06', 'swapped adjacent messages in S', _on_m(_n06), 'P1 payload'),
    ('N07', 'swapped in T', _on_m(_n07), 'P1 payload'),
    ('N08', 'swapped in C', _on_m(_n08), 'P1 payload'),
    ('N09', 'swapped in D', _on_m(_n09), 'P1 payload'),
    ('N10', 'wrong oid', _on_m(_n10), 'P1 payload'),
    ('N11', 'clock + 1 in trsync_set_timeout', _on_m(_n11), 'P1 payload'),
    ('N12', 'req_clock + 1 on a Python message', _on_m(_n12), 'P3 clock'),
    ('N13', 'min_clock + 1', _on_m(_n13), 'P3 clock'),
    ('N14', 'extra message at end', _on_m(_n14), 'P2 count'),
    ('N15', 'extra message in the middle', _on_m(_n15), None),
    ('N16', 'missing EOF tail', _on_m(_n16), 'P2 count'),
    ('N17', 'message moved to another queue', _on_m(_n17), None),
    ('N18', 'init queue_digital_out marked phase R', _on_m(_n18), None),
    ('N19', 'payload byte flipped', _on_m(_n19), 'P1 payload'),
    ('N20', 'a 64-bit clock re-encoded with a 32-bit VLQ', _on_m(_n20), 'P1 payload'),
    ('N21', 'argument name changed', _on_m(_n21), 'P2 args'),
    ('N22', 'oids renumbered consistently', _on_m(_n22), None),
    ('N23', 'allocate_oids count changed', _on_m(_n23), 'P5 derived'),
    ('N24', 'finalize_config crc changed', _on_m(_n24), 'P5 derived'),
    ('N25', 'extra message on M2', _n25, 'P6 rpi'),
    ('N26', 'M2 crc changed', _n26, 'P6 rpi'),
    ('N27', 'allow entry on channel m', _n27, 'P4 allow'),
    ('N28', 'allow entry at its gate', _n28, 'P4 allow'),
    ('N29', 'six allow entries', _n29, 'P4 allow'),
    ('N30', 'stale manifest item', _n30, 'STALE'),
    ('N31', 'tape row argument changed', _n31, 'T tape'),
    ('N32', 'tape row dropped', _n32, 'T tape'),
    ('N33', 'E handler order swapped', _n33, 'E events'),
    ('N34', 'S status value changed by one ULP', _n34, 'S status'),
    ('N35', 'K text changed', _n35, 'K text'),
    ('N36', 'class count differs by one', _on_m(_n36), 'P2 count'),
    ('N37', 'settings value changed', _n37, 'CFG settings'),
    ('N38', 'settings line dropped', _n38, 'CFG settings'),
    ('N39', 'settings acc changed by one', _n39, 'CFG settings'),
    ('N40', 'settings file flag flipped', _n40, 'CFG settings'),
    ('N41', 'two adjacent objects swapped', _n41, 'OBJ objects'),
    ('N42', 'object class changed', _n42, 'OBJ objects'),
    ('N43', 'changed value of a listed object', _n43, 'S status'),
    ('N44', 'framing field pt changed under the projection', _n44, 'S status'),
    ('N45', 'cfg hash changed with cfg listed', _n45, 'S status'),
]


# ---- the runner -------------------------------------------------------------------------------------------------------------------

def compare_dirs(ref, got, manifest=None):
    """Run the real `kc_cmp.py compare` on two scenario directories with the options the copy carries. Returns (exit code, stdout, stderr)."""
    import kc_cmp
    argv = ['compare', '--ref', ref, '--got', got, '--allow', os.path.join(got, 'allow.json'), '--context', '2']
    gate = os.path.join(got, 'gate')
    if os.path.isfile(gate):
        argv += ['--gate', _lines(got, 'gate')[0]]
    if os.path.isfile(os.path.join(got, 's-objects')):
        argv += ['--s-objects', _lines(got, 's-objects')[0]]
    if manifest is None and os.path.isfile(os.path.join(got, 'refs.sha256')):
        manifest = os.path.join(got, 'refs.sha256')
    if manifest is not None:
        argv += ['--manifest', manifest]
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        rc = kc_cmp.main(argv)
    return rc, out.getvalue(), err.getvalue()


OUT_MARKER = '.kc-neg-suite'


class OutDirError(Exception):
    """--out names a directory that neg-suite did not create: it would delete ref/ and got/ there and overwrite refs.sha256."""


def claim_out_dir(out_dir):
    """Make `out_dir` ours: create it (with a marker file) when it is absent or empty; accept it when it already holds the marker;
    refuse anything else (a non-empty directory the suite did not create, such as host/test/kc, or a non-directory)."""
    if os.path.lexists(out_dir) and (os.path.islink(out_dir) or not os.path.isdir(out_dir)):
        raise OutDirError('%s is not a plain directory' % out_dir)
    marker = os.path.join(out_dir, OUT_MARKER)
    if os.path.isdir(out_dir) and os.listdir(out_dir) and not os.path.isfile(marker):
        raise OutDirError('%s is not empty and was not created by neg-suite (no %s file); name a new or empty directory' % (out_dir, OUT_MARKER))
    os.makedirs(out_dir, exist_ok=True)
    if not os.path.isfile(marker):
        _write_lines(marker, ['kc_cmp neg-suite scratch directory: ref/, got/ and refs.sha256 below are rewritten on every run'])


def run(out_dir):
    """Run the whole suite below `out_dir`, which must be new, empty or marked by an earlier run (OutDirError otherwise).
    Returns (stdout lines, exit code)."""
    claim_out_dir(out_dir)
    for sub in ('ref', 'got'):
        shutil.rmtree(os.path.join(out_dir, sub), ignore_errors=True)
    ref = build_stream(os.path.join(out_dir, 'ref', REF_ID))
    good = os.path.join(out_dir, 'refs.sha256')
    _write_lines(good, manifest_text(ref))
    lines = []
    rc, out, err = compare_dirs(ref, ref, good)
    if rc != 0:
        lines.append('SELF-COMPARE FAILED: reference versus reference exits %d' % rc)
        sys.stderr.write(out + err)
    for mid, name, mutate, expected in MUTATIONS:
        got = os.path.join(out_dir, 'got', mid)
        shutil.copytree(ref, got)
        mutate(got)
        want = 3 if mid == 'N30' else 1
        rc, out, err = compare_dirs(ref, got)
        why = None
        if rc != want:
            why = 'exit %d, want %d' % (rc, want)
        elif expected is not None and expected not in out:
            why = 'the tag %r is not in the output' % expected
        if why:
            lines.append('NOT REJECTED: %s %s' % (mid, name))
            sys.stderr.write('neg-suite: %s %s: %s\n%s%s' % (mid, name, why, out, err))
    if lines:
        return lines, 1
    return [SUMMARY], 0


def main(out_dir=None):
    if out_dir is None:
        tmp = tempfile.mkdtemp(prefix='kc_neg-')
        try:
            return run(tmp)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
    return run(out_dir)
