# SPDX-License-Identifier: GPL-3.0-only
# Self-test of kc_cmp.py compare/self/normalise and rules.py (contract 5.2, amendments 5, 49, 62). Stdlib only; runs natively:
#   JP --name s2-p0-cmp -- python3 -I -m unittest discover -s host/tools/kc_cmp -p 'test_*.py'
import contextlib
import hashlib
import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

import kc_chan
import kc_cmp
import manifest as manifest_mod
import rules

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..', '..'))

# an invented dictionary (the formats are those of the real one)
DICT = {'commands': {
    'allocate_oids count=%c': 8,
    'finalize_config crc=%u': 9,
    'config_stepper oid=%c step_pin=%c': 10,
    'queue_step oid=%c interval=%u count=%hu add=%hi': 1,
    'trsync_start oid=%c report_clock=%u report_ticks=%u expire_reason=%c': 2,
    'queue_digital_out oid=%c clock=%u on_ticks=%u': 3,
}}


def rec(name, args, phase='R', q=0, py=True, bytes_='00', **kw):
    r = {'i': 0, 'q': q, 'phase': phase, 'py': py, 'name': name, 'bytes': bytes_, 'args': [list(p) for p in args],
         'min_clock': 0, 'req_clock': 0, 'notify_id': 0}
    r.update(kw)
    return r


def alloc(n=29):
    return rec('allocate_oids', [('count', n)], 'C', q=0, bytes_='05%02x' % n)


def finalize(crc=942140474):
    return rec('finalize_config', [('crc', crc)], 'C', q=0, bytes_='09%08x' % crc)


def cfg_stepper(oid=8):
    return rec('config_stepper', [('oid', oid), ('step_pin', 3)], 'C', q=0, bytes_='0a%02x03' % oid)


def step(n=1, interval=None):
    return rec('queue_step', [('oid', 8), ('interval', 100 * n if interval is None else interval), ('count', 4), ('add', 0)], q=None,
               py=False, min_clock=None, req_clock=None, notify_id=None, bytes_='01%02x' % n)


def trsync(oid=7, q=2, report_clock=100, **kw):
    kw.setdefault('min_clock', 10)
    kw.setdefault('req_clock', 20)
    return rec('trsync_start', [('oid', oid), ('report_clock', report_clock), ('report_ticks', 5), ('expire_reason', 1)], q=q,
               bytes_='02%02x' % oid, **kw)


def digital(oid, q=4, on_ticks=0):
    return rec('queue_digital_out', [('oid', oid), ('clock', 7), ('on_ticks', on_ticks)], q=q, bytes_='03%02x' % oid)


def base_m():
    """C 2, S 2, T7 1."""
    return [alloc(), cfg_stepper(), step(1), step(2), trsync(7)]


