#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Tests of ops_report.py (the counter table of contract 5.4 GCH). Run: python3 test_ops_report.py; the last line is OK."""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from fractions import Fraction

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import ops_report  # noqa: E402

TOOL = os.path.join(HERE, 'ops_report.py')
LINE = 'ops scenario=d2_0 axis=X steps=88000 adddf3=10 subdf3=5 muldf3=4 divdf3=1 cmp=7 conv=2 total=29 per_step=0.00'
COUNTS = {'steps': 88000, 'adddf3': 10, 'subdf3': 5, 'muldf3': 4, 'divdf3': 1, 'cmp': 7, 'conv': 2, 'total': 29}

# a chip log: the ROM banner and IDF lines around the driver's lines, CRLF as the UART gives them
LOG = '\r\n'.join([
    'ESP-ROM:esp32s3-20210327', 'rst:0x1 (POWERON),boot:0x4 (SPI_FLASH_BOOT)', 'I (86) main_task: Calling app_main()',
    'KC_P10_START scenario=d2_0 pack_bytes=888',
    'digest scenario=d2_0 case=0 msgs=26 queue_step=25 set_next_step_dir=1 steps=88000 D_pay=0 D_full=0 D_batch=0',
    LINE,
    'ops scenario=d2_0 axis=E steps=1000 adddf3=1000 subdf3=0 muldf3=1000 divdf3=0 cmp=0 conv=0 total=2000 per_step=2.00',
    'ops-note scenario=d2_0 shaper=no',
    'ops-other scenario=d2_0 total=77',
    'KC_P10_RESULTS rc=0', ''])


def run_cli(*args):
    p = subprocess.run([sys.executable, TOOL] + list(args), capture_output=True, text=True)
    return p.returncode, p.stdout, p.stderr


