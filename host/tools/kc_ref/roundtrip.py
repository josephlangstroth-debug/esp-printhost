#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""roundtrip: check the Python-sent records of a kc_ref run against Klipper's encoder and an independent model of it (contract 5.1, P0.8).

  roundtrip.py --ref <dir> --dict <file> [--rpi-dict <file>]       (default --rpi-dict $KC_INPUTS/dict/linux.dict)

Runs inside the noble sandbox (it imports Klipper's msgproto from $KC_INPUTS/klipper/klippy). For every record with `py: true` of
<dir>/m.jsonl (parsed with --dict) and <dir>/m2.jsonl (parsed with --rpi-dict; absent for a one-MCU scenario, then it is not checked):
  1. MessageFormat.encode_by_name(**args) of the parser built from the dictionary must give the record's `bytes`;
  2. the model must give them too: vlq(msgid), then for each parameter in wire order vlq(enums[<enumeration>][key]) for an enumerated parameter
     (a pin such as PB12 stays a key string in `args`, msgproto.py:98-101 maps it through `enums` before the VLQ encoder), the length byte plus the
     bytes for %s, %.*s and %*s, and vlq(v) for every other integer. Any other parameter type is `unsupported arg type` and fails.
A bytes-valued argument (a %*s buffer) is a lowercase hex string in m.jsonl (JSON cannot hold bytes) and is converted back with bytes.fromhex.
vlq(v) replicates PT_uint32.encode (msgproto.py:42-47) exactly: five conditional bytes, no 64-bit extension.

Output: `roundtrip <id>: <n> + <n2> python messages, MessageFormat.encode ok, PyVlq ok [ok]` (`<n> python messages` without m2.jsonl), or the same
line with the failing check named FAIL and ending `[FAIL: <name> <hex a> <hex b>]` (a: the record's bytes, b: what the check computed, or
`error:<text>`) for the first failing record. Exit 0 ok, 1 a check failed, 2 usage or unreadable input.
"""
import argparse
import json
import os
import sys

INT_FORMATS = ('%u', '%i', '%hu', '%hi', '%c')
BUFFER_FORMATS = ('%s', '%.*s', '%*s')


def vlq(v):
    """PT_uint32.encode of msgproto.py:42-47 as bytes."""
    out = []
    if v >= 0xc000000 or v < -0x4000000:
        out.append((v >> 28) & 0x7f | 0x80)
    if v >= 0x180000 or v < -0x80000:
        out.append((v >> 21) & 0x7f | 0x80)
    if v >= 0x3000 or v < -0x1000:
        out.append((v >> 14) & 0x7f | 0x80)
    if v >= 0x60 or v < -0x20:
        out.append((v >> 7) & 0x7f | 0x80)
    out.append(v & 0x7f)
    return bytes(out)


class Unsupported(Exception):
    pass


def enumeration_of(enumerations, name):
    """The enumeration of parameter `name`: the first one (dictionary order) with name == enum or name ending in '_' + enum (msgproto.lookup_params)."""
    for enum_name in enumerations:
        if name == enum_name or name.endswith('_' + enum_name):
            return enum_name
    return None


def model(mp, rec):
    """The wire bytes of a record by the rules above (not by Klipper's encoder objects)."""
    mf = mp.messages_by_name[rec['name']]
    out = bytearray(vlq(mp.msgid_by_format[mf.msgformat]))
    args = dict((k, v) for k, v in rec['args'])
    for part in mf.msgformat.split()[1:]:
        pname, fmt = part.split('=')
        v = args[pname]
        enum_name = enumeration_of(mp.enumerations, pname)
        if enum_name is not None:
            out += vlq(mp.enumerations[enum_name][v])
        elif fmt in BUFFER_FORMATS:
            b = bytes.fromhex(v)
            out.append(len(b))
            out += b
        elif fmt in INT_FORMATS:
            out += vlq(v)
        else:
            raise Unsupported('unsupported arg type %s' % fmt)
    return bytes(out)


def klipper_encode(mp, rec):
    """MessageFormat.encode_by_name of the parser with the record's arguments (buffers back from their hex strings)."""
    mf = mp.messages_by_name[rec['name']]
    kwargs = {}
    for k, v in rec['args']:
        t = mf.name_to_type[k]
        kwargs[k] = bytes.fromhex(v) if t.is_dynamic_string else v
    return bytes(bytearray(mf.encode_by_name(**kwargs)))


def read_jsonl(path):
    with open(path, 'rb') as f:
        return [json.loads(line) for line in f.read().decode('ascii').split('\n') if line]


def check_stream(mp, records):
    """(n python records, first failure or None, encode ok, model ok) for one stream; a failure is (name, hex a, hex b)."""
    n = 0
    fail = None
    enc_ok = model_ok = True
    for rec in records:
        if not rec.get('py'):
            continue
        n += 1
        want = rec['bytes']
        for which, fn in (('encode', klipper_encode), ('model', model)):
            try:
                got = fn(mp, rec).hex()
            except Unsupported as e:
                got = 'error:%s' % str(e).replace(' ', '_')
            except Exception as e:
                got = 'error:%s:%s' % (type(e).__name__, str(e).replace(' ', '_'))
            if got != want:
                if which == 'encode':
                    enc_ok = False
                else:
                    model_ok = False
                if fail is None:
                    fail = (rec['name'], want, got)
    return n, fail, enc_ok, model_ok


def main(argv=None):
    ap = argparse.ArgumentParser(prog='roundtrip.py', add_help=False)
    ap.add_argument('--ref', required=True)
    ap.add_argument('--dict', dest='dictionary', required=True)
    ap.add_argument('--rpi-dict', dest='rpi_dict')
    try:
        a = ap.parse_args(argv)
    except SystemExit:
        print('usage: roundtrip.py --ref DIR --dict FILE [--rpi-dict FILE]', file=sys.stderr)
        return 2
    inputs = os.environ.get('KC_INPUTS', '/shared/home/hpc/ratos-esp/kc/inputs')
    sys.path.insert(0, os.path.join(inputs, 'klipper', 'klippy'))
    try:
        import msgproto
    except ImportError as e:
        print('roundtrip: cannot import msgproto from %s: %s' % (inputs, e), file=sys.stderr)
        return 2
    m_path = os.path.join(a.ref, 'm.jsonl')
    m2_path = os.path.join(a.ref, 'm2.jsonl')
    rpi_dict = a.rpi_dict or os.path.join(inputs, 'dict', 'linux.dict')
    try:
        streams = [('m', a.dictionary, read_jsonl(m_path))]
        if os.path.exists(m2_path):
            streams.append(('m2', rpi_dict, read_jsonl(m2_path)))
        parsers = []
        for _, dictionary, _recs in streams:
            mp = msgproto.MessageParser()
            with open(dictionary, 'rb') as f:
                mp.process_identify(f.read(), decompress=False)
            parsers.append(mp)
    except (OSError, ValueError) as e:
        print('roundtrip: %s' % e, file=sys.stderr)
        return 2
    sid = os.path.basename(os.path.normpath(a.ref))
    try:
        with open(os.path.join(a.ref, 'meta.json'), encoding='ascii') as f:
            sid = json.load(f).get('scenario', sid)
    except (OSError, ValueError):
        pass
    counts, fail, enc_ok, model_ok = [], None, True, True
    for (_, _, recs), mp in zip(streams, parsers):
        n, f, e, m = check_stream(mp, recs)
        counts.append(n)
        enc_ok, model_ok = enc_ok and e, model_ok and m
        fail = fail or f
    line = 'roundtrip %s: %s python messages, MessageFormat.encode %s, PyVlq %s' % (
        sid, ' + '.join(str(n) for n in counts), 'ok' if enc_ok else 'FAIL', 'ok' if model_ok else 'FAIL')
    if fail is None:
        print(line + ' [ok]')
        return 0
    print(line + ' [FAIL: %s %s %s]' % fail)
    return 1


if __name__ == '__main__':
    sys.exit(main())
