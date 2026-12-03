#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Tests of pack_tape.py (tape T -> KCP1, contract 4.1 and 4.9). Run: python3 test_pack_tape.py; the last line is OK."""
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import pack_tape  # noqa: E402

PACK = os.path.join(HERE, 'pack_tape.py')
W1 = os.path.normpath(os.path.join(HERE, '..', '..', '..', '..', 'test', 'kc', 'tape', 'w1.tape.jsonl'))
HEADER = {'tape': 1, 'klipper': '2817b348e23c779b68ae5f27f2b9b9af8cfcf0da', 'scenario': 't', 'python': '3.12.3',
          'dict_sha256': '0' * 64}


def hdr(n):
    return b'KCP1' + struct.pack('<II', 1, n)


def call(fn, a, r=None):
    row = {'fn': fn, 'a': a}
    if r is not None:
        row['r'] = r
    return row


def hx(x):
    return float.hex(float(x))


def read_bytes(path):
    """The file's bytes, or None if it does not exist."""
    if not os.path.exists(path):
        return None
    with open(path, 'rb') as f:
        return f.read()


def cli(lines, *extra, header=True):
    """Write a tape (rows as dicts or raw strings) and run pack_tape.py on it: (exit code, stdout, stderr, pack bytes or None)."""
    with tempfile.TemporaryDirectory() as d:
        tape, out = os.path.join(d, 't.tape.jsonl'), os.path.join(d, 't.kcp1')
        with open(tape, 'w') as f:
            if header:
                f.write(json.dumps(HEADER, separators=(',', ':')) + '\n')
            for ln in lines:
                f.write((ln if isinstance(ln, str) else json.dumps(ln, separators=(',', ':'))) + '\n')
        p = subprocess.run([sys.executable, PACK, '--tape', tape, '--out', out, *extra], capture_output=True, text=True)
        data = read_bytes(out)
        return p.returncode, p.stdout, p.stderr, data


