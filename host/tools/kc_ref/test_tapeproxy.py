# SPDX-License-Identifier: GPL-3.0-only
# Self-test of tapeproxy.py against Klipper's real chelper library. Runs inside the noble sandbox (it imports Klipper's chelper):
#   KN --name s2-p0-tp -- 'python -m unittest discover -s host/tools/kc_ref -p "test_tapeproxy.py"'
import json
import os
import shutil
import sys
import tempfile
import unittest

KLIPPY = os.path.join(os.environ.get('KC_INPUTS', '/shared/home/hpc/ratos-esp/kc/inputs'), 'klipper', 'klippy')
sys.path.insert(0, KLIPPY)
import chelper  # noqa: E402

import tapeproxy  # noqa: E402
from tapeproxy import HandleTable, HarnessError, LibProxy, TapeWriter  # noqa: E402

RAW_GET_FFI = chelper.get_ffi
HEX0 = '0x0.0p+0'
DICT_SHA = 'ab' * 32


class ProxyCase(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.path = os.path.join(self.dir, 'x.tape.jsonl')
        self.writer = TapeWriter(self.path, 'unit', DICT_SHA)
        self.ffi, raw = RAW_GET_FFI()
        self.lib = LibProxy(self.ffi, raw, self.writer, lambda: 0.0)

    def tearDown(self):
        self.writer.close()
        shutil.rmtree(self.dir, ignore_errors=True)

    def lines(self):
        self.writer.flush()
        with open(self.path, 'rb') as f:
            return f.read().decode('ascii').split('\n')[:-1]

    def rows(self):
        return self.lines()[1:]

    def test_funcs_table(self):
        n = tapeproxy.FUNCS
        self.assertEqual((len(n), n[0], n[5], n[32], n[48]), (49, 'serialqueue_alloc', 'serialqueue_send', 'trapq_append', 'trdispatch_stop'))
        self.assertEqual(len(set(n)), 49)
        _, raw = RAW_GET_FFI()
        for name in n:
            self.assertTrue(callable(getattr(raw, name)), name)

    def test_header_exact(self):
        self.assertEqual(self.lines()[0], '{"tape":1,"klipper":"2817b348e23c779b68ae5f27f2b9b9af8cfcf0da","scenario":"unit","python":"3.12.3",'
                         '"dict_sha256":"%s"}' % DICT_SHA)

    def test_alloc_row_exact(self):
        self.lib.trapq_alloc()
        self.assertEqual(self.rows()[0], '{"n":0,"t":"0x0.0p+0","fn":"trapq_alloc","a":[],"r":"trapq:0"}')

    def test_double_args_use_declared_type(self):
        tq = self.lib.trapq_alloc()
        self.lib.trapq_append(tq, 0.25, 0.1, 0.0, 0.1, 1.0, 2.0, 3.0, 1.0, 0.0, 0.0, 0.0, 5.0, 50.0)
        row = json.loads(self.rows()[1])
        self.assertEqual((row['a'][0], row['a'][1], len(row['a'])), ('trapq:0', '0x1.0000000000000p-2', 14))
        self.assertNotIn('r', row)
        self.lib.trapq_set_position(tq, 1, 0, 0, 0)
        self.assertEqual(json.loads(self.rows()[2])['a'][1], '0x1.0000000000000p+0')  # int to double param

    def test_char_arg_is_ord(self):
        self.lib.cartesian_stepper_alloc(b'x')
        self.assertEqual(json.loads(self.rows()[-1])['a'], [120])

    def test_handles_numbered_per_struct(self):
        self.lib.trapq_alloc()
        self.lib.trapq_alloc()
        self.lib.stepcompress_alloc(5)
        self.assertEqual([json.loads(r)['r'] for r in self.rows()], ['trapq:0', 'trapq:1', 'stepcompress:0'])

    def test_free_not_logged(self):
        tq = self.lib.trapq_alloc()
        n = len(self.rows())
        self.lib.trapq_free(tq)
        self.assertEqual(len(self.rows()), n)

    def test_u32_list_arg(self):
        sc = self.lib.stepcompress_alloc(5)
        self.lib.stepcompress_queue_msg(sc, [1, 2, 3], 3)
        self.assertEqual(json.loads(self.rows()[-1])['a'], ['stepcompress:0', [1, 2, 3], 3])

    def test_address_reuse_is_a_harness_error(self):
        t = HandleTable()
        t.new('trapq', 0x10)
        self.assertRaises(HarnessError, t.new, 'trapq', 0x10)

    def test_null_handle_is_json_null(self):
        sk = self.lib.cartesian_stepper_alloc(b'x')
        self.lib.itersolve_set_trapq(sk, self.ffi.NULL)
        self.assertEqual(json.loads(self.rows()[-1])['a'], ['stepper_kinematics:0', None])

    def test_suspended_writes_no_row(self):
        tq = self.lib.trapq_alloc()
        buf = self.ffi.new('struct pull_move[]', 1)
        n = len(self.rows())
        with self.writer.suspended():
            self.lib.trapq_extract_old(tq, buf, 1, 0.0, 1.0)
        self.assertEqual(len(self.rows()), n)

    def test_output_buffer_is_capacity(self):
        tq = self.lib.trapq_alloc()
        buf = self.ffi.new('struct pull_move[]', 4)
        self.assertEqual(self.lib.trapq_extract_old(tq, buf, 4, 0.0, 1.0), 0)
        row = json.loads(self.rows()[-1])
        self.assertEqual((row['fn'], row['a'], row['r']), ('trapq_extract_old', ['trapq:0', {'buf': 4}, 4, HEX0, '0x1.0000000000000p+0'], 0))

    def test_function_outside_funcs_is_logged_by_name(self):
        self.lib.corexy_stepper_alloc(b'+')
        row = json.loads(self.rows()[-1])
        self.assertEqual((row['fn'], row['a'], row['r']), ('corexy_stepper_alloc', [43], 'stepper_kinematics:0'))

    def test_install_replaces_get_ffi_and_wraps_once(self):
        orig = chelper.get_ffi
        try:
            tapeproxy.install(chelper, self.writer, lambda: 0.0)
            ffi, lib = chelper.get_ffi()
            ffi2, lib2 = chelper.get_ffi()
            self.assertIs(lib, lib2)
            self.assertIsInstance(lib, LibProxy)
            lib.trapq_alloc()
            self.assertEqual(len(self.rows()), 1)
        finally:
            chelper.get_ffi = orig


if __name__ == '__main__':
    unittest.main()
