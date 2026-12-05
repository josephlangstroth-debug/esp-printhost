# SPDX-License-Identifier: GPL-3.0-only
# Self-test of deframe.py. Runs inside the noble sandbox (it imports Klipper's msgproto):
#   KN --name s2-p0-df -- 'python -m unittest discover -s host/tools/kc_ref -p "test_deframe.py"'
import json
import os
import sys
import tempfile
import unittest

KC_INPUTS = os.environ.get('KC_INPUTS', '/shared/home/hpc/ratos-esp/kc/inputs')
sys.path.insert(0, os.path.join(KC_INPUTS, 'klipper', 'klippy'))
import msgproto  # noqa: E402

import deframe  # noqa: E402

DICT = os.path.join(KC_INPUTS, 'dict', 'skr2.dict')
T4 = os.path.join(KC_INPUTS, 'baseline', 't4.serial')
if not os.path.exists(T4):
    T4 = '/shared/home/hpc/ratos-esp/s2u/out/t4.serial'


def parser():
    mp = msgproto.MessageParser()
    with open(DICT, 'rb') as f:
        mp.process_identify(f.read(), decompress=False)
    return mp


MP = parser()


def cmd(text):
    return bytes(MP.create_command(text))


def block(cmds, seq=0x10):
    """[len][seq][payload][crc hi][crc lo][0x7e]"""
    body = bytearray([2 + sum(len(c) for c in cmds) + 3, seq])
    for c in cmds:
        body += c
    body += bytes(msgproto.crc16_ccitt(body))
    body.append(msgproto.MESSAGE_SYNC)
    return bytes(body)


class DeframeCase(unittest.TestCase):
    def two(self):
        return block([cmd('allocate_oids count=29'), cmd('finalize_config crc=942140474')])

    def test_two_commands_one_block(self):
        cmds, blocks = deframe.deframe(self.two(), MP)
        self.assertEqual(([c['name'] for c in cmds], blocks), (['allocate_oids', 'finalize_config'], 1))
        self.assertEqual(cmds[0]['params'], {'count': 29})
        self.assertEqual(cmds[1]['raw'], cmd('finalize_config crc=942140474').hex())

    def test_bad_crc_raises(self):
        b = bytearray(self.two())
        b[-2] ^= 0xff
        with self.assertRaises(deframe.DeframeError):
            deframe.deframe(bytes(b), MP)

    def test_leftover_byte_raises(self):
        with self.assertRaises(deframe.DeframeError):
            deframe.deframe(self.two() + b'\x05', MP)

    def test_deframe_as_m_first_c(self):
        cmds = [cmd('allocate_oids count=29'), cmd('finalize_config crc=942140474'), cmd('get_uptime')]
        with tempfile.TemporaryDirectory() as d:
            f, m = os.path.join(d, 'x.serial'), os.path.join(d, 'm.jsonl')
            with open(f, 'wb') as fh:
                fh.write(block(cmds))
            self.assertEqual(deframe.main(['--serial', f, '--dict', DICT, '--out', m, '--as-m', '--first-c', '2']), 0)
            with open(m, 'rb') as fh:
                recs = [json.loads(line) for line in fh.read().decode('ascii').split('\n') if line]
        self.assertEqual([(r['i'], r['phase']) for r in recs], [(0, 'C'), (1, 'C'), (2, 'R')])
        for r, c in zip(recs, cmds):
            self.assertEqual((r['py'], r['q'], r['min_clock'], r['req_clock'], r['notify_id']), (False, None, None, None, None))
            self.assertEqual(r['bytes'], c.hex())
        self.assertEqual([(r['name'], r['args']) for r in recs], [('allocate_oids', [['count', 29]]), ('finalize_config', [['crc', 942140474]]),
                                                                  ('get_uptime', [])])
        self.assertEqual(list(recs[0]), ['i', 'q', 'phase', 'py', 'name', 'bytes', 'args', 'min_clock', 'req_clock', 'notify_id'])

    def test_r4_t4_serial(self):
        with open(T4, 'rb') as f:
            data = f.read()
        cmds, blocks = deframe.deframe(data, MP)
        self.assertEqual((len(cmds), blocks, cmds[0]['name']), (5339, 1873, 'allocate_oids'))


if __name__ == '__main__':
    unittest.main()