class PackTape(unittest.TestCase):
    def test_known_bytes(self):
        rows = [
            call('serialqueue_alloc', [7, 102, 0], 'serialqueue:0'),
            call('trapq_alloc', [], 'trapq:0'),
            call('trapq_set_position', ['trapq:0', '0x1.0p+0', '0x1.8p+1', '0x0.0p+0', '-0x1.0p+0']),
            call('serialqueue_send', ['serialqueue:0', 'command_queue:0', [1, 2, 3], 3, 0, 10, 0]),
            {'ev': 'READY'},
            {'ev': 'GLINE', 'i': 7},
            {'ev': 'DRAIN'},
            {'ev': 'CASE', 'id': 1},
        ]
        want = bytes.fromhex(
            '4b435031' + '01000000' + '07000000'
            + '00' + '07000000' + '66' + '00000000'
            + '1e'
            + '22' + '0000' + '000000000000f03f' + '0000000000000840' + '0000000000000000' + '000000000000f0bf'
            + '05' + '0000' + '0000' + '0300' + '010203' + '0000000000000000' + '0a00000000000000' + '0000000000000000'
            + 'f0'
            + 'f1' + '07000000'
            + 'f2' + '01000000')
        self.assertEqual(pack_tape.pack(rows), want)
        rc, out, err, data = cli(rows)
        self.assertEqual((rc, err), (0, ''))
        self.assertEqual(data, want)
        self.assertEqual(out.splitlines()[-1], 'packed 7 records, %d bytes, 3 events' % len(want))

    def test_roundtrip(self):
        shaper_a = [hx(0.25), hx(0.5), hx(-0.125)]
        shaper_t = [hx(0.0), hx(0.0125), hx(0.025)]
        rows = [
            call('serialqueue_alloc', [7, 102, 0], 'serialqueue:0'),
            call('serialqueue_alloc_commandqueue', [], 'command_queue:0'),
            call('stepcompress_alloc', [1], 'stepcompress:0'),
            call('stepcompress_alloc', [2], 'stepcompress:1'),
            call('stepcompress_fill', ['stepcompress:0', 4200, 1, -2]),
            call('stepcompress_set_invert_sdir', ['stepcompress:0', 1]),
            call('steppersync_alloc', ['serialqueue:0', ['stepcompress:0', 'stepcompress:1'], 2, 500], 'steppersync:0'),
            call('steppersync_set_time', ['steppersync:0', hx(0.0), hx(168e6)]),
            call('trapq_alloc', [], 'trapq:0'),
            call('cartesian_stepper_alloc', [120], 'stepper_kinematics:0'),
            call('itersolve_set_stepcompress', ['stepper_kinematics:0', 'stepcompress:0', hx(1 / 320.0)]),
            call('itersolve_set_trapq', ['stepper_kinematics:0', 'trapq:0']),
            call('itersolve_set_trapq', ['stepper_kinematics:0', None]),
            call('trapq_append', ['trapq:0'] + [hx(v) for v in (1.5, 0.0, 0.1, 0.0, 0, 0, 0, 1, 0, 0, 100.0, 100.0, -0.0)]),
            {'ev': 'READY'},
            {'ev': 'GLINE', 'i': 0},
            call('itersolve_generate_steps', ['stepper_kinematics:0', hx(2.0)], 0),
            call('steppersync_flush', ['steppersync:0', 336000000, 0], 0),
            call('stepcompress_set_last_position', ['stepcompress:0', 2**40, -5], 0),
            call('stepcompress_queue_msg', ['stepcompress:0', [1, 2, 4294967295], 3], 0),
            call('stepcompress_queue_mq_msg', ['stepcompress:0', 2**63, [9], 1], 0),
            call('serialqueue_send', ['serialqueue:0', 'command_queue:0', [], 0, 0, 2**64 - 1, 0]),
            call('serialqueue_set_clock_est', ['serialqueue:0', hx(168e6), hx(1.25), 2**40 + 1, 77]),
            call('input_shaper_alloc', [], 'stepper_kinematics:1'),
            call('input_shaper_set_sk', ['stepper_kinematics:1', 'stepper_kinematics:0'], 0),
            call('input_shaper_set_shaper_params', ['stepper_kinematics:1', 120, 3, shaper_a, shaper_t], 0),
            call('trdispatch_alloc', [], 'trdispatch:0'),
            call('trdispatch_mcu_alloc', ['trdispatch:0', 'serialqueue:0', 'command_queue:0', 5, 6, 7, 8], 'trdispatch_mcu:0'),
            call('trdispatch_mcu_setup', ['trdispatch_mcu:0', 1, 2, 3, 4]),
            call('trdispatch_start', ['trdispatch:0', 1]),
            {'ev': 'DRAIN'},
            {'ev': 'CASE', 'id': 3},
            call('trapq_alloc', [], 'trapq:0'),
            {'ev': 'DRAIN'},
        ]
        rc, out, err, data = cli(rows, '--dump')
        self.assertEqual((rc, err), (0, ''))
        expect = [r for r in rows if r.get('ev') != 'DRAIN']
        lines = [ln for ln in out.splitlines() if ln.startswith('{')]
        self.assertEqual(len(lines), len(expect))
        for got_line, row in zip(lines, expect):
            got = json.loads(got_line)
            if 'ev' in row:
                self.assertEqual(got, {k: row[k] for k in ('ev', 'i', 'id') if k in row})
            else:
                self.assertEqual(set(got), {'fn', 'a'})
                self.assertEqual((got['fn'], got['a']), (row['fn'], row['a']))
        nev = sum(1 for r in expect if 'ev' in r)
        self.assertEqual(out.splitlines()[-1], 'packed %d records, %d bytes, %d events' % (len(expect), len(data), nev))
        self.assertEqual(data[8:12], struct.pack('<I', len(expect)))

    def test_nan_inf_negzero(self):
        rows = [call('trapq_alloc', [], 'trapq:0'),
                call('trapq_set_position', ['trapq:0', 'nan', 'inf', '-0x0.0p+0', '-inf'])]
        rc, out, err, data = cli(rows, '--dump')
        self.assertEqual(rc, 0, err)
        body = data[12 + 1 + 1 + 2:]   # header, trapq_alloc (1 byte), opcode and handle of the second record
        got = [struct.unpack('<Q', body[i:i + 8])[0] for i in range(0, 32, 8)]
        want = [struct.unpack('<Q', struct.pack('<d', v))[0] for v in (float('nan'), float('inf'), -0.0, float('-inf'))]
        self.assertEqual(got, want)
        self.assertEqual(got[2], 0x8000000000000000)
        dumped = json.loads([ln for ln in out.splitlines() if ln.startswith('{')][1])
        self.assertEqual(dumped['a'], ['trapq:0', 'nan', 'inf', '-0x0.0p+0', '-inf'])

    def test_rejects(self):
        sq = call('serialqueue_alloc', [7, 102, 0], 'serialqueue:0')
        tq = call('trapq_alloc', [], 'trapq:0')
        pos = ['0x0.0p+0'] * 4

        def code(*lines, **kw):
            rc, _, err, data = cli(list(lines), **kw)
            if rc != 0:
                self.assertIsNone(data, 'a rejected tape wrote a pack')
            return rc

        # not replayable (table rows 7, 21, 35) or not in the table: 3
        self.assertEqual(code(sq, call('serialqueue_get_stats', ['serialqueue:0', {'buf': 4096}, 4096], 1)), 3)
        self.assertEqual(code(sq, call('stepcompress_extract_old', ['stepcompress:0', {'buf': 8}, 1, 0, 1], 0)), 3)
        self.assertEqual(code(tq, call('trapq_extract_old', ['trapq:0', {'buf': 8}, 1, '0x0.0p+0', '0x0.0p+0'], 0)), 3)
        self.assertEqual(code(call('corexy_stepper_alloc', ['x'], 'stepper_kinematics:0')), 3)
        # malformed: 4
        self.assertEqual(code(tq, call('trapq_free', ['bogus'])), 4)
        self.assertEqual(code(tq, call('trapq_free', ['trapq:x'])), 4)
        self.assertEqual(code(tq, '{"fn":"trapq_free","a":["trapq:0"'), 4)
        self.assertEqual(code('not json at all'), 4)
        self.assertEqual(code(call('serialqueue_send', ['serialqueue:0', 'command_queue:0', [1, 2, 3], 4, 0, 10, 0])), 4)
        self.assertEqual(code(call('stepcompress_queue_msg', ['stepcompress:0', [1, 2], 3], 0)), 4)
        self.assertEqual(code(call('input_shaper_set_shaper_params', ['stepper_kinematics:0', 120, 2, ['0x0.0p+0'] * 3, ['0x0.0p+0'] * 3])), 4)
        self.assertEqual(code(call('input_shaper_set_shaper_params', ['stepper_kinematics:0', 120, 2, ['0x0.0p+0'] * 2, ['0x0.0p+0'] * 3])), 4)
        self.assertEqual(code(tq, call('trapq_set_position', ['trapq:0'] + pos[:3])), 4)               # wrong argument count
        self.assertEqual(code(tq, call('trapq_set_position', ['trapq:0', 1.5, '0x0.0p+0', '0x0.0p+0', '0x0.0p+0'])), 4)  # JSON number
        self.assertEqual(code(tq, call('trapq_set_position', ['trapq:0', 'xyz', '0x0.0p+0', '0x0.0p+0', '0x0.0p+0'])), 4)
        self.assertEqual(code(call('stepcompress_alloc', [-1], 'stepcompress:0')), 4)
        self.assertEqual(code(call('stepcompress_alloc', [True], 'stepcompress:0')), 4)
        self.assertEqual(code(call('stepcompress_alloc', [2**32], 'stepcompress:0')), 4)
        self.assertEqual(code(tq, call('trapq_free', ['serialqueue:0'])), 4)                            # wrong struct name
        self.assertEqual(code(tq, call('trapq_free', ['trapq:2'])), 4)                                  # skips an ordinal
        self.assertEqual(code(call('trapq_alloc', [], 'trapq:1')), 4)                                   # returns a wrong ordinal
        self.assertEqual(code(call('trapq_alloc', [])), 4)                                              # no "r"
        self.assertEqual(code(call('serialqueue_send', ['serialqueue:0', 'command_queue:0', [1] * 65, 65, 0, 10, 0])), 4)
        self.assertEqual(code(call('steppersync_alloc', ['serialqueue:0', [None], 1, 500], 'steppersync:0')), 4)
        self.assertEqual(code({'n': 0}), 4)
        self.assertEqual(code({'ev': 'BOGUS'}), 4)
        self.assertEqual(code({'ev': 'GLINE'}), 4)
        self.assertEqual(code(call('trapq_free', ['trapq:64'])), 4)
        # usage
        p = subprocess.run([sys.executable, PACK], capture_output=True, text=True)
        self.assertEqual(p.returncode, 2)
        # an unreadable tape
        p = subprocess.run([sys.executable, PACK, '--tape', '/nonexistent/x', '--out', '/tmp/x.kcp1'], capture_output=True, text=True)
        self.assertEqual(p.returncode, 4)

    def test_header_is_optional_and_checked(self):
        row = call('trapq_alloc', [], 'trapq:0')
        rc, _, err, data = cli([row], header=False)
        self.assertEqual((rc, data), (0, hdr(1) + b'\x1e'), err)
        rc, _, _, data = cli([row])
        self.assertEqual((rc, data), (0, hdr(1) + b'\x1e'))
        with tempfile.TemporaryDirectory() as d:
            tape = os.path.join(d, 't.tape.jsonl')
            with open(tape, 'w') as f:
                f.write('{"tape":2}\n')
            p = subprocess.run([sys.executable, PACK, '--tape', tape, '--out', os.path.join(d, 'o')], capture_output=True)
            self.assertEqual(p.returncode, 4)

    def test_null_handle(self):
        row = call('itersolve_set_trapq', ['stepper_kinematics:0', None])
        want = hdr(1) + bytes.fromhex('19' + '0000' + 'ffff')
        self.assertEqual(pack_tape.pack([row]), want)
        rc, out, err, data = cli([row], '--dump')
        self.assertEqual((rc, err, data), (0, '', want))
        self.assertEqual(json.loads(out.splitlines()[0]), {'fn': 'itersolve_set_trapq', 'a': ['stepper_kinematics:0', None]})

    def test_ordinal_reset_on_case(self):
        ok = [call('trapq_alloc', [], 'trapq:0'), call('trapq_alloc', [], 'trapq:1'),
              {'ev': 'CASE', 'id': 1},
              call('trapq_alloc', [], 'trapq:0'), call('trapq_free', ['trapq:0'])]
        self.assertEqual(cli(ok)[0], 0)
        # no CASE row: the second trapq is ordinal 1
        self.assertEqual(cli([call('trapq_alloc', [], 'trapq:0'), call('trapq_alloc', [], 'trapq:0')])[0], 4)
        # after CASE the numbering restarts: trapq:1 is not the next ordinal, and trapq:1 is not live
        self.assertEqual(cli(ok[:2] + [{'ev': 'CASE', 'id': 1}, call('trapq_alloc', [], 'trapq:1')])[0], 4)
        self.assertEqual(cli(ok[:2] + [{'ev': 'CASE', 'id': 1}, call('trapq_free', ['trapq:1'])])[0], 4)
        # kinds count separately
        mixed = [call('trapq_alloc', [], 'trapq:0'), call('serialqueue_alloc', [0, 116, 0], 'serialqueue:0'),
                 call('serialqueue_alloc', [0, 116, 0], 'serialqueue:1'), call('trapq_free', ['trapq:0'])]
        self.assertEqual(cli(mixed)[0], 0)

    def test_handle_first_seen_as_argument(self):
        # contract 4.1: a handle is created when first seen as an argument or a return value
        rows = [call('serialqueue_send', ['serialqueue:0', 'command_queue:0', [1], 1, 0, 1, 0]),
                call('serialqueue_alloc_commandqueue', [], 'command_queue:1'),
                call('serialqueue_send', ['serialqueue:0', 'command_queue:1', [2], 1, 0, 2, 0])]
        self.assertEqual(cli(rows)[0], 0)
        # the returned handle takes the next ordinal after the one first seen as an argument
        self.assertEqual(cli(rows[:1] + [call('serialqueue_alloc_commandqueue', [], 'command_queue:0')])[0], 4)

    def test_w1_size(self):
        if not os.path.exists(W1):
            print('SKIP no w1 tape', flush=True)
            return
        with open(W1) as f:
            rows = [json.loads(ln) for ln in f if ln.strip()][1:]
        ndrain = sum(1 for r in rows if r.get('ev') == 'DRAIN')
        self.assertEqual(ndrain, 2)
        rc, out, err, data = cli_file(W1)
        self.assertEqual(rc, 0, err)
        self.assertTrue(150000 <= len(data) <= 300000, len(data))
        self.assertEqual(struct.unpack('<I', data[8:12])[0], len(rows) - ndrain)
        self.assertEqual(out.splitlines()[-1].split(' ')[:2], ['packed', str(len(rows) - ndrain)])


def cli_file(tape):
    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, 'w1.kcp1')
        p = subprocess.run([sys.executable, PACK, '--tape', tape, '--out', out], capture_output=True, text=True)
        return p.returncode, p.stdout, p.stderr, read_bytes(out)


if __name__ == '__main__':
    unittest.main(verbosity=1)