class Case(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix='kc_cmp-')
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.dict = os.path.join(self.tmp, 'test.dict')
        with open(self.dict, 'w') as f:
            json.dump(DICT, f)
        self.err = ''

    def write_dir(self, name, m=None, m2=None, t=None, e=None, k=None, s=None, meta=None):
        d = os.path.join(self.tmp, name)
        os.makedirs(d, exist_ok=True)
        if m is not None:
            kc_chan.write_channel(os.path.join(d, 'm.jsonl'), m)
        if m2 is not None:
            kc_chan.write_channel(os.path.join(d, 'm2.jsonl'), m2)
        if m is not None:
            kc_chan.normalise_dir(d, self.dict)
        for fname, rows in (('t.tape.jsonl', t), ('e.jsonl', e), ('k.jsonl', k), ('s.jsonl', s)):
            if rows is not None:
                with open(os.path.join(d, fname), 'w') as f:
                    for r in rows:
                        f.write((r if isinstance(r, str) else json.dumps(r, separators=(',', ':'))) + '\n')
        if meta is not None:
            with open(os.path.join(d, 'meta.json'), 'w') as f:
                json.dump(meta, f)
        return d

    def run_cli(self, args):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            rc = kc_cmp.main(args)
        self.err = err.getvalue()
        return rc, out.getvalue()

    def cmp(self, ref, got, *extra):
        args = ['compare', '--ref', ref, '--got', got]
        if '--channels' not in extra:
            args += ['--channels', 'm,t']
        return self.run_cli(args + list(extra))

    def pair(self, mutate=None, ref_m=None, **kw):
        """ref = base_m (or ref_m) with the tape rows, got = the same with `mutate(list)` applied."""
        t = ['{"tape":1}', '{"n":0,"ev":"READY"}', '{"n":1,"ev":"GLINE","i":0}']
        ref = self.write_dir('ref', m=ref_m if ref_m is not None else base_m(), t=t, **kw)
        recs = ref_m if ref_m is not None else base_m()
        if mutate:
            mutate(recs)
        got = self.write_dir('got', m=recs, t=t, **kw)
        return ref, got

    # ---- the pass rules --------------------------------------------------------------------------------------------------------

    def test_identical_dirs_pass(self):
        ref, got = self.pair()
        rc, out = self.cmp(ref, got)
        self.assertEqual(rc, 0, out)
        self.assertIn('kc_cmp m C   2/2 [ok]', out)
        self.assertIn('kc_cmp m T7  1/1 [ok]', out)
        self.assertIn('kc_cmp t     3/3 [ok]', out)
        self.assertTrue(out.splitlines()[-1].startswith('kc_cmp: PASS channels=m,t classes=C,S,T7'), out)
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: PASS channels=m,t classes=C,S,T7')

    def test_changed_arg_fails_p2(self):
        def mut(r):
            r[3]['args'][1][1] = 101                                  # S record 1: interval 100 -> 101, bytes unchanged
        rc, out = self.cmp(*self.pair(mut))
        self.assertEqual(rc, 1, out)
        self.assertIn('kc_cmp m S   FAIL at class index 1:', out)
        self.assertIn('[FAIL: P2 args]', out)
        self.assertNotIn('[FAIL: P1', out)
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: FAIL (1 failing rules)')

    def test_changed_bytes_fails_p1(self):
        def mut(r):
            r[3]['bytes'] = '0199'
        rc, out = self.cmp(*self.pair(mut))
        self.assertEqual(rc, 1, out)
        self.assertIn('kc_cmp m S   FAIL at class index 1:', out)
        self.assertIn('[FAIL: P1 payload]', out)
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: FAIL (1 failing rules)')

    def test_p1_only_ignores_args_and_clocks(self):
        def mut(r):
            r[3]['args'][1][1] = 101
            r[4]['req_clock'] = 21
            r[4]['args'][1][1] = 101
        ref, got = self.pair(mut)
        self.assertEqual(self.cmp(ref, got)[0], 1)
        rc, out = self.cmp(ref, got, '--p1-only')
        self.assertEqual(rc, 0, out)
        self.assertIn('kc_cmp m T7  1/1 [ok]', out)

    def test_p1_only_still_fails_bytes_and_counts(self):
        def flip(r):
            r[3]['bytes'] = '0199'
        self.assertEqual(self.cmp(*self.pair(flip), '--p1-only')[0], 1)
        rc, out = self.cmp(*self.pair(lambda r: r.pop(3)), '--p1-only')
        self.assertEqual(rc, 1)
        self.assertIn('[FAIL: P2 count]', out)

    def test_clock_lowest_bit_fails_p3(self):
        ref_m = base_m()
        ref_m[4]['req_clock'] = 9007199254740992
        ref = self.write_dir('ref', m=ref_m)
        got_m = base_m()
        got_m[4]['req_clock'] = 9007199254740993                      # bytes and args equal; the lowest bit of a 54-bit clock differs
        got = self.write_dir('got', m=got_m)
        rc, out = self.cmp(ref, got, '--channels', 'm')
        self.assertEqual(rc, 1, out)
        self.assertIn('[FAIL: P3 clock]', out)
        self.assertIn('req_clock=9007199254740993', out)
        self.assertIn('req_clock=9007199254740992', out)

    def test_null_clocks_are_not_compared(self):
        def mut(r):
            r[3]['min_clock'] = 5                                     # ref S record has a null clock: not compared (P3)
        rc, out = self.cmp(*self.pair(mut))
        self.assertEqual(rc, 0, out)

    def test_python_sent_clock_dropped_on_got_fails_p3(self):
        """PH3: a reference record sent by Python carries clocks; a core that drops them (null on the got side) no longer passes."""
        for field in ('min_clock', 'req_clock'):
            ref_m = base_m()
            ref_m[4]['min_clock'] = 5
            ref_m[4]['req_clock'] = 6
            ref, got = self.pair(lambda r, f=field: r[4].__setitem__(f, None), ref_m=ref_m)
            rc, out = self.cmp(ref, got)
            self.assertEqual(rc, 1, out)
            self.assertIn('kc_cmp m T7  FAIL at class index 0:', out)
            self.assertIn('[FAIL: P3 clock]', out)
            self.assertIn('%s=None' % field, out)
            self.assertEqual(out.splitlines()[-1], 'kc_cmp: FAIL (1 failing rules)')

    def test_python_sent_null_clock_in_the_reference_is_not_compared(self):
        ref_m = base_m()
        ref_m[4]['min_clock'] = None
        ref_m[4]['req_clock'] = None
        rc, out = self.cmp(*self.pair(lambda r: r[4].__setitem__('min_clock', 7), ref_m=ref_m))
        self.assertEqual(rc, 0, out)

    # ---- P2 on a Python-sent record: integer arguments modulo 2^32 (contract Changes 65) -----------------------------------------

    def test_python_sent_integer_args_compare_modulo_2_32(self):
        """The reference holds the Python int of the command text (-1), kc_run the 32-bit value decoded from the payload (4294967295)."""
        for ref_v, got_v in ((-1, 4294967295), (4294967295, -1), (4294967301, 5), (-4294967296, 0)):
            ref_m = base_m()
            ref_m[1]['args'][1][1] = ref_v
            rc, out = self.cmp(*self.pair(lambda r, v=got_v: r[1]['args'][1].__setitem__(1, v), ref_m=ref_m))
            self.assertEqual(rc, 0, '%s vs %s: %s' % (ref_v, got_v, out))
            self.assertIn('kc_cmp m C   2/2 [ok]', out)

    def test_python_sent_integer_args_differing_value_fails_p2(self):
        ref_m = base_m()
        ref_m[1]['args'][1][1] = 5
        rc, out = self.cmp(*self.pair(lambda r: r[1]['args'][1].__setitem__(1, 6), ref_m=ref_m))
        self.assertEqual(rc, 1, out)
        self.assertIn('kc_cmp m C   FAIL at class index 1:', out)
        self.assertIn('[FAIL: P2 args]', out)
        self.assertNotIn('[FAIL: P1', out)
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: FAIL (1 failing rules)')

    def test_python_sent_integer_args_reduction_leaves_p1_first(self):
        """Equal after the reduction, but the payload bytes differ: P1 still fails (it runs before P2)."""
        ref_m = base_m()
        ref_m[1]['args'][1][1] = -1

        def mut(r):
            r[1]['args'][1][1] = 4294967295
            r[1]['bytes'] = '0a08ff'
        rc, out = self.cmp(*self.pair(mut, ref_m=ref_m))
        self.assertEqual(rc, 1, out)
        self.assertIn('[FAIL: P1 payload]', out)
        self.assertNotIn('[FAIL: P2', out)

    def test_not_python_sent_integer_args_stay_exact(self):
        ref_m = base_m()
        ref_m[1]['py'] = False
        ref_m[1]['args'][1][1] = -1
        rc, out = self.cmp(*self.pair(lambda r: r[1]['args'][1].__setitem__(1, 4294967295), ref_m=ref_m))
        self.assertEqual(rc, 1, out)
        self.assertIn('kc_cmp m C   FAIL at class index 1:', out)
        self.assertIn('[FAIL: P2 args]', out)

    def test_python_sent_non_c_integer_args_stay_exact(self):
        """A py-true record of a class other than C (here T7) gets no reduction: -1 against 4294967295 fails P2 (contract Changes 65)."""
        ref_m = base_m()
        ref_m[4]['args'][1][1] = -1
        rc, out = self.cmp(*self.pair(lambda r: r[4]['args'][1].__setitem__(1, 4294967295), ref_m=ref_m))
        self.assertEqual(rc, 1, out)
        self.assertIn('kc_cmp m T7  FAIL at class index 0:', out)
        self.assertIn('[FAIL: P2 args]', out)
        self.assertNotIn('[FAIL: P1', out)

    def test_python_sent_cut_config_compare_modulo_2_32(self):
        """The G4 form: --cut config on a record that is both Python-sent and class C."""
        ref_m = base_m()
        ref_m[1]['args'][1][1] = -1
        ref = self.write_dir('ref', m=ref_m, e=['{"i":0,"ev":"config_end","k":0}'], k=[])
        got_m = base_m()
        got_m[1]['args'][1][1] = 4294967295
        got = self.write_dir('got', m=got_m, e=['{"i":0,"ev":"config_end","k":0}'], k=[])
        rc, out = self.cmp(ref, got, '--channels', 'm,e,k', '--cut', 'config')
        self.assertEqual(rc, 0, out)
        self.assertIn('kc_cmp m C   2/2 [ok]', out)

    def test_class_missing_on_one_side_fails(self):
        ref, got = self.pair(lambda r: r.pop())                       # got has no T7 record
        rc, out = self.cmp(ref, got)
        self.assertEqual(rc, 1, out)
        self.assertIn('kc_cmp m T7  FAIL at class index 0:', out)
        self.assertIn('got `<none>`', out)
        self.assertIn('[FAIL: P2 count]', out)
        ref_m = base_m()
        ref_m.pop()
        ref2, got2 = self.pair(ref_m=ref_m)
        got_m = base_m()
        got_m.append(digital(5))                                      # an extra D5 class on got
        got2 = self.write_dir('got', m=got_m, t=['{"tape":1}', '{"n":0,"ev":"READY"}', '{"n":1,"ev":"GLINE","i":0}'])
        rc, out = self.cmp(ref2, got2)
        self.assertEqual(rc, 1, out)
        self.assertIn('kc_cmp m T7  FAIL at class index 0:', out)
        self.assertIn('ref `<none>`', out)
        self.assertIn('kc_cmp m D5  FAIL at class index 0:', out)

    def test_count_difference_in_a_class(self):
        rc, out = self.cmp(*self.pair(lambda r: r.pop(3)))             # S shrinks from 2 to 1
        self.assertEqual(rc, 1)
        self.assertIn('kc_cmp m S   FAIL at class index 1:', out)
        self.assertIn('got `<none>`', out)
        self.assertIn('[FAIL: P2 count]', out)

    def test_tape_is_reported_first(self):
        def mut(r):
            r[3]['bytes'] = '0199'
        ref = self.write_dir('ref', m=base_m(), t=['{"tape":1}', '{"n":0,"ev":"READY"}'])
        recs = base_m()
        mut(recs)
        got = self.write_dir('got', m=recs, t=['{"tape":1}', '{"n":0,"ev":"DRAIN"}'])
        rc, out = self.cmp(ref, got)
        self.assertEqual(rc, 1)
        first = [ln for ln in out.splitlines() if ln.startswith('kc_cmp')][0]
        self.assertTrue(first.startswith('kc_cmp t '), first)
        self.assertIn('[FAIL: T tape]', first)
        self.assertIn('FAIL at line 1:', first)
        self.assertIn('[FAIL: P1 payload]', out)
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: FAIL (2 failing rules)')

    def test_tape_numbering_only_is_informational(self):
        ref = self.write_dir('ref', m=base_m(), t=['{"tape":1}', '{"n":0,"ev":"READY"}', '{"n":1,"ev":"DRAIN"}'])
        got = self.write_dir('got', m=base_m(), t=['{"tape":1}', '{"n":1,"ev":"READY"}', '{"n":2,"ev":"DRAIN"}'])
        rc, out = self.cmp(ref, got)
        self.assertEqual(rc, 1)
        self.assertIn('differs only by numbering [info]', out)
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: FAIL (1 failing rules)')      # the note never counts

    def test_tape_row_count_differs(self):
        ref = self.write_dir('ref', m=base_m(), t=['{"tape":1}', '{"n":0,"ev":"READY"}'])
        got = self.write_dir('got', m=base_m(), t=['{"tape":1}'])
        rc, out = self.cmp(ref, got)
        self.assertEqual(rc, 1)
        self.assertIn('FAIL at line 1: ref `{"n":0,"ev":"READY"}` got `<none>` [FAIL: T tape]', out)

    def test_p5_derived_values(self):
        ref_m = base_m() + [finalize()]
        got_m = base_m() + [finalize(5)]
        got_m[0]['args'][0][1] = 30
        got_m[0]['bytes'] = ref_m[0]['bytes']
        ref = self.write_dir('ref', m=ref_m)
        got = self.write_dir('got', m=got_m)
        rc, out = self.cmp(ref, got, '--channels', 'm')
        self.assertEqual(rc, 1, out)
        self.assertIn('[FAIL: P5 derived]', out)
        self.assertIn('allocate_oids count=29', out)
        self.assertIn('finalize_config crc=5', out)

    def test_p6_rpi_records(self):
        good = [alloc(0), finalize(3912464276)]
        ref = self.write_dir('ref', m=base_m(), m2=good)
        got = self.write_dir('got', m=base_m(), m2=good)
        rc, out = self.cmp(ref, got, '--channels', 'm,m2')
        self.assertEqual(rc, 0, out)
        self.assertIn('kc_cmp m2 C   2/2 [ok]', out)
        bad = [alloc(0), finalize(3912464276), rec('queue_step', [('oid', 1), ('interval', 1), ('count', 1), ('add', 0)])]
        got2 = self.write_dir('got2', m=base_m(), m2=bad)
        rc, out = self.cmp(ref, got2, '--channels', 'm,m2')
        self.assertEqual(rc, 1)
        self.assertIn('[FAIL: P6 rpi]', out)
        self.assertIn('got has', out)
        wrong_crc = [alloc(0), finalize(3912464277)]
        ref3 = self.write_dir('ref3', m=base_m(), m2=wrong_crc)
        got3 = self.write_dir('got3', m=base_m(), m2=wrong_crc)                  # equal sides, but not the two P6 records
        rc, out = self.cmp(ref3, got3, '--channels', 'm,m2')
        self.assertEqual(rc, 1)
        self.assertIn('[FAIL: P6 rpi]', out)
        self.assertEqual(out.count('[FAIL: P6 rpi]'), 2)                          # once per side

    def test_partition_check(self):
        m = base_m()
        m[4]['q'] = 0                                                            # T7 on the queue of class C
        ref = self.write_dir('ref', m=m)
        got = self.write_dir('got', m=[dict(r) for r in m])
        rc, out = self.cmp(ref, got, '--channels', 'm')
        self.assertEqual(rc, 1)
        self.assertIn('kc_cmp m queues FAIL: ref: queue 0 carries the classes C,T7 [FAIL: partition]', out)
        self.assertIn('got: queue 0 carries', out)
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: FAIL (2 failing rules)')
        rc, out = self.cmp(ref, got, '--channels', 'm', '--p1-only')
        self.assertEqual(rc, 0, out)                                              # --p1-only skips it, so do --classes
        rc, out = self.cmp(ref, got, '--channels', 'm', '--classes', 'S')
        self.assertEqual(rc, 0, out)
        spread = base_m()
        spread[2]['q'] = 5                                                        # class S spread over two queues
        spread[3]['q'] = 6
        s = self.write_dir('spread', m=spread)
        rc, out = self.cmp(s, s, '--channels', 'm')
        self.assertEqual(rc, 1)
        self.assertIn('class S is spread over the queues 5,6', out)

    # ---- context of a failing class --------------------------------------------------------------------------------------------

    def test_failing_class_prints_role_position_tape_and_window(self):
        t = ['{"tape":1}', '{"n":0,"t":"0x0.0p+0","ev":"GLINE","i":3}',
             json.dumps({'n': 1, 'fn': 'serialqueue_send', 'a': ['serialqueue:0', 'command_queue:0', [2, 7], 2, 10, 20, 0]}),
             '{"n":2,"ev":"GLINE","i":4}']
        ref = self.write_dir('ref', m=base_m(), t=t)
        recs = base_m()
        recs[4]['args'][1][1] = 101                                               # T7: report_clock, bytes equal
        recs[3]['args'][1][1] = 999                                               # S index 1
        got = self.write_dir('got', m=recs)
        rc, out = self.cmp(ref, got, '--channels', 'm', '--context', '4')
        self.assertEqual(rc, 1, out)
        lines = out.splitlines()
        i = next(n for n, ln in enumerate(lines) if ln.startswith('kc_cmp m S   FAIL'))
        block = [ln for ln in lines[i + 1:] if ln.startswith('  ')]
        self.assertIn('  role: oid 8 is config_stepper', block)
        self.assertIn('  position: class S index 1 (ref i=3 fo=3, got i=3 fo=3)', block)       # C holds 2 records, S index 1 is canonical i 3
        self.assertIn('  tape: n=- GLINE=-', block)                                # a C-made record has no Python send row
        self.assertTrue(any(ln.startswith('  * ') and 'interval=200' in ln for ln in block), block)     # the failing ref record is marked
        self.assertTrue(any(ln.startswith('  * ') and 'interval=999' in ln for ln in block), block)
        j = next(n for n, ln in enumerate(lines) if ln.startswith('kc_cmp m T7  FAIL'))
        tblock = [ln for ln in lines[j + 1:] if ln.startswith('  ')]
        self.assertIn('  role: oid 7 is not named by any config_* record', tblock)
        self.assertIn('  tape: n=1 GLINE=3', tblock)                               # the send row of bytes 0207, the GLINE row before it

    def test_context_zero_prints_no_records(self):
        rc, out = self.cmp(*self.pair(lambda r: r[3]['args'][1].__setitem__(1, 101)), '--context', '0')
        self.assertEqual(rc, 1)
        self.assertNotIn('records ', out)

    # ---- exit codes ------------------------------------------------------------------------------------------------------------

    def test_exit_codes(self):
        ref, got = self.pair()
        self.assertEqual(self.run_cli([])[0], 2)
        self.assertEqual(self.run_cli(['compare', '--ref', ref])[0], 2)
        self.assertEqual(self.run_cli(['compare', '--ref', ref, '--got', got, '--channels', 'm,x'])[0], 2)
        self.assertEqual(self.run_cli(['compare', '--ref', ref, '--got', got, '--classes', 'Q'])[0], 2)
        self.assertEqual(self.run_cli(['compare', '--ref', ref, '--got', got, '--gate', 'G13'])[0], 2)
        self.assertEqual(self.run_cli(['compare', '--ref', ref, '--got', os.path.join(self.tmp, 'nope')])[0], 2)
        self.assertEqual(self.run_cli(['neg-suite', '--bogus'])[0], 2)                         # neg-suite itself is tested in test_neg_suite.py
        self.assertEqual(self.run_cli(['compare', '--ref', ref, '--got', got, '--allow', os.path.join(self.tmp, 'nope.json')])[0], 2)
        self.assertEqual(self.run_cli(['compare', '--ref', ref, '--got', got, '--manifest', os.path.join(self.tmp, 'nope.sha256')])[0], 2)
        # unparsable JSON
        bad = self.write_dir('bad', m=base_m(), t=['{"tape":1}', 'not json'])
        rc, out = self.cmp(ref, bad)
        self.assertEqual(rc, 4)
        self.assertIn('line 2 is not JSON', self.err)
        self.assertEqual(out, '')
        with open(os.path.join(bad, 'm.jsonl'), 'w') as f:
            f.write('{broken\n')
        self.assertEqual(self.cmp(ref, bad, '--channels', 'm')[0], 4)
        # a channel file on one side only
        one = self.write_dir('one', m=base_m())
        rc, out = self.cmp(ref, one)
        self.assertEqual(rc, 4)
        self.assertIn('exists on the ref side only', self.err)
        # an unknown class in a record: of a normalised file, and of a producer file through normalise
        unk = self.write_dir('unk', m=base_m())
        with open(os.path.join(unk, 'm.jsonl')) as f:
            text = f.read().replace('"cls":"S"', '"cls":"Q9"')
        with open(os.path.join(unk, 'm.jsonl'), 'w') as f:
            f.write(text)
        rc, out = self.cmp(ref, unk, '--channels', 'm')
        self.assertEqual(rc, 4)
        self.assertIn('unknown class', self.err)
        raw = os.path.join(self.tmp, 'raw')
        os.makedirs(raw)
        kc_chan.write_channel(os.path.join(raw, 'm.jsonl'), [rec('allocate_oids', [('count', 1)], 'Z')])
        self.assertEqual(self.run_cli(['normalise', '--dir', raw, '--dict', self.dict])[0], 4)

    def test_stale_reference_exits_3(self):
        ref, got = self.pair()
        ref_x = os.path.join(self.tmp, 'x')
        shutil.copytree(ref, ref_x)
        good = manifest_mod.mjsonl_hash(os.path.join(ref_x, 'm.jsonl'))
        man = os.path.join(self.tmp, 'refs.sha256')
        with open(man, 'w') as f:
            f.write('# python 3.12.3\n%s  ref/x/m.jsonl\n%s  scenarios/w/other.json\n' % ('0' * 64, '1' * 64))
        rc, out = self.cmp(ref_x, got, '--manifest', man)
        self.assertEqual(rc, 3, out)
        self.assertIn('STALE ref/x/m.jsonl', out)
        self.assertNotIn('scenarios/w/other.json', out)                                    # not an entry of this reference
        self.assertNotIn('kc_cmp m', out)                                                  # a stale reference is never compared
        with open(man, 'w') as f:
            f.write('# python 3.12.3\n%s  ref/x/m.jsonl\n' % good)
        rc, out = self.cmp(ref_x, got, '--manifest', man)
        self.assertEqual(rc, 0, out)
        os.remove(os.path.join(ref_x, 'meta.json'))
        # an entry of a file the directory does not hold (meta.json is optional; k.jsonl is a channel nobody reads here) is not a failure
        with open(man, 'w') as f:
            f.write('# python 3.12.3\n%s  ref/x/k.jsonl\n%s  ref/x/m.jsonl\n%s  ref/x/meta.json\n' % ('1' * 64, good, '2' * 64))
        rc, out = self.cmp(ref_x, got, '--manifest', man)
        self.assertEqual(rc, 0, out)
        rc, out = self.cmp(ref_x, got, '--manifest', man, '--channels', 'm,t,k')            # but a channel being compared must be there
        self.assertEqual(rc, 3)
        self.assertEqual(out.splitlines(), ['MISSING ref/x/k.jsonl'])
        with open(man, 'w') as f:
            f.write('# python 3.12.3\n%s  ref/x/m.jsonl\n' % good)
        os.remove(os.path.join(ref_x, 'm.jsonl'))
        rc, out = self.cmp(ref_x, got, '--manifest', man)
        self.assertEqual(rc, 3)
        self.assertIn('MISSING ref/x/m.jsonl', out)

    def test_default_manifest_checks_only_committed_refs(self):
        """Without --manifest the default manifest checks a --ref under <manifest dir>/ref/ only: a scratch run dir that shares a scenario's
        name (G0 compares a real-time run against a committed serial) is never STALE; an explicit --manifest still checks any --ref."""
        ref, got = self.pair()
        mdir = os.path.join(self.tmp, 'kcdir')
        os.makedirs(os.path.join(mdir, 'ref'))
        man = os.path.join(mdir, 'refs.sha256')
        with open(man, 'w') as f:
            f.write('# python 3.12.3\n%s  ref/w1/m.jsonl\n%s  ref/w1/meta.json\n' % ('0' * 64, '1' * 64))
        old = kc_cmp.DEFAULT_MANIFEST
        kc_cmp.DEFAULT_MANIFEST = man
        self.addCleanup(setattr, kc_cmp, 'DEFAULT_MANIFEST', old)
        scratch = os.path.join(self.tmp, 'run1', 'w1')                                     # not under <manifest dir>/ref/
        shutil.copytree(ref, scratch)
        self.assertEqual(self.cmp(scratch, got)[0], 0)
        committed = os.path.join(mdir, 'ref', 'w1')                                        # a committed reference with the same name
        shutil.copytree(ref, committed)
        rc, out = self.cmp(committed, got)
        self.assertEqual(rc, 3, out)
        self.assertIn('STALE ref/w1/m.jsonl', out)
        rc, out = self.cmp(scratch, got, '--manifest', man)                                # explicit manifest: checked wherever it is
        self.assertEqual(rc, 3, out)
        self.assertIn('STALE ref/w1/m.jsonl', out)

    def test_default_manifest_checks_a_ref_reached_through_a_link(self):
        """host/test/kc/ref is a link to a cluster directory (amendment 84), so the realpath of ref/<id> is outside <manifest dir>/ref/. The
        default manifest decides "under <manifest dir>/ref/" by the path as the caller wrote it (lexically), so a stale reference reached through
        the link is STALE (exit 3) without --manifest; the same files reached by their real path are scratch, as designed (G0's own run1)."""
        ref, got = self.pair()
        good = manifest_mod.mjsonl_hash(os.path.join(ref, 'm.jsonl'))
        mdir = os.path.join(self.tmp, 'kcdir')
        real = os.path.join(self.tmp, 'elsewhere')                                         # the link target, not below the manifest directory
        os.makedirs(mdir)
        os.makedirs(real)
        shutil.copytree(ref, os.path.join(real, 'w1'))
        os.symlink(real, os.path.join(mdir, 'ref'))
        man = os.path.join(mdir, 'refs.sha256')
        old = kc_cmp.DEFAULT_MANIFEST
        kc_cmp.DEFAULT_MANIFEST = man
        self.addCleanup(setattr, kc_cmp, 'DEFAULT_MANIFEST', old)
        linked, direct = os.path.join(mdir, 'ref', 'w1'), os.path.join(real, 'w1')
        self.assertNotEqual(os.path.realpath(linked), os.path.abspath(linked))             # the premise: the link really redirects
        with open(man, 'w') as f:
            f.write('# python 3.12.3\n%s  ref/w1/m.jsonl\n' % ('0' * 64))
        rc, out = self.cmp(linked, got)                                                    # wrong hash, no --manifest, through the link
        self.assertEqual(rc, 3, out)
        self.assertIn('STALE ref/w1/m.jsonl', out)
        self.assertNotIn('kc_cmp m', out)                                                  # a stale reference is never compared
        self.assertEqual(self.cmp(direct, got)[0], 0)                                      # the real path is scratch: unchecked
        with open(man, 'w') as f:
            f.write('# python 3.12.3\n%s  ref/w1/m.jsonl\n' % good)
        rc, out = self.cmp(linked, got)                                                    # the right hash passes
        self.assertEqual(rc, 0, out)
        self.assertIn('kc_cmp m C   2/2 [ok]', out)

    def test_tape_entry_is_checked_against_the_tape_of_the_reference_directory(self):
        """`tape/<id>.tape.jsonl` of the manifest is the hash of `t.tape.jsonl` of the reference directory named <id> (the committed tapes live
        in host/test/kc/tape/, each reference holds its own copy as t.tape.jsonl); an entry of another id is not this reference's."""
        ref, got = self.pair()
        ref_x = os.path.join(self.tmp, 'x')                                                # the directory name is the id
        shutil.copytree(ref, ref_x)
        with open(os.path.join(ref_x, 't.tape.jsonl'), 'rb') as f:
            good = hashlib.sha256(f.read()).hexdigest()
        man = os.path.join(self.tmp, 'refs.sha256')
        with open(man, 'w') as f:
            f.write('# python 3.12.3\n%s  tape/x.tape.jsonl\n%s  tape/other.tape.jsonl\n' % ('0' * 64, '1' * 64))
        rc, out = self.cmp(ref_x, got, '--manifest', man)
        self.assertEqual(rc, 3, out)
        self.assertEqual(out.splitlines(), ['STALE tape/x.tape.jsonl'])                    # not tape/other.tape.jsonl, and nothing compared
        with open(man, 'w') as f:
            f.write('# python 3.12.3\n%s  tape/x.tape.jsonl\n%s  tape/other.tape.jsonl\n' % (good, '1' * 64))
        rc, out = self.cmp(ref_x, got, '--manifest', man)
        self.assertEqual(rc, 0, out)
        with open(os.path.join(ref_x, 't.tape.jsonl'), 'a') as f:                          # an edited tape is stale again
            f.write('{"n":2,"ev":"GLINE","i":1}\n')
        rc, out = self.cmp(ref_x, got, '--manifest', man)
        self.assertEqual(rc, 3, out)
        self.assertEqual(out.splitlines(), ['STALE tape/x.tape.jsonl'])
        os.remove(os.path.join(ref_x, 't.tape.jsonl'))
        rc, out = self.cmp(ref_x, got, '--manifest', man)                                  # --channels m,t wants the tape: absent is MISSING
        self.assertEqual(rc, 3, out)
        self.assertEqual(out.splitlines(), ['MISSING tape/x.tape.jsonl'])
        rc, out = self.cmp(ref_x, got, '--manifest', man, '--channels', 'm')               # and optional when the tape is not compared
        self.assertEqual(rc, 0, out)

    # ---- channels ---------------------------------------------------------------------------------------------------------------

    def test_channel_absent_on_both_sides(self):
        ref, got = self.pair()
        rc, out = self.cmp(ref, got, '--channels', 'm,m2')
        self.assertEqual(rc, 0, out)
        self.assertIn('kc_cmp m2 absent on both [ok]', out)
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: PASS channels=m classes=C,S,T7')
        with_m2 = self.write_dir('with', m=base_m(), m2=[alloc(0), finalize(3912464276)])
        rc, out = self.cmp(ref, with_m2, '--channels', 'm,m2')
        self.assertEqual(rc, 4)                                                            # m2.jsonl on one side only
        self.assertIn('exists on the got side only', self.err)
        bad = [alloc(0), finalize(1)]
        r2, g2 = self.write_dir('r2', m=base_m(), m2=bad), self.write_dir('g2', m=base_m(), m2=bad)
        rc, out = self.cmp(r2, g2, '--channels', 'm,m2')
        self.assertEqual(rc, 1)
        self.assertIn('[FAIL: P6 rpi]', out)

    def test_default_channels_are_all_eight(self):
        self.assertEqual(','.join(kc_cmp.CANON), 'm,m2,t,e,k,s,cfg,obj')
        ref, got = self.pair()
        rc, out = self.cmp(ref, got, '--channels', 'm,m2,t,e,k,s,cfg,obj')
        self.assertEqual(rc, 0, out)
        for ch in ('m2', 'e', 'k', 's', 'cfg', 'obj'):
            self.assertIn('kc_cmp %s absent on both [ok]' % ch, out)
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: PASS channels=m,t classes=C,S,T7')       # only the compared channels are listed
        rc, out = self.run_cli(['compare', '--ref', ref, '--got', got])
        self.assertEqual(rc, 0, out)
        for ch in ('m2', 'e', 'k', 's', 'cfg', 'obj'):
            self.assertIn('kc_cmp %s absent on both [ok]' % ch, out)
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: PASS channels=m,t classes=C,S,T7')

    def test_e_k_s_channels_are_exact(self):
        rows = {'e': [{'i': 0, 'ev': 'load_object', 'name': 'mcu', 'module': 'mcu', 'by': None}],
                'k': [{'i': 0, 'g': -1, 'text': 'hello'}], 's': [{'i': 0, 'cmd': 'G1', 'pt': 0}]}
        ref = self.write_dir('ref', m=base_m(), **rows)
        got = self.write_dir('got', m=base_m(), **rows)
        rc, out = self.cmp(ref, got, '--channels', 'm,e,k,s')
        self.assertEqual(rc, 0, out)
        self.assertIn('kc_cmp e     1/1 [ok]', out)
        for ch, tag in (('e', 'E events'), ('k', 'K text'), ('s', 'S status')):
            changed = dict(rows)
            changed[ch] = [dict(rows[ch][0], i=0, x=1)]
            g2 = self.write_dir('g2', m=base_m(), **changed)
            rc, out = self.cmp(ref, g2, '--channels', 'm,e,k,s')
            self.assertEqual(rc, 1)
            self.assertIn('[FAIL: %s]' % tag, out)

    def test_allow_list_on_k_and_p4(self):
        ref = self.write_dir('ref', m=base_m(), k=[{'i': 0, 'g': -1, 'text': 'hello'}, {'i': 1, 'g': 0, 'text': 'noise 12'}])
        got = self.write_dir('got', m=base_m(), k=[{'i': 0, 'g': -1, 'text': 'hello'}, {'i': 1, 'g': 0, 'text': 'noise 99'}])
        rc, out = self.cmp(ref, got, '--channels', 'k')
        self.assertEqual(rc, 1)
        self.assertIn('[FAIL: K text]', out)
        allow = os.path.join(self.tmp, 'allow.json')
        entry = {'channel': 'k', 'regex': r'noise [0-9]+', 'reason': 'wall-clock number', 'removed_by': 'G4'}
        with open(allow, 'w') as f:
            json.dump({'version': 1, 'entries': [entry]}, f)
        rc, out = self.cmp(ref, got, '--channels', 'k', '--allow', allow)
        self.assertEqual(rc, 0, out)
        self.assertIn('kc_cmp k     1/1 [ok]', out)                                       # the allowed line is left out of both sides
        rc, out = self.cmp(ref, got, '--channels', 'k', '--allow', allow, '--gate', 'G3')
        self.assertEqual(rc, 0, out)
        rc, out = self.cmp(ref, got, '--channels', 'k', '--allow', allow, '--gate', 'G4')   # the entry must be gone at G4
        self.assertEqual(rc, 1)
        self.assertIn('[FAIL: P4 allow]', out)
        with open(allow, 'w') as f:
            json.dump({'version': 1, 'entries': [dict(entry, channel='m')]}, f)
        rc, out = self.cmp(ref, ref, '--channels', 'm', '--allow', allow)                 # P4: an entry on m is a failure
        self.assertEqual(rc, 1)
        self.assertIn('[FAIL: P4 allow]', out)
        with open(allow, 'w') as f:
            f.write('{nope')
        self.assertEqual(self.cmp(ref, ref, '--channels', 'm', '--allow', allow)[0], 4)

    # ---- --diff-count and --classes ---------------------------------------------------------------------------------------------

    def test_diff_count(self):
        def flip(r):
            r[3]['bytes'] = '0199'
        rc, out = self.cmp(*self.pair(flip), '--diff-count')
        self.assertEqual(rc, 1)
        lines = out.splitlines()
        self.assertEqual(lines[-2], 'diff-lines 1')                                       # just before the verdict
        self.assertTrue(lines[-1].startswith('kc_cmp: FAIL'))
        def arg(r):
            r[3]['args'][1][1] = 101
        rc, out = self.cmp(*self.pair(arg), '--diff-count')
        self.assertEqual(rc, 1)
        self.assertIn('diff-lines 0\n', out)                                                 # payload bytes only
        def longer(r):
            r.extend([step(3), step(4), step(5)])
        rc, out = self.cmp(*self.pair(longer), '--diff-count')
        self.assertIn('diff-lines 3\n', out)
        rc, out = self.cmp(*self.pair(), '--diff-count')
        self.assertEqual(rc, 0)
        self.assertEqual(out.splitlines()[-2:], ['diff-lines 0', 'kc_cmp: PASS channels=m,t classes=C,S,T7'])

    def test_classes_filter(self):
        ref_m = base_m() + [digital(22)]
        ref = self.write_dir('ref', m=ref_m)
        got_m = base_m() + [digital(22, on_ticks=9)]                                         # differ in the D22 class only
        got = self.write_dir('got', m=got_m)
        rc, out = self.cmp(ref, got, '--channels', 'm', '--classes', 'S')
        self.assertEqual(rc, 0, out)
        self.assertIn('kc_cmp m S   2/2 [ok]', out)
        self.assertNotIn('D22', out)
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: PASS channels=m classes=S')
        rc, out = self.cmp(ref, got, '--channels', 'm', '--classes', 'D22')
        self.assertEqual(rc, 1)
        self.assertIn('kc_cmp m D22 FAIL at class index 0:', out)
        self.assertIn('[FAIL: P2 args]', out)
        rc, out = self.cmp(ref, got, '--channels', 'm')
        self.assertEqual(rc, 1)
        # the C class differs in allocate_oids count only: P5 is skipped under --classes
        c_ref = self.write_dir('cref', m=base_m())
        changed = base_m()
        changed[0]['args'][0][1] = 30
        c_got = self.write_dir('cgot', m=changed)
        rc, out = self.cmp(c_ref, c_got, '--channels', 'm', '--classes', 'S')
        self.assertEqual(rc, 0, out)
        rc, out = self.cmp(c_ref, c_got, '--channels', 'm')
        self.assertEqual(rc, 1)
        self.assertIn('[FAIL: P5 derived]', out)
        # --classes T7,T10 --p1-only on directories that hold both
        both = base_m() + [trsync(10, q=3)]
        r2, g2 = self.write_dir('r2', m=both), self.write_dir('g2', m=[dict(r) for r in both])
        rc, out = self.cmp(r2, g2, '--channels', 'm', '--classes', 'T7,T10', '--p1-only')
        self.assertEqual(rc, 0, out)
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: PASS channels=m classes=T7,T10')
        rc, out = self.cmp(r2, g2, '--channels', 'm', '--classes', 'T10,T7')                # canonical order, not the given one
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: PASS channels=m classes=T7,T10')

    def test_classes_filter_leaves_other_channels_alone(self):
        ref = self.write_dir('ref', m=base_m(), t=['{"tape":1}', '{"n":0,"ev":"READY"}'])
        got = self.write_dir('got', m=base_m(), t=['{"tape":1}', '{"n":0,"ev":"DRAIN"}'])
        rc, out = self.cmp(ref, got, '--classes', 'S')                                      # channels m,t
        self.assertEqual(rc, 1)
        self.assertIn('[FAIL: T tape]', out)

    def test_classes_absent_class_fails_p2_count(self):
        ref, got = self.pair()
        rc, out = self.cmp(ref, got, '--channels', 'm', '--classes', 'T99')
        self.assertEqual(rc, 1, out)
        self.assertIn('kc_cmp m T99 FAIL at class index 0:', out)
        self.assertIn('ref `<none>` got `<none>`', out)
        self.assertIn('[FAIL: P2 count]', out)
        rc, out = self.cmp(ref, got, '--channels', 'm', '--classes', 'S,T99')
        self.assertEqual(rc, 1)
        self.assertIn('kc_cmp m S   2/2 [ok]', out)
        self.assertIn('kc_cmp: FAIL (1 failing rules)', out)
        empty_a, empty_b = os.path.join(self.tmp, 'ea'), os.path.join(self.tmp, 'eb')
        os.makedirs(empty_a)
        os.makedirs(empty_b)
        rc, out = self.cmp(empty_a, empty_b, '--channels', 'm', '--classes', 'S')          # PH4: a missing channel m is malformed input ...
        self.assertEqual(rc, 4, out)
        self.assertIn('malformed input', self.err)
        rc, out = self.cmp(empty_a, empty_b, '--channels', 'm')
        self.assertEqual(rc, 4, out)                                                       # ... with the filter and without it

    def test_channel_m_absent_or_empty_on_both_sides_is_malformed(self):
        """PH4: a compare that names channel m must have it; the verdict line used to say PASS for two directories without m.jsonl."""
        a, b = os.path.join(self.tmp, 'na'), os.path.join(self.tmp, 'nb')
        os.makedirs(a)
        os.makedirs(b)
        for extra in ((), ('--classes', 'S')):
            rc, out = self.cmp(a, b, '--channels', 'm', *extra)
            self.assertEqual(rc, 4, extra)
            self.assertIn('malformed input: channel m is absent or empty on both sides', self.err)
            self.assertEqual(out, '')
        for d in (a, b):
            open(os.path.join(d, 'm.jsonl'), 'w').close()                                    # present, but empty on both sides
        for extra in ((), ('--classes', 'S')):
            rc, out = self.cmp(a, b, '--channels', 'm', *extra)
            self.assertEqual(rc, 4, extra)
            self.assertIn('malformed input', self.err)
        rc, out = self.cmp(a, b, '--channels', 'm,m2,t')                                      # the default pair still names m
        self.assertEqual(rc, 4)

    def test_channels_absent_on_both_sides_are_left_out_of_the_verdict(self):
        ref, got = self.pair()
        rc, out = self.cmp(ref, got, '--channels', 'm,m2,e')                                  # m2 and e are absent on both sides
        self.assertEqual(rc, 0, out)
        self.assertIn('kc_cmp m2 absent on both [ok]', out)
        self.assertIn('kc_cmp e absent on both [ok]', out)
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: PASS channels=m classes=C,S,T7')

    # ---- self -------------------------------------------------------------------------------------------------------------------

    def test_self(self):
        d = self.write_dir('d', m=base_m(), m2=[alloc(0), finalize(3912464276)], t=['{"tape":1}'])
        rc, out = self.run_cli(['self', '--ref', d])
        self.assertEqual(rc, 0, out)
        self.assertEqual(out.splitlines()[-1], 'kc_cmp: PASS channels=m,m2,t classes=C,S,T7')
        self.assertEqual(self.run_cli(['self', '--ref', os.path.join(self.tmp, 'nope')])[0], 2)
        empty = os.path.join(self.tmp, 'empty')
        os.makedirs(empty)
        self.assertEqual(self.run_cli(['self', '--ref', empty])[0], 4)
        # i must be the file index, cls the derived class, the file in canonical order
        for name, edit in (('i', lambda ls: [ls[1], ls[0]] + ls[2:]),
                           ('cls', lambda ls: [ls[0], ls[1].replace('"cls":"C"', '"cls":"D8"')] + ls[2:]),
                           ('order', lambda ls: ls[:2] + [ls[4]] + ls[2:4])):
            bad = self.write_dir('bad_' + name, m=base_m())
            p = os.path.join(bad, 'm.jsonl')
            with open(p) as f:
                ls = f.read().split('\n')[:-1]
            with open(p, 'w') as f:
                f.write('\n'.join(edit(ls)) + '\n')
            rc, out = self.run_cli(['self', '--ref', bad])
            self.assertEqual(rc, 4, name)
            self.assertIn('kc_cmp:', self.err)

    def test_normalise_subcommand(self):
        raw = os.path.join(self.tmp, 'raw')
        os.makedirs(raw)
        kc_chan.write_channel(os.path.join(raw, 'm.jsonl'), [step(1), alloc()])
        rc, out = self.run_cli(['normalise', '--dir', raw, '--dict', self.dict])
        self.assertEqual(rc, 0, out)
        self.assertEqual([r['cls'] for r in kc_chan.read_channel(os.path.join(raw, 'm.jsonl'))], ['C', 'S'])

    def test_script_runs_under_isolated_mode(self):
        d = self.write_dir('d', m=base_m())
        for cmd in ([os.path.join(HERE, 'kc_cmp.py'), 'self', '--ref', d],
                    [os.path.join(ROOT, 'host', 'tools', 'kc_ref', 'kc_scn.py'), 'list', os.path.join(ROOT, 'host', 'test', 'kc', 'scenarios')]):
            p = subprocess.run([sys.executable, '-I'] + cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, universal_newlines=True)
            self.assertEqual(p.returncode, 0, p.stderr)
            self.assertNotIn('ModuleNotFoundError', p.stderr)
            self.assertNotEqual(p.stdout, '')