class OpsReport(unittest.TestCase):
    def test_parse_line(self):
        self.assertEqual(ops_report.parse_line(LINE), COUNTS)
        self.assertEqual(ops_report.parse_ops(LINE)[:2], ('d2_0', 'X'))

    def test_parse_line_rejects(self):
        bad_total = LINE.replace('total=29', 'total=30')
        with self.assertRaises(ValueError):
            ops_report.parse_line(bad_total)
        for bad in (LINE.replace('axis=X', 'axis=Q'), LINE.replace(' per_step=0.00', ''), LINE.replace('conv=2', 'conv=-2'),
                    'ops-note scenario=d2_0 shaper=no', ''):
            with self.assertRaises(ValueError, msg=bad):
                ops_report.parse_line(bad)

    def test_per_step_is_integer_arithmetic(self):
        self.assertEqual(ops_report.per_step({'steps': 3200, 'total': 14000}), '4.37')   # 1400000 / 3200 = 437.5, truncated
        self.assertEqual(ops_report.per_step({'steps': 0, 'total': 5}), '0.00')

    def test_json_name(self):
        with tempfile.TemporaryDirectory() as d:
            log = os.path.join(d, 'qemu-d2_0.log')
            with open(log, 'w') as f:
                f.write(LOG)
            rc, out, err = run_cli('parse', log, '--out-dir', d)
            self.assertEqual(rc, 0, out + err)
            path = os.path.join(d, 'opcounts-d2_0.json')
            self.assertTrue(os.path.exists(path), os.listdir(d))
            with open(path) as f:
                doc = json.load(f)
            self.assertEqual(sorted(doc), sorted(['scenario', 'shaper', 'axes', 'other_total']))
            self.assertEqual(doc['scenario'], 'd2_0')
            self.assertIs(doc['shaper'], False)
            self.assertEqual(doc['other_total'], 77)
            self.assertEqual(sorted(doc['axes']), ['E', 'X'])
            self.assertEqual(doc['axes']['X'], COUNTS)
            # the table: one scenario line, one line per axis with the SPEC 5.9 assumption next to per_step
            lines = out.splitlines()
            self.assertEqual(lines[0], 'opcounts d2_0 shaper=no other=77 [ok]')
            x = [ln for ln in lines if ' axis=X ' in ln][0]
            self.assertIn('per_step=0.00 (SPEC 5.9 assumes about 30) [ok]', x)
            e = [ln for ln in lines if ' axis=E ' in ln][0]
            self.assertIn('per_step=2.00 (SPEC 5.9 assumes about 155 with pressure advance) [ok]', e)
            self.assertNotIn('FAIL', out)

    def test_missing_ops_lines_fail_and_remove_the_old_file(self):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, 'opcounts-d2_0.json')
            with open(path, 'w') as f:
                f.write('{"stale": true}\n')
            log = os.path.join(d, 'qemu-d2_0.log')
            with open(log, 'w') as f:
                f.write('ESP-ROM:esp32s3-20210327\r\nrst:0x1 (POWERON)\r\n')
            rc, out, err = run_cli('parse', log, '--out-dir', d)
            self.assertEqual(rc, 1, out + err)
            self.assertIn('opcounts d2_0 [FAIL: no ops line in qemu-d2_0.log]', out)
            self.assertFalse(os.path.exists(path), 'a stale count survived a log without ops lines')

    def test_incomplete_or_repeated_lines_fail(self):
        cases = {
            'no note': LOG.replace('ops-note scenario=d2_0 shaper=no\r\n', ''),
            'no other': LOG.replace('ops-other scenario=d2_0 total=77\r\n', ''),
            'bad total': LOG.replace('total=29', 'total=28'),
            'axis twice': LOG.replace(LINE + '\r\n', LINE + '\r\n' + LINE + '\r\n'),
            'no axis line': '\r\n'.join(ln for ln in LOG.split('\r\n') if not ln.startswith('ops scenario=')),
        }
        for what, text in cases.items():
            with tempfile.TemporaryDirectory() as d:
                log = os.path.join(d, 'qemu-d2_0.log')
                with open(log, 'w') as f:
                    f.write(text)
                rc, out, err = run_cli('parse', log, '--out-dir', d)
                self.assertEqual(rc, 1, '%s: %s%s' % (what, out, err))
                self.assertIn('[FAIL', out, what)
                self.assertFalse(os.path.exists(os.path.join(d, 'opcounts-d2_0.json')), what)

    def test_estimate(self):
        counts = dict.fromkeys(ops_report.FIELDS, 0)
        counts.update(steps=1000, adddf3=10000, total=10000)
        doc = {'scenario': 't', 'shaper': False, 'axes': {'X': counts}, 'other_total': 0}
        (row,) = ops_report.estimate_rows(doc, 150)
        self.assertEqual(row['cycles_per_step'], 600)                  # 10 adds per step at 60 cycles
        self.assertEqual(row['steps_per_s_core'], 400000)              # 240e6 / 600
        self.assertEqual(row['steps_per_s'], 48000)                    # 150 mm/s * 320 steps/mm
        self.assertEqual(row['load_1core'], Fraction('0.12'))
        self.assertEqual(row['load_2core'], Fraction('0.06'))
        self.assertEqual(round(row['diag_steps_per_s']), 33941)
        # the other classes: mul 100, div 170, cmp and conv 60
        c2 = dict.fromkeys(ops_report.FIELDS, 0)
        c2.update(steps=10, adddf3=1, subdf3=1, muldf3=1, divdf3=1, cmp=1, conv=1, total=6)
        (row2,) = ops_report.estimate_rows({'scenario': 't', 'axes': {'Y': c2}}, 150)
        self.assertEqual(row2['cycles_per_step'], Fraction(60 + 60 + 100 + 170 + 60 + 60, 10))
        # Z: cycles per step and the core's capacity, no load (a speed along Z is not a print speed)
        (rowz,) = ops_report.estimate_rows({'scenario': 't', 'axes': {'Z': c2}}, 150)
        self.assertIsNone(rowz['load_1core'])
        self.assertIsNone(rowz['steps_per_s'])
        self.assertEqual(rowz['cycles_per_step'], row2['cycles_per_step'])

    def test_estimate_cli(self):
        counts = dict.fromkeys(ops_report.FIELDS, 0)
        counts.update(steps=1000, adddf3=10000, total=10000)
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, 'opcounts-t.json')
            with open(path, 'w') as f:
                json.dump({'scenario': 't', 'shaper': False, 'axes': {'X': counts}, 'other_total': 0}, f)
            rc, out, err = run_cli('estimate', path, '--speed', '150')
            self.assertEqual(rc, 0, out + err)
            self.assertIn('ESTIMATE', out.splitlines()[0])
            line = [ln for ln in out.splitlines() if ln.startswith('estimate t axis=X')][0]
            for want in ('cycles_per_step=600.00', 'steps_per_s_core=400000', 'demand_steps_per_s=48000', 'diag_steps_per_s=33941',
                         'load_1core=0.12', 'load_2core=0.06'):
                self.assertIn(want, line)
            # an empty axis (no steps) is n/a, not a division by zero
            counts['steps'] = 0
            with open(path, 'w') as f:
                json.dump({'scenario': 't', 'shaper': False, 'axes': {'X': counts}, 'other_total': 0}, f)
            rc, out, err = run_cli('estimate', path, '--speed', '150')
            self.assertEqual(rc, 0, out + err)
            self.assertIn('cycles_per_step=n/a', out)

    def test_usage(self):
        rc, out, err = run_cli()
        self.assertEqual(rc, 2)
        rc, out, err = run_cli('parse', '--out-dir', '/tmp')
        self.assertEqual(rc, 2)


if __name__ == '__main__':
    unittest.main(verbosity=1)
