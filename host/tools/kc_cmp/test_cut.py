# SPDX-License-Identifier: GPL-3.0-only
# Self-test of `kc_cmp.py compare --cut config` and of the channels cfg and obj (contract 5.4 and 5.5, amendment 7). Invented streams only.
# Stdlib only; runs natively:
#   JP --name s2-p3-base-t05-cmp --no-back -- python3 -I -m unittest discover -s host/tools/kc_cmp -p 'test_*.py'
import contextlib
import io
import json
import os
import shutil
import tempfile
import unittest

import kc_chan
import kc_cmp
from test_cmp_cli import DICT, alloc, base_m, finalize

NEVER = '0x1.1c37937e08000p+53'


def e_rows(wake='0x0.0p+0'):
    """Three rows up to the marker, then one row after it (its `wake` is what the cut ignores)."""
    return [{'i': 0, 'ev': 'timer', 'op': 'register', 'owner': 'ReactorCallback.invoke', 'wake': {'f': '0x0.0p+0'}},
            {'i': 1, 'ev': 'event_handler', 'event': 'klippy:connect', 'owner': 'MCU._connect'},
            {'i': 2, 'ev': 'config_end', 'k': 1},
            {'i': 3, 'ev': 'timer', 'op': 'register', 'owner': 'IdleTimeout.timeout_handler', 'wake': {'f': wake}}]


K_ROWS = [{'i': 0, 'g': -1, 'text': '// Klipper state: Ready'}, {'i': 1, 'g': 0, 'text': 'ok'}]
CFG_ROWS = [{'i': 0, 'sec': 'mcu', 'opt': 'serial', 'ty': 'str', 'val': '/dev/example', 'acc': 0, 'file': True},
            {'i': 1, 'sec': 'mcu', 'opt': 'baud', 'ty': 'int', 'val': 250000, 'acc': 1, 'file': False}]
OBJ_ROWS = [{'i': 0, 'name': 'gcode', 'cls': 'GCodeDispatch'}, {'i': 1, 'name': 'mcu', 'cls': 'MCU'}]
RPI = [alloc(0), finalize(3912464276)]


