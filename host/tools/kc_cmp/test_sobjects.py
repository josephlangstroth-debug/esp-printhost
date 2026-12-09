# SPDX-License-Identifier: GPL-3.0-only
# Self-test of `kc_cmp.py compare --s-objects <list>` (the projection of channel s), its verdict suffix, PH9 (`  gline: <i>` after a
# failing tape line) and the N45 control case (contract 5.3). Invented streams only. Stdlib only; runs natively:
#   JP --name s2-p4-base-t05-cmp --no-back -- python3 -I -m unittest discover -s host/tools/kc_cmp -p 'test_*.py'
import contextlib
import io
import json
import os
import shutil
import tempfile
import unittest

import kc_chan
import kc_cmp
import neg_suite
import rules
from test_cmp_cli import DICT, base_m

S0 = '{"i":0,"cmd":"G1","status":{"toolhead":{"x":1},"idle_timeout":{"s":"Ready"},"gcode_move":{"y":2}},"pt":{"f":"0x1.0000000000000p+0"},"cpos":[1,2],"cfg":"aa"}'
PT = '"pt":{"f":"0x1.0000000000000p+0"},"cpos":[1,2]'
S0_IDLE = S0.replace('"s":"Ready"', '"s":"Printing"')                       # differs in idle_timeout only
S0_HEAD = S0.replace('"x":1', '"x":2')                                      # differs in toolhead only
S0_CFG = S0.replace('"cfg":"aa"', '"cfg":"ab"')                             # differs in cfg only


def call_row(n):
    return '{"n":%d,"t":"0x0.0p+0","fn":"trapq_free","a":["trapq:0"]}' % n


def gline_row(n, i):
    return '{"n":%d,"t":"0x0.0p+0","ev":"GLINE","i":%d}' % (n, i)