class P2ModuloRules(unittest.TestCase):
    """rules.check_m on canonical records: what P2 reduces modulo 2^32 and what it leaves exact (contract Changes 65)."""

    @staticmethod
    def canon(args, py=True, bytes_='0a08ff'):
        recs, _ = kc_chan.normalise_records([rec('config_stepper', args, 'C', q=0, py=py, bytes_=bytes_)])
        return recs

    def fails(self, ref_args, got_args, py=True):
        return rules.check_m(self.canon(ref_args, py), self.canon(got_args, py=True), classes=['C'])

    def test_integers_are_reduced_on_both_sides(self):
        self.assertEqual(self.fails([('oid', 8), ('step_pin', -1)], [('oid', 8), ('step_pin', 4294967295)]), [])
        self.assertEqual(self.fails([('oid', 8), ('step_pin', 4294967295)], [('oid', 8), ('step_pin', -1)]), [])
        self.assertEqual(self.fails([('oid', 8), ('step_pin', 2 ** 32 + 5)], [('oid', 8), ('step_pin', 5)]), [])

    def test_a_different_value_still_fails(self):
        f = self.fails([('oid', 8), ('step_pin', 5)], [('oid', 8), ('step_pin', 6)])
        self.assertEqual([x.tag for x in f], ['P2 args'])
        f = self.fails([('oid', 8), ('step_pin', -1)], [('oid', 8), ('step_pin', 4294967294)])
        self.assertEqual([x.tag for x in f], ['P2 args'])

    def test_not_python_sent_stays_exact(self):
        f = self.fails([('oid', 8), ('step_pin', -1)], [('oid', 8), ('step_pin', 4294967295)], py=False)
        self.assertEqual([x.tag for x in f], ['P2 args'])

    def test_a_differing_argument_name_still_fails(self):
        f = self.fails([('oid', 8), ('step_pin', 3)], [('oid', 8), ('dir_pin', 3)])
        self.assertEqual([x.tag for x in f], ['P2 args'])

    def test_argument_order_still_matters(self):
        f = self.fails([('oid', 8), ('step_pin', 3)], [('step_pin', 3), ('oid', 8)])
        self.assertEqual([x.tag for x in f], ['P2 args'])

    def test_non_integer_values_stay_exact(self):
        f = self.fails([('oid', 8), ('buf', '0a0b')], [('oid', 8), ('buf', '0a0c')])
        self.assertEqual([x.tag for x in f], ['P2 args'])
        f = self.fails([('oid', 8), ('buf', '-1')], [('oid', 8), ('buf', '4294967295')])       # numeric-looking text is not an integer
        self.assertEqual([x.tag for x in f], ['P2 args'])
        f = self.fails([('oid', 8), ('buf', -1)], [('oid', 8), ('buf', '4294967295')])         # an integer against text
        self.assertEqual([x.tag for x in f], ['P2 args'])
        self.assertEqual(self.fails([('oid', 8), ('buf', '0a0b')], [('oid', 8), ('buf', '0a0b')]), [])

    def test_an_argument_count_difference_still_fails(self):
        f = self.fails([('oid', 8), ('step_pin', 3)], [('oid', 8)])
        self.assertEqual([x.tag for x in f], ['P2 args'])

    def test_p1_is_judged_before_p2(self):
        ref, got = self.canon([('oid', 8), ('step_pin', 5)]), self.canon([('oid', 8), ('step_pin', 6)], bytes_='0a0801')
        self.assertEqual([x.tag for x in rules.check_m(ref, got, classes=['C'])], ['P1 payload'])

    def test_p3_is_judged_after_p2(self):
        ref, got = self.canon([('oid', 8), ('step_pin', -1)]), self.canon([('oid', 8), ('step_pin', 4294967295)])
        ref[0]['req_clock'] = 9
        self.assertEqual([x.tag for x in rules.check_m(ref, got, classes=['C'])], ['P3 clock'])

    def test_the_reduction_keys_on_the_reference_side_only(self):
        """Contract Changes 65: the `py` of the REFERENCE record decides. A reference sent by Python is reduced whatever the got side says, and a reference that was
        not sent by Python stays exact even when the got side says py true."""
        ref = self.canon([('oid', 8), ('step_pin', -1)], py=True)
        got = self.canon([('oid', 8), ('step_pin', 4294967295)], py=False)
        self.assertEqual(rules.check_m(ref, got, classes=['C']), [])
        ref = self.canon([('oid', 8), ('step_pin', -1)], py=False)
        got = self.canon([('oid', 8), ('step_pin', 4294967295)], py=True)
        self.assertEqual([x.tag for x in rules.check_m(ref, got, classes=['C'])], ['P2 args'])

    def test_a_malformed_pair_is_not_kept_unreduced(self):
        """kc_cmp.read_m has validated every pair, so _reduced assumes them valid and raises on a malformed one instead of passing it through."""
        for bad in ([['oid']], [['oid', 8, 9]], [7]):
            with self.assertRaises((ValueError, TypeError)):
                rules._reduced(bad)
        self.assertEqual(rules._reduced([['oid', -1], ['buf', '0a']]), [['oid', 4294967295], ['buf', '0a']])


if __name__ == '__main__':
    unittest.main()