class Case(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix='kc_cut-')
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.dict = os.path.join(self.tmp, 'test.dict')
        with open(self.dict, 'w') as f:
            json.dump(DICT, f)
        self.err = ''

    def write_dir(self, name, m=None, m2=None, e=None, k=None, cfg=None, obj=None):
        d = os.path.join(self.tmp, name)
        os.makedirs(d, exist_ok=True)
        if m is not None:
            kc_chan.write_channel(os.path.join(d, 'm.jsonl'), m)
        if m2 is not None:
            kc_chan.write_channel(os.path.join(d, 'm2.jsonl'), m2)
        if m is not None:
            kc_chan.normalise_dir(d, self.dict)
        for fname, rows in (('e.jsonl', e), ('k.jsonl', k), ('settings.jsonl', cfg), ('objects.jsonl', obj)):
            if rows is not None:
                with open(os.path.join(d, fname), 'w') as f:
                    for r in rows:
                        f.write((r if isinstance(r, str) else json.dumps(r, separators=(',', ':'))) + '\n')
        return d

    def run_cli(self, args):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            rc = kc_cmp.main(args)
        self.err = err.getvalue()
        return rc, out.getvalue()

    def cmp(self, ref, got, channels, *extra):
        return self.run_cli(['compare', '--ref', ref, '--got', got, '--channels', channels] + list(extra))

    # ---- channel e -------------------------------------------------------------------------------------------------------------

    def test_cut_e_rows_after_config_end_are_not_compared(self):
        ref = self.write_dir('ref', e=e_rows())
        got = self.write_dir('got', e=e_rows(NEVER))
        rc, out = self.cmp(ref, got, 'e', '--cut', 'config')
        self.assertEqual(rc, 0, out)
        self.assertIn('kc_cmp e cut 3/3 [ok]', out.splitlines())
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: PASS channels=e cut=config')
        rc, out = self.cmp(ref, got, 'e')
        self.assertEqual(rc, 1, out)
        self.assertIn('[FAIL: E events]', out)

    def test_cut_e_row_before_config_end_fails(self):
        changed = e_rows()
        changed[0]['owner'] = 'ReactorCallback.other'
        ref = self.write_dir('ref', e=e_rows())
        got = self.write_dir('got', e=changed)
        rc, out = self.cmp(ref, got, 'e', '--cut', 'config')
        self.assertEqual(rc, 1, out)
        self.assertIn('[FAIL: E events]', out)
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: FAIL (1 failing rules)')

    def test_cut_e_row_count_before_config_end_fails(self):
        shorter = [e_rows()[1], e_rows()[2]]
        ref = self.write_dir('ref', e=e_rows())
        got = self.write_dir('got', e=shorter)
        rc, out = self.cmp(ref, got, 'e', '--cut', 'config')
        self.assertEqual(rc, 1, out)
        self.assertIn('[FAIL: E events]', out)

    def test_cut_e_without_config_end_is_malformed(self):
        good = self.write_dir('good', e=e_rows())
        bad = self.write_dir('bad', e=e_rows()[:2] + e_rows()[3:])
        rc, out = self.cmp(good, bad, 'e', '--cut', 'config')
        self.assertEqual(rc, 4)
        self.assertIn('malformed input: got e.jsonl has no config_end row', self.err)
        self.assertEqual(out, '')
        rc, out = self.cmp(bad, good, 'e', '--cut', 'config')
        self.assertEqual(rc, 4)
        self.assertIn('malformed input: ref e.jsonl has no config_end row', self.err)

    def test_cut_e_absent_on_both_sides_is_malformed(self):
        a, b = self.write_dir('a', m=base_m()), self.write_dir('b', m=base_m())
        rc, out = self.cmp(a, b, 'e', '--cut', 'config')
        self.assertEqual(rc, 4)
        self.assertIn('malformed input: ref e.jsonl has no config_end row', self.err)

    # ---- channel k -------------------------------------------------------------------------------------------------------------

    def test_cut_k_takes_the_first_k_lines(self):
        ref = self.write_dir('ref', e=e_rows(), k=K_ROWS)
        got = self.write_dir('got', e=e_rows(), k=K_ROWS[:1])
        rc, out = self.cmp(ref, got, 'e,k', '--cut', 'config')
        self.assertEqual(rc, 0, out)
        self.assertIn('kc_cmp k cut 1/1 [ok]', out.splitlines())
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: PASS channels=e,k cut=config')
        rc, out = self.cmp(ref, got, 'k')
        self.assertEqual(rc, 1, out)
        self.assertIn('[FAIL: K text]', out)

    def test_cut_k_row_inside_the_cut_fails(self):
        changed = [dict(K_ROWS[0], text='// Klipper state: Shutdown')] + K_ROWS[1:]
        ref = self.write_dir('ref', e=e_rows(), k=K_ROWS)
        got = self.write_dir('got', e=e_rows(), k=changed)
        rc, out = self.cmp(ref, got, 'e,k', '--cut', 'config')
        self.assertEqual(rc, 1, out)
        self.assertIn('[FAIL: K text]', out)

    def test_cut_k_shorter_than_config_end_says_is_malformed(self):
        ref = self.write_dir('ref', e=e_rows(), k=K_ROWS)
        got = self.write_dir('got', e=e_rows(), k=[])
        rc, out = self.cmp(ref, got, 'e,k', '--cut', 'config')
        self.assertEqual(rc, 4, out)
        self.assertIn('malformed input: got k.jsonl has 0 lines, config_end says 1', self.err)

    # ---- usage -----------------------------------------------------------------------------------------------------------------

    def test_cut_does_not_apply_to_s_and_t(self):
        ref = self.write_dir('ref', e=e_rows())
        got = self.write_dir('got', e=e_rows())
        for ch in ('s', 't', 'e,s', 't,m'):
            rc, out = self.cmp(ref, got, ch, '--cut', 'config')
            self.assertEqual(rc, 2, ch)
            self.assertIn('kc_cmp: --cut config does not apply to channel s or t', self.err)
            self.assertEqual(out, '')

    def test_cut_k_needs_channel_e(self):
        ref = self.write_dir('ref', e=e_rows(), k=K_ROWS)
        got = self.write_dir('got', e=e_rows(), k=K_ROWS)
        rc, out = self.cmp(ref, got, 'k', '--cut', 'config')
        self.assertEqual(rc, 2, out)
        self.assertIn('--cut config needs channel e when k is compared', self.err)

    def test_cut_selects_class_c_only(self):
        ref = self.write_dir('ref', m=base_m())
        got = self.write_dir('got', m=base_m())
        rc, out = self.cmp(ref, got, 'm', '--classes', 'S', '--cut', 'config')
        self.assertEqual(rc, 2, out)
        self.assertIn('--cut config selects class C only', self.err)
        rc, out = self.cmp(ref, got, 'm', '--classes', 'C,S', '--cut', 'config')
        self.assertEqual(rc, 2, out)
        rc, out = self.cmp(ref, got, 'm', '--classes', 'C', '--cut', 'config')
        self.assertEqual(rc, 0, out)
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: PASS channels=m classes=C cut=config')

    def test_cut_unknown_value_is_a_usage_error(self):
        ref = self.write_dir('ref', m=base_m())
        self.assertEqual(self.cmp(ref, ref, 'm', '--cut', 'ready')[0], 2)

    # ---- channels m and m2 -----------------------------------------------------------------------------------------------------

    def test_cut_m_compares_class_c_only(self):
        def other_s(r):
            r[3]['bytes'] = '0199'                                    # a difference in class S only
        recs = base_m()
        other_s(recs)
        ref = self.write_dir('ref', m=base_m())
        got = self.write_dir('got', m=recs)
        rc, out = self.cmp(ref, got, 'm')
        self.assertEqual(rc, 1, out)                                  # without the cut the S class is compared
        rc, out = self.cmp(ref, got, 'm', '--cut', 'config')
        self.assertEqual(rc, 0, out)
        self.assertTrue(any(ln.startswith('kc_cmp m C ') for ln in out.splitlines()), out)
        self.assertNotIn('kc_cmp m S', out)
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: PASS channels=m classes=C cut=config')

    def test_cut_m_class_c_difference_fails(self):
        recs = base_m()
        recs[1]['bytes'] = '0a0903'
        ref = self.write_dir('ref', m=base_m())
        got = self.write_dir('got', m=recs)
        rc, out = self.cmp(ref, got, 'm', '--cut', 'config')
        self.assertEqual(rc, 1, out)
        self.assertIn('[FAIL: P1 payload]', out)

    # ---- channels cfg and obj --------------------------------------------------------------------------------------------------

    def test_cut_cfg_and_obj_are_compared_whole(self):
        ref = self.write_dir('ref', cfg=CFG_ROWS, obj=OBJ_ROWS)
        same = self.write_dir('same', cfg=CFG_ROWS, obj=OBJ_ROWS)
        rc, out = self.cmp(ref, same, 'cfg,obj', '--cut', 'config')
        self.assertEqual(rc, 0, out)
        self.assertIn('kc_cmp cfg     2/2 [ok]', out.splitlines())
        self.assertIn('kc_cmp obj     2/2 [ok]', out.splitlines())
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: PASS channels=cfg,obj cut=config')
        changed_cfg = self.write_dir('ccfg', cfg=[CFG_ROWS[0], dict(CFG_ROWS[1], val=250001)], obj=OBJ_ROWS)
        rc, out = self.cmp(ref, changed_cfg, 'cfg,obj', '--cut', 'config')
        self.assertEqual(rc, 1, out)
        self.assertIn('[FAIL: CFG settings]', out)
        self.assertNotIn('[FAIL: OBJ objects]', out)
        changed_obj = self.write_dir('cobj', cfg=CFG_ROWS, obj=[OBJ_ROWS[0], dict(OBJ_ROWS[1], cls='MCUX')])
        rc, out = self.cmp(ref, changed_obj, 'cfg,obj', '--cut', 'config')
        self.assertEqual(rc, 1, out)
        self.assertIn('[FAIL: OBJ objects]', out)
        self.assertNotIn('[FAIL: CFG settings]', out)
        rc, out = self.cmp(ref, changed_obj, 'obj')                   # the two channels need no cut
        self.assertEqual(rc, 1, out)
        self.assertIn('[FAIL: OBJ objects]', out)

    def test_cut_cfg_row_count_differs(self):
        ref = self.write_dir('ref', cfg=CFG_ROWS)
        got = self.write_dir('got', cfg=CFG_ROWS[:1])
        rc, out = self.cmp(ref, got, 'cfg')
        self.assertEqual(rc, 1, out)
        self.assertIn('got `<none>` [FAIL: CFG settings]', out)

    # ---- the whole G4 channel list ---------------------------------------------------------------------------------------------

    def all_channels(self, name, m2):
        return self.write_dir(name, m=base_m(), m2=RPI if m2 else None, e=e_rows(), k=K_ROWS, cfg=CFG_ROWS, obj=OBJ_ROWS)

    def test_cut_all_g4_channels_on_two_mcus(self):
        ref, got = self.all_channels('ref', True), self.all_channels('got', True)
        rc, out = self.cmp(ref, got, 'm,m2,e,k,cfg,obj', '--cut', 'config')
        self.assertEqual(rc, 0, out)
        self.assertIn('kc_cmp m2 C   2/2 [ok]', out.splitlines())
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: PASS channels=m,m2,e,k,cfg,obj classes=C cut=config')

    def test_cut_all_g4_channels_on_one_mcu(self):
        ref, got = self.all_channels('ref', False), self.all_channels('got', False)
        rc, out = self.cmp(ref, got, 'm,m2,e,k,cfg,obj', '--cut', 'config')
        self.assertEqual(rc, 0, out)
        self.assertIn('kc_cmp m2 absent on both [ok]', out.splitlines())
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: PASS channels=m,e,k,cfg,obj classes=C cut=config')

    def test_cut_a_reference_that_stopped_before_ready_is_a_failure_not_a_crash(self):
        """A run that ends in error_exit after check_unused but before the marker leaves settings.jsonl without objects.jsonl and without a
        config_end row (hooks.py commit_channels). A scenario that must reach ready fails the G4 compare with exit 4 instead of passing."""
        no_marker = [e_rows()[0], e_rows()[1]]
        ref = self.write_dir('ref', m=base_m(), e=no_marker, k=K_ROWS, cfg=CFG_ROWS)
        got = self.all_channels('got', False)
        rc, out = self.cmp(ref, got, 'm,m2,e,k,cfg,obj', '--cut', 'config')
        self.assertEqual(rc, 4, out)
        self.assertIn('exists on the got side only', self.err)                              # the full got side has the objects file
        both = self.write_dir('both', m=base_m(), e=no_marker, k=K_ROWS, cfg=CFG_ROWS)
        rc, out = self.cmp(ref, both, 'm,m2,e,k,cfg,obj', '--cut', 'config')                # the same stump on both sides is no pass either
        self.assertEqual(rc, 4, out)
        self.assertIn('malformed input: ref e.jsonl has no config_end row', self.err)
        rc, out = self.cmp(ref, got, 'obj')                                                  # objects.jsonl on one side only: malformed
        self.assertEqual(rc, 4, out)
        self.assertIn('exists on the got side only', self.err)


if __name__ == '__main__':
    unittest.main()