# rows n=0..7: calls at 0, 2, 4, 6, 7; GLINE rows at 1, 3, 5 with i 0, 1, 2
PH9_TAPE = ['{"tape":1}'] + [gline_row(n, (n - 1) // 2) if n in (1, 3, 5) else call_row(n) for n in range(8)]


def mutated_tape(n):
    """PH9_TAPE with row n changed (its handle names another trapq)."""
    return [ln.replace('"trapq:0"', '"trapq:1"') if k == n + 1 else ln for k, ln in enumerate(PH9_TAPE)]


class Case(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix='kc_sobjects-')
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.dict = os.path.join(self.tmp, 'test.dict')
        with open(self.dict, 'w') as f:
            json.dump(DICT, f)
        self.err = ''

    def write_dir(self, name, s=None, t=None, m=False):
        """A scenario directory as test_rekey.Case.write_ref writes one: m.jsonl (base_m, normalised) when `m`, s.jsonl and t.tape.jsonl
        from the given lines."""
        d = os.path.join(self.tmp, name)
        os.makedirs(d)
        if m:
            kc_chan.write_channel(os.path.join(d, 'm.jsonl'), base_m())
            kc_chan.normalise_dir(d, self.dict)
        for fname, lines in (('s.jsonl', s), ('t.tape.jsonl', t)):
            if lines is not None:
                with open(os.path.join(d, fname), 'w') as f:
                    f.write(''.join(ln + '\n' for ln in lines))
        return d

    def compare(self, ref, got, *extra):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            rc = kc_cmp.main(['compare', '--ref', ref, '--got', got] + list(extra))
        self.err = err.getvalue()
        return rc, out.getvalue().splitlines()

    def s_pair(self, got_line, ref_line=S0, m=False):
        return self.write_dir('ref', s=[ref_line], m=m), self.write_dir('got', s=[got_line], m=m)

    # ---- the projection --------------------------------------------------------------------------------------------------------

    def test_projection_keeps_framing_and_listed_objects_in_record_order(self):
        want = '{"i":0,"cmd":"G1","status":{"toolhead":{"x":1},"gcode_move":{"y":2}},' + PT + '}'
        self.assertEqual(rules.project_s([S0], ['gcode_move', 'toolhead']), [want])             # the record's own order, no cfg
        self.assertEqual(rules.project_s([S0, S0_IDLE], ['toolhead', 'gcode_move']), [want, want])

    def test_unlisted_object_difference_passes(self):
        ref, got = self.s_pair(S0_IDLE)
        rc, out = self.compare(ref, got, '--channels', 's', '--s-objects', 'toolhead')
        self.assertEqual(rc, 0, out)
        self.assertEqual(out[-1], 'kc_cmp: PASS channels=s s-objects=toolhead')
        rc, out = self.compare(ref, got, '--channels', 's')                                     # without the option: whole lines
        self.assertEqual(rc, 1, out)
        self.assertIn('[FAIL: S status]', out[0])

    def test_listed_object_difference_fails_with_tag_s_status(self):
        ref, got = self.s_pair(S0_HEAD)
        rc, out = self.compare(ref, got, '--channels', 's', '--s-objects', 'toolhead')
        self.assertEqual(rc, 1, out)
        fail = [ln for ln in out if '[FAIL: S status]' in ln]
        self.assertEqual(len(fail), 1, out)
        self.assertIn('ref `{"i":0,"cmd":"G1","status":{"toolhead":{"x":1}},' + PT + '}`', fail[0])     # the projected texts
        self.assertIn('got `{"i":0,"cmd":"G1","status":{"toolhead":{"x":2}},' + PT + '}`', fail[0])
        self.assertEqual(out[-1], 'kc_cmp: FAIL (1 failing rules)')

    def test_empty_list_keeps_framing_only_and_suffix_is_dash(self):
        self.assertEqual(rules.project_s([S0], []), ['{"i":0,"cmd":"G1","status":{},' + PT + '}'])
        ref, got = self.s_pair(S0_IDLE)
        rc, out = self.compare(ref, got, '--channels', 's', '--s-objects', '')
        self.assertEqual(rc, 0, out)
        self.assertEqual(out[-1], 'kc_cmp: PASS channels=s s-objects=-')
        ref2, got2 = self.write_dir('ref2', s=[S0]), self.write_dir('got2', s=[S0.replace('"cpos":[1,2]', '"cpos":[1,3]')])
        rc, out = self.compare(ref2, got2, '--channels', 's', '--s-objects', '')                # a framing field still decides
        self.assertEqual(rc, 1, out)
        self.assertIn('[FAIL: S status]', out[0])

    def test_cfg_token_keeps_hash_unlisted_drops_it(self):
        self.assertTrue(rules.project_s([S0], ['toolhead', 'cfg'])[0].endswith(',"cfg":"aa"}'))
        self.assertNotIn('"cfg"', rules.project_s([S0], ['toolhead'])[0])
        self.assertIsNone(rules.s_unknown([S0], [S0], ['toolhead', 'cfg']))
        self.assertEqual(rules.s_unknown([S0], [S0], ['toolhead', 'nosuch', 'cfg']), 'nosuch')          # 'cfg' is never unknown
        ref, got = self.s_pair(S0_CFG)
        rc, out = self.compare(ref, got, '--channels', 's', '--s-objects', 'toolhead')
        self.assertEqual(rc, 0, out)
        rc, out = self.compare(ref, got, '--channels', 's', '--s-objects', 'toolhead,cfg')
        self.assertEqual(rc, 1, out)
        self.assertIn('[FAIL: S status]', out[0])

    def test_unknown_object_is_exit_4(self):
        self.assertEqual(rules.s_unknown([S0], ['{"i":0,"cmd":"","status":{"probe":{}},"pt":null,"cpos":null,"cfg":"aa"}'],
                                         ['probe', 'idle_timeout']), None)                   # a name held by the got side only is known
        ref, got = self.s_pair(S0_IDLE)
        rc, out = self.compare(ref, got, '--channels', 's', '--s-objects', 'nosuch')
        self.assertEqual((rc, out), (4, []))
        self.assertEqual(self.err, 'kc_cmp: malformed input: object nosuch is in no S record\n')

    def test_s_objects_without_channel_s_is_exit_2(self):
        ref, got = self.s_pair(S0, m=True)
        rc, out = self.compare(ref, got, '--channels', 'm', '--s-objects', 'toolhead')
        self.assertEqual((rc, out), (2, []))
        self.assertIn('--s-objects needs channel s', self.err)

    def test_verdict_suffix_after_classes(self):
        ref, got = self.s_pair(S0_IDLE, m=True)
        rc, out = self.compare(ref, got, '--channels', 'm,s', '--s-objects', 'toolhead')
        self.assertEqual(rc, 0, out)
        self.assertEqual(out[-1], 'kc_cmp: PASS channels=m,s classes=C,S,T7 s-objects=toolhead')
        rc, out = self.compare(ref, ref, '--channels', 'm,s', '--s-objects', 'toolhead,gcode_move,toolhead')
        self.assertEqual(out[-1], 'kc_cmp: PASS channels=m,s classes=C,S,T7 s-objects=toolhead,gcode_move')

    # ---- PH9 -------------------------------------------------------------------------------------------------------------------

    def test_ph9_gline_names_last_gline_before_row(self):
        ref, got = self.write_dir('ref', t=PH9_TAPE), self.write_dir('got', t=mutated_tape(6))
        rc, out = self.compare(ref, got, '--channels', 't')
        self.assertEqual(rc, 1, out)
        k = next(x for x, ln in enumerate(out) if ln.endswith('[FAIL: T tape]'))
        self.assertTrue(out[k].startswith('kc_cmp t     FAIL at line 7: ref `%s` got `' % call_row(6)), out[k])
        self.assertEqual(out[k + 1], '  gline: 2')
        self.assertEqual(sum(1 for ln in out if ln.startswith('  gline:')), 1)

    def test_ph9_gline_dash_before_first_gline(self):
        ref, got = self.write_dir('ref', t=PH9_TAPE), self.write_dir('got', t=mutated_tape(0))
        rc, out = self.compare(ref, got, '--channels', 't')
        self.assertEqual(rc, 1, out)
        k = next(x for x, ln in enumerate(out) if ln.endswith('[FAIL: T tape]'))
        self.assertEqual(out[k + 1], '  gline: -')
        rc, out = self.compare(ref, ref, '--channels', 't')                                     # a passing tape prints no gline line
        self.assertEqual(rc, 0, out)
        self.assertFalse(any(ln.startswith('  gline:') for ln in out), out)

    # ---- N45 control -----------------------------------------------------------------------------------------------------------

    def test_n45_passes_when_cfg_is_unlisted(self):
        ref = neg_suite.build_stream(os.path.join(self.tmp, 'ref', neg_suite.REF_ID))
        got = os.path.join(self.tmp, 'got', 'N45')
        shutil.copytree(ref, got)
        dict((m[0], m[2]) for m in neg_suite.MUTATIONS)['N45'](got)
        with open(os.path.join(got, 's-objects')) as f:
            self.assertEqual(f.read(), 'toolhead,cfg\n')
        rc, out, _ = neg_suite.compare_dirs(ref, got)
        self.assertEqual(rc, 1, out)
        self.assertIn('[FAIL: S status]', out)
        with open(os.path.join(got, 's-objects'), 'w') as f:
            f.write('toolhead\n')
        rc, out, err = neg_suite.compare_dirs(ref, got)
        self.assertEqual(rc, 0, out + err)
        self.assertTrue(out.splitlines()[-1].endswith(' s-objects=toolhead'), out)


if __name__ == '__main__':
    unittest.main()
