# SPDX-License-Identifier: GPL-3.0-only
# Raw .serial de-framer: the splitter loop of stage2-groundwork/evidence/s2d/exp/rawcheck.py (lines 6-26) over
# MessageParser.check_packet, made strict (contract 1.2). It splits a recorded host-to-MCU byte stream into message blocks and each block
# into commands. Unlike rawcheck.py it never resyncs: a bad block or a leftover byte means the recording is not a clean stream.
#
#   cmds, blocks = deframe(data, parser)
#       parser   a msgproto.MessageParser that has processed the dictionary of the MCU the stream was sent to
#       cmds[i]  {"raw": <hex of the command's bytes in the block>, "name": <command name>, "params": <decoded params dict>}
#       blocks   number of blocks
#   DeframeError: a negative check_packet result (bad length, sequence, sync or CRC), a block cut short, trailing bytes that do not make a
#   block, an unknown command id, or a command that overruns its block.
# CLI (Task P0.3): deframe.py --serial F --dict D --out M --as-m [--first-c N] writes raw M records (contract 4.2) for a serial file with no tape.
import argparse
import json
import os
import sys

import msgproto


class DeframeError(Exception):
    pass


def deframe(data, parser):
    buf = bytearray(data)
    off = 0  # offset of buf[0] in data, for messages
    cmds = []
    blocks = 0
    while buf:
        n = parser.check_packet(buf)
        if n == 0:
            raise DeframeError('%d leftover byte(s) at offset %d do not make a block' % (len(buf), off))
        if n < 0:
            raise DeframeError('bad block at offset %d (length, sequence, sync or CRC)' % off)
        block = buf[:n]
        del buf[:n]
        blocks += 1
        pos = msgproto.MESSAGE_HEADER_SIZE
        end = n - msgproto.MESSAGE_TRAILER_SIZE
        while pos < end:
            try:
                msgid, _ = parser.msgid_parser.parse(block, pos)
                fmt = parser.messages_by_id.get(msgid)
                if fmt is None:
                    raise DeframeError('unknown command id %d in the block at offset %d' % (msgid, off))
                params, npos = fmt.parse(block, pos)
            except IndexError:
                raise DeframeError('command cut short in the block at offset %d' % off)
            if npos > end:
                raise DeframeError('command %s overruns the block at offset %d' % (fmt.name, off))
            cmds.append({'raw': bytes(block[pos:npos]).hex(), 'name': fmt.name, 'params': params})
            pos = npos
        off += n
    return cmds, blocks


def plain(v):
    """A decoded or captured argument as JSON can hold it: bytes-like values (%s, %.*s, %*s) become a lowercase hex string, anything else
    (int, enumeration key string) stays."""
    if isinstance(v, (bytes, bytearray)):
        return bytes(v).hex()
    return v


def decoded_args(params):
    """[[name, value], ...] in parameter order from a `params` dict of deframe() (contract 4.2: unsigned values are the 32-bit masked ones)."""
    return [[k, plain(v)] for k, v in params.items()]


def m_record(i, q, phase, py, name, raw_hex, args, min_clock, req_clock, notify_id):
    """One raw M record of contract 4.2, keys in the written order."""
    return {'i': i, 'q': q, 'phase': phase, 'py': py, 'name': name, 'bytes': raw_hex, 'args': args,
            'min_clock': min_clock, 'req_clock': req_clock, 'notify_id': notify_id}


def write_jsonl(path, records):
    """Contract 4: one compact ASCII JSON object per line, written to `path` (a temporary name is renamed over it)."""
    tmp = path + '.tmp'
    with open(tmp, 'wb') as f:
        for r in records:
            f.write((json.dumps(r, separators=(',', ':'), ensure_ascii=True) + '\n').encode('ascii'))
    os.replace(tmp, path)


def as_m_records(cmds, first_c):
    """Raw M records for a serial file without a tape: py false, q and clocks null, phase C for the first `first_c` commands."""
    return [m_record(i, None, 'C' if i < first_c else 'R', False, c['name'], c['raw'], decoded_args(c['params']), None, None, None)
            for i, c in enumerate(cmds)]


def main(argv=None):
    """CLI: deframe.py --serial <file> --dict <dictionary> --out <m.jsonl> --as-m [--first-c N]. Exit 0 ok, 2 usage or unreadable input,
    3 the stream is not clean (DeframeError)."""
    ap = argparse.ArgumentParser(prog='deframe.py', add_help=False)
    ap.add_argument('--serial', required=True)
    ap.add_argument('--dict', dest='dictionary', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--as-m', action='store_true')
    ap.add_argument('--first-c', type=int, default=0)
    try:
        a = ap.parse_args(argv)
    except SystemExit:
        print('usage: deframe.py --serial FILE --dict DICT --out M.JSONL --as-m [--first-c N]', file=sys.stderr)
        return 2
    if not a.as_m or a.first_c < 0:
        print('deframe: only --as-m is implemented and --first-c must not be negative', file=sys.stderr)
        return 2
    try:
        mp = msgproto.MessageParser()
        with open(a.dictionary, 'rb') as f:
            mp.process_identify(f.read(), decompress=False)
        with open(a.serial, 'rb') as f:
            data = f.read()
    except OSError as e:
        print('deframe: %s' % e, file=sys.stderr)
        return 2
    try:
        cmds, _ = deframe(data, mp)
    except DeframeError as e:
        print('deframe: %s' % e, file=sys.stderr)
        return 3
    write_jsonl(a.out, as_m_records(cmds, a.first_c))
    return 0


if __name__ == '__main__':
    sys.exit(main())
