#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""pack_tape: tape T (contract 4.1) -> KCP1 chip pack (contract 4.9), read by main/driver_core.c.

    pack_tape.py --tape <t.tape.jsonl> --out <x.kcp1> [--dump]

Exit codes: 0 ok, 2 usage, 3 a row whose function is not replayable (function table rows 7, 21, 35) or not in the table,
4 malformed tape. Prints "packed <n> records, <bytes> bytes, <k> events" (n counts call and event records, k the event records).
With --dump it first prints one JSON object per record of the pack just written (read back from the bytes): {"fn":..,"a":[..]} for a
call (implied length arguments rebuilt from the array length, handles "<struct name>:<ordinal>" or null, integers as integers,
doubles as float.hex() strings) and {"ev":"READY"}, {"ev":"GLINE","i":n}, {"ev":"CASE","id":n} for an event.

Rules the contract leaves open (recorded in docs/dev/kc-as-built-p10.md):
 * a length argument that accompanies an array argument (serialqueue_send len, steppersync_alloc sc_num, stepcompress_queue_msg and
   queue_mq_msg len, n of input_shaper_set_shaper_params) is not stored: the u16 length of the array stands for it, and the packer
   checks that it equals the array length (both arrays of input_shaper_set_shaper_params must have length n);
 * a null handle packs as the ordinal 0xFFFF and dumps back as null;
 * handle ordinals are per struct name, by first appearance as an argument or a return value, and restart at each CASE row; an
   ordinal past the next unused one, a struct name that does not fit the signature, an ordinal >= 64 and a handle-returning row
   whose "r" is not the next ordinal of its kind are malformed (exit 4), because the driver numbers handles the same way;
 * arrays hold at most 64 elements (the driver's cap);
 * a DRAIN event row is dropped: no record, not counted in nrecords or in the event count, never an error.
"""
import argparse
import json
import struct
import sys

MAX_ARRAY = 64   # driver_core.c KCP_MAXARR
MAX_ORD = 64     # driver_core.c KCP_MAXH
NULL_ORD = 0xFFFF
EV_READY, EV_GLINE, EV_CASE = 0xF0, 0xF1, 0xF2

# handle kinds of the signatures: short name -> struct name of the tape
KINDS = {
    'sq': 'serialqueue', 'cq': 'command_queue', 'ss': 'steppersync', 'sc': 'stepcompress',
    'sk': 'stepper_kinematics', 'tq': 'trapq', 'td': 'trdispatch', 'tdm': 'trdispatch_mcu',
}

# Argument signature tokens: h:<kind> handle (u16 ordinal), i i32, I u32, q i64, Q u64, c char (u8), d double (8 raw bytes),
# B u8 array, W u32 array, D double array, H:<kind> handle array (u16 length + u16 ordinals), - implied length (not stored).
# The function table of contract 4.1; the opcode is the position in this list. (name, signature, handle kind returned or '', replayable)
_D13 = ' '.join(['d'] * 13)
FUNCS = [
    ('serialqueue_alloc', 'i c i', 'sq', True),                          # 0
    ('serialqueue_exit', 'h:sq', '', True),                              # 1
    ('serialqueue_free', 'h:sq', '', True),                              # 2
    ('serialqueue_alloc_commandqueue', '', 'cq', True),                  # 3
    ('serialqueue_free_commandqueue', 'h:cq', '', True),                 # 4
    ('serialqueue_send', 'h:sq h:cq B - Q Q Q', '', True),               # 5
    ('serialqueue_set_clock_est', 'h:sq d d Q Q', '', True),             # 6
    ('serialqueue_get_stats', '', '', False),                            # 7
    ('steppersync_alloc', 'h:sq H:sc - i', 'ss', True),                  # 8
    ('steppersync_free', 'h:ss', '', True),                              # 9
    ('steppersync_set_time', 'h:ss d d', '', True),                      # 10
    ('steppersync_flush', 'h:ss Q Q', '', True),                         # 11
    ('stepcompress_alloc', 'I', 'sc', True),                             # 12
    ('stepcompress_fill', 'h:sc I i i', '', True),                       # 13
    ('stepcompress_set_invert_sdir', 'h:sc I', '', True),                # 14
    ('stepcompress_free', 'h:sc', '', True),                             # 15
    ('stepcompress_reset', 'h:sc Q', '', True),                          # 16
    ('stepcompress_set_last_position', 'h:sc Q q', '', True),            # 17
    ('stepcompress_find_past_position', 'h:sc Q', '', True),             # 18
    ('stepcompress_queue_msg', 'h:sc W -', '', True),                    # 19
    ('stepcompress_queue_mq_msg', 'h:sc Q W -', '', True),               # 20
    ('stepcompress_extract_old', '', '', False),                         # 21
    ('itersolve_generate_steps', 'h:sk d', '', True),                    # 22
    ('itersolve_check_active', 'h:sk d', '', True),                      # 23
    ('itersolve_is_active_axis', 'h:sk c', '', True),                    # 24
    ('itersolve_set_trapq', 'h:sk h:tq', '', True),                      # 25
    ('itersolve_set_stepcompress', 'h:sk h:sc d', '', True),             # 26
    ('itersolve_calc_position_from_coord', 'h:sk d d d', '', True),      # 27
    ('itersolve_set_position', 'h:sk d d d', '', True),                  # 28
    ('itersolve_get_commanded_pos', 'h:sk', '', True),                   # 29
    ('trapq_alloc', '', 'tq', True),                                     # 30
    ('trapq_free', 'h:tq', '', True),                                    # 31
    ('trapq_append', 'h:tq ' + _D13, '', True),                          # 32
    ('trapq_finalize_moves', 'h:tq d d', '', True),                      # 33
    ('trapq_set_position', 'h:tq d d d d', '', True),                    # 34
    ('trapq_extract_old', '', '', False),                                # 35
    ('cartesian_stepper_alloc', 'c', 'sk', True),                        # 36
    ('extruder_stepper_alloc', '', 'sk', True),                          # 37
    ('extruder_stepper_free', 'h:sk', '', True),                         # 38
    ('extruder_set_pressure_advance', 'h:sk d d d', '', True),           # 39
    ('input_shaper_alloc', '', 'sk', True),                              # 40
    ('input_shaper_set_sk', 'h:sk h:sk', '', True),                      # 41
    ('input_shaper_set_shaper_params', 'h:sk c - D D', '', True),        # 42
    ('input_shaper_get_step_generation_window', 'h:sk', '', True),       # 43
    ('trdispatch_alloc', '', 'td', True),                                # 44
    ('trdispatch_mcu_alloc', 'h:td h:sq h:cq I I I I', 'tdm', True),     # 45
    ('trdispatch_mcu_setup', 'h:tdm Q Q Q Q', '', True),                 # 46
    ('trdispatch_start', 'h:td I', '', True),                            # 47
    ('trdispatch_stop', 'h:td', '', True),                               # 48
]

INTS = {  # token -> (struct format, minimum, maximum)
    'i': ('<i', -2**31, 2**31 - 1), 'I': ('<I', 0, 2**32 - 1),
    'q': ('<q', -2**63, 2**63 - 1), 'Q': ('<Q', 0, 2**64 - 1),
    'c': ('<B', 0, 255),
}
ARRAY_ELEM = {'B': ('<B', 0, 255), 'W': ('<I', 0, 2**32 - 1)}   # D and H are handled apart

BY_NAME = {f[0]: (op, f[1].split(), f[2], f[3]) for op, f in enumerate(FUNCS)}


class TapeError(Exception):
    """code 3: row outside the replay set; code 4: malformed tape."""

    def __init__(self, code, msg):
        super().__init__(msg)
        self.code = code


def _bad(msg):
    raise TapeError(4, msg)


def _int(v, tok):
    fmt, lo, hi = INTS[tok] if tok in INTS else ARRAY_ELEM[tok]
    if isinstance(v, bool) or not isinstance(v, int):
        _bad('not an integer: %r' % (v,))
    if not lo <= v <= hi:
        _bad('integer out of range for %s: %r' % (tok, v))
    return struct.pack(fmt, v)


def _double(v):
    if not isinstance(v, str):
        _bad('a double is a hex-float string, got %r' % (v,))
    try:
        x = float.fromhex(v) if 'x' in v.lower() else float(v)
    except (ValueError, OverflowError):
        _bad('not a hex float: %r' % (v,))
    return struct.pack('<d', x)


def _split_handle(s, kind):
    """'<struct name>:<k>' of the expected kind -> k; anything else is malformed."""
    if not isinstance(s, str) or ':' not in s:
        _bad('not a handle string: %r' % (s,))
    name, _, k = s.rpartition(':')
    if name != KINDS[kind]:
        _bad('handle %r where a %s is expected' % (s, KINDS[kind]))
    if not (k.isascii() and k.isdigit() and k == str(int(k))):
        _bad('bad handle ordinal in %r' % (s,))
    return int(k)


def _handle(v, kind, seen, allow_null):
    """Pack one handle argument. A handle first seen here (its ordinal is the number seen so far) is created."""
    if v is None:
        if not allow_null:
            _bad('null handle in a handle list')
        return struct.pack('<H', NULL_ORD)
    k = _split_handle(v, kind)
    n = seen.get(kind, 0)
    if k >= MAX_ORD:
        _bad('handle ordinal %d >= %d in %r' % (k, MAX_ORD, v))
    if k > n:
        _bad('handle %r skips ordinal %d (first appearance numbers them in order)' % (v, n))
    if k == n:
        seen[kind] = n + 1
    return struct.pack('<H', k)


def _ret_handle(v, kind, seen):
    """The handle returned by an alloc row is created by it: its ordinal must be the next one of its kind."""
    k = _split_handle(v, kind)
    n = seen.get(kind, 0)
    if k != n or k >= MAX_ORD:
        _bad('returned handle %r should have ordinal %d' % (v, n))
    seen[kind] = n + 1


def _pack_call(row, seen):
    fn = row.get('fn')
    ent = BY_NAME.get(fn) if isinstance(fn, str) else None
    if ent is None:
        raise TapeError(3, 'function not in the table: %r' % (fn,))
    op, sig, ret, replayable = ent
    if not replayable:
        raise TapeError(3, '%s is not replayable' % fn)
    a = row.get('a')
    if not isinstance(a, list) or len(a) != len(sig):
        _bad('%s takes %d arguments' % (fn, len(sig)))
    rec = bytearray([op])
    lens, arrays = [], []
    for tok, v in zip(sig, a):
        t = tok[0]
        if t == 'h':
            rec += _handle(v, tok[2:], seen, True)
        elif t in INTS:
            rec += _int(v, t)
        elif t == 'd':
            rec += _double(v)
        elif t == '-':
            if isinstance(v, bool) or not isinstance(v, int):
                _bad('length argument is not an integer: %r' % (v,))
            lens.append(v)
        else:   # B W D H: u16 length, then the elements
            if not isinstance(v, list):
                _bad('array expected, got %r' % (v,))
            if len(v) > MAX_ARRAY:
                _bad('array of %d elements (at most %d)' % (len(v), MAX_ARRAY))
            arrays.append(len(v))
            rec += struct.pack('<H', len(v))
            for e in v:
                if t == 'D':
                    rec += _double(e)
                elif t == 'H':
                    rec += _handle(e, tok[2:], seen, False)
                else:
                    rec += _int(e, t)
    for ln in lens:
        if any(ln != al for al in arrays):
            _bad('%s: length argument %d differs from the array length %s' % (fn, ln, arrays))
    if len(set(arrays)) > 1:
        _bad('%s: arrays of different lengths %s' % (fn, arrays))
    if ret:
        if 'r' not in row:
            _bad('%s returns a handle but the row has no "r"' % fn)
        _ret_handle(row['r'], ret, seen)
    return bytes(rec)


def _pack_event(row, seen):
    ev = row['ev']
    if ev == 'READY':
        return bytes([EV_READY])
    if ev == 'GLINE':
        return bytes([EV_GLINE]) + _int(row.get('i'), 'I')
    if ev == 'CASE':
        seen.clear()
        return bytes([EV_CASE]) + _int(row.get('id'), 'I')
    _bad('unknown event %r' % (ev,))


def pack(rows):
    """List of tape rows (the header line excluded) -> KCP1 bytes. Raises TapeError (code 3 or 4) naming the row."""
    out = bytearray()
    seen = {}
    nrec = 0
    for idx, row in enumerate(rows):
        try:
            if not isinstance(row, dict):
                _bad('a row is a JSON object')
            if 'ev' in row:
                if row['ev'] == 'DRAIN':   # the exit barrier: no payload, no replay meaning
                    continue
                out += _pack_event(row, seen)
            elif 'fn' in row:
                out += _pack_call(row, seen)
            else:
                _bad('a row has "fn" or "ev"')
        except TapeError as e:
            raise TapeError(e.code, 'row %d: %s' % (idx, e)) from None
        nrec += 1
    return b'KCP1' + struct.pack('<II', 1, nrec) + bytes(out)


# ---------------------------------------------------------------- reading a pack back (--dump)

class _Reader:
    def __init__(self, data):
        self.d, self.i = data, 0

    def take(self, n):
        if self.i + n > len(self.d):
            _bad('truncated pack')
        b = self.d[self.i:self.i + n]
        self.i += n
        return b

    def u(self, fmt):
        return struct.unpack(fmt, self.take(struct.calcsize(fmt)))[0]


def _handle_text(rd, kind):
    o = rd.u('<H')
    return None if o == NULL_ORD else '%s:%d' % (KINDS[kind], o)


def unpack(data):
    """KCP1 bytes -> list of {"fn","a"} / {"ev",...} dicts (the --dump records)."""
    if data[:4] != b'KCP1':
        _bad('bad magic')
    rd = _Reader(data)
    rd.i = 4
    if rd.u('<I') != 1:
        _bad('bad version')
    nrec = rd.u('<I')
    recs = []
    for _ in range(nrec):
        op = rd.u('<B')
        if op == EV_READY:
            recs.append({'ev': 'READY'})
        elif op == EV_GLINE:
            recs.append({'ev': 'GLINE', 'i': rd.u('<I')})
        elif op == EV_CASE:
            recs.append({'ev': 'CASE', 'id': rd.u('<I')})
        elif op < len(FUNCS) and FUNCS[op][3]:
            name, sig = FUNCS[op][0], FUNCS[op][1].split()
            a, implied, alen = [], [], None
            for tok in sig:
                t = tok[0]
                if t == 'h':
                    a.append(_handle_text(rd, tok[2:]))
                elif t in INTS:
                    a.append(rd.u(INTS[t][0]))
                elif t == 'd':
                    a.append(float.hex(rd.u('<d')))
                elif t == '-':
                    implied.append(len(a))
                    a.append(None)
                else:
                    n = rd.u('<H')
                    alen = n
                    if t == 'D':
                        a.append([float.hex(rd.u('<d')) for _ in range(n)])
                    elif t == 'H':
                        a.append([_handle_text(rd, tok[2:]) for _ in range(n)])
                    else:
                        a.append([rd.u(ARRAY_ELEM[t][0]) for _ in range(n)])
            for pos in implied:
                a[pos] = alen
            recs.append({'fn': name, 'a': a})
        else:
            _bad('unknown opcode %d' % op)
    if rd.i != len(data):
        _bad('trailing bytes')
    return recs


# ---------------------------------------------------------------- command line

def _read_rows(path):
    try:
        with open(path, 'rb') as f:
            text = f.read().decode('utf-8')
    except (OSError, UnicodeDecodeError) as e:
        _bad('cannot read %s: %s' % (path, e))
    rows = []
    first = True
    for ln, line in enumerate(text.split('\n'), 1):
        if not line.strip():
            continue
        try:
            row = json.loads(line)
        except (ValueError, RecursionError):
            _bad('line %d is not JSON' % ln)
        if first and isinstance(row, dict) and 'tape' in row:   # the header line
            first = False
            if row['tape'] != 1:
                _bad('line %d: tape format %r is not 1' % (ln, row['tape']))
            continue
        first = False
        rows.append(row)
    return rows


def main(argv=None):
    ap = argparse.ArgumentParser(prog='pack_tape.py', description='tape T -> KCP1 chip pack')
    ap.add_argument('--tape', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--dump', action='store_true')
    args = ap.parse_args(argv)   # exit 2 on a usage error
    try:
        rows = _read_rows(args.tape)
        data = pack(rows)
        recs = unpack(data)
    except TapeError as e:
        print('pack_tape: %s' % e, file=sys.stderr)
        return e.code
    try:
        with open(args.out, 'wb') as f:
            f.write(data)
    except OSError as e:
        print('pack_tape: cannot write %s: %s' % (args.out, e), file=sys.stderr)
        return 2
    if args.dump:
        for r in recs:
            print(json.dumps(r, separators=(',', ':')))
    nev = sum(1 for r in recs if 'ev' in r)
    print('packed %d records, %d bytes, %d events' % (len(recs), len(data), nev))
    return 0


if __name__ == '__main__':
    sys.exit(main())
