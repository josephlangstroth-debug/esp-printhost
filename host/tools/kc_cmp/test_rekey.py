# SPDX-License-Identifier: GPL-3.0-only
# Self-test of `kc_cmp.py rekey-check --old <dir> --new <dir> [--ids a,b]` (contract 5.5; T0.6 compares the 28 old references with the
# regenerated ones). Invented streams only. Stdlib only; runs natively:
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

OLD_E = [
    {'ev': 'load_object', 'name': 'mcu', 'module': 'mcu', 'by': None},
    {'ev': 'event_handler', 'event': 'klippy:connect', 'owner': 'MCU._connect'},
    {'ev': 'send_event', 'event': 'klippy:connect', 'handlers': ['MCU._connect']},
    {'ev': 'timer', 'op': 'register', 'owner': 'ReactorCallback.invoke', 'wake': {'f': '0x0.0p+0'}},
    {'ev': 'gcode_cmd', 'op': 'register', 'cmd': 'G1', 'owner': 'GCodeMove.cmd_G1'},
]
# the four row kinds the re-key adds, and where they go in the new stream (after the old row of that index)
NEW_ROWS = {0: [{'ev': 'load_hit', 'name': 'mcu', 'by': 'add_printer_objects'}, {'ev': 'add_object', 'name': 'pins', 'by': 'add_printer_objects'}],
            2: [{'ev': 'invoke', 'event': 'klippy:connect', 'owner': 'MCU._connect'}],
            4: [{'ev': 'config_end', 'k': 1}]}
K_ROWS = [{'i': 0, 'g': -1, 'text': '// Klipper state: Ready'}]
S_ROWS = [{'i': 0, 'cmd': 'G1', 'pt': 0}]
TAPE = ['{"tape":1}', '{"n":0,"ev":"READY"}']
META = {'scenario': 'x1', 'class_sizes': {'C': 2, 'S': 2, 'T7': 1}, 'wall_s': 0.77, 'blocks': 1946, 'drain_waited_ms': 0, 'rss_kb': 56664}
NEW_META = dict(META, wall_s=9.9, blocks=1, drain_waited_ms=15, rss_kb=1)
RPI = [alloc(0), finalize(3912464276)]


def numbered(rows):
    return [dict([('i', i)] + list(r.items())) for i, r in enumerate(rows)]


def with_new_rows(old):
    out = []
    for k, r in enumerate(old):
        out.append(r)
        out += NEW_ROWS.get(k, [])
    return out


class Case(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix='kc_rekey-')
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.dict = os.path.join(self.tmp, 'test.dict')
        with open(self.dict, 'w') as f:
            json.dump(DICT, f)
        self.old = os.path.join(self.tmp, 'old')
        self.new = os.path.join(self.tmp, 'new')
        os.makedirs(self.old)
        os.makedirs(self.new)
        self.err = ''

    def write_ref(self, top, rid, m=None, e=None, meta=None, settings=False):
        d = os.path.join(top, rid)
        os.makedirs(d)
        kc_chan.write_channel(os.path.join(d, 'm.jsonl'), base_m() if m is None else m)
        kc_chan.write_channel(os.path.join(d, 'm2.jsonl'), RPI)
        kc_chan.normalise_dir(d, self.dict)
        files = {'k.jsonl': K_ROWS, 's.jsonl': S_ROWS, 't.tape.jsonl': TAPE, 'e.jsonl': numbered(e if e is not None else OLD_E)}
        if settings:
            files['settings.jsonl'] = [{'i': 0, 'sec': 'mcu', 'opt': 'baud', 'ty': 'int', 'val': 250000, 'acc': 0, 'file': False}]
            files['objects.jsonl'] = [{'i': 0, 'name': 'mcu', 'cls': 'MCU'}]
        for fname, rows in files.items():
            with open(os.path.join(d, fname), 'w') as f:
                for r in rows:
                    f.write((r if isinstance(r, str) else json.dumps(r, separators=(',', ':'))) + '\n')
        with open(os.path.join(d, 'meta.json'), 'w') as f:
            json.dump(META if meta is None else meta, f)
        return d

    def pair(self, rid='x1', **new):
        """An old reference and a new one that differs only by the four row kinds, the numbering, the volatile meta keys and the two new
        artifact files; `new` overrides what the new side gets (m, e, meta)."""
        new.setdefault('e', with_new_rows(OLD_E))
        new.setdefault('meta', NEW_META)
        self.write_ref(self.old, rid)
        return self.write_ref(self.new, rid, settings=True, **new)

    def rekey(self, *extra):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            rc = kc_cmp.main(['rekey-check', '--old', self.old, '--new', self.new] + list(extra))
        self.err = err.getvalue()
        return rc, out.getvalue().splitlines()

    def test_rekey_only_the_four_row_kinds_the_numbering_and_volatile_meta_pass(self):
        self.pair()
        rc, out = self.rekey()
        self.assertEqual(rc, 0, out)
        self.assertEqual(out, ['kc_cmp rekey x1 [ok]', 'kc_cmp: rekey PASS ids=1'])

    def test_rekey_an_identical_reference_passes(self):
        self.write_ref(self.old, 'x1')
        self.write_ref(self.new, 'x1')
        rc, out = self.rekey()
        self.assertEqual((rc, out[-1]), (0, 'kc_cmp: rekey PASS ids=1'))

    def test_rekey_changed_label_fails_e_events(self):
        e = with_new_rows(OLD_E)
        k = next(n for n, r in enumerate(e) if r['ev'] == 'event_handler')
        e[k] = dict(e[k], owner='MCU._other')
        self.pair(e=e)
        rc, out = self.rekey()
        self.assertEqual(rc, 1, out)
        self.assertEqual(out, ['kc_cmp rekey x1 [FAIL: E events]', 'kc_cmp: rekey FAIL (1 ids)'])

    def test_rekey_dropped_old_row_fails_e_events(self):
        e = [r for r in with_new_rows(OLD_E) if r['ev'] != 'send_event']
        self.pair(e=e)
        rc, out = self.rekey()
        self.assertEqual(rc, 1, out)
        self.assertEqual(out, ['kc_cmp rekey x1 [FAIL: E events]', 'kc_cmp: rekey FAIL (1 ids)'])

    def test_rekey_a_row_of_another_kind_in_new_fails_e_events(self):
        e = with_new_rows(OLD_E) + [{'ev': 'shutdown', 'msg': 'x'}]
        self.pair(e=e)
        rc, out = self.rekey()
        self.assertEqual((rc, out[0]), (1, 'kc_cmp rekey x1 [FAIL: E events]'))

    def test_rekey_changed_class_sizes_fails_meta(self):
        self.pair(meta=dict(NEW_META, class_sizes={'C': 2, 'S': 3, 'T7': 1}))
        rc, out = self.rekey()
        self.assertEqual(rc, 1, out)
        self.assertEqual(out, ['kc_cmp rekey x1 [FAIL: META]', 'kc_cmp: rekey FAIL (1 ids)'])

    def test_rekey_a_new_meta_key_fails_meta(self):
        self.pair(meta=dict(NEW_META, extra=1))
        rc, out = self.rekey()
        self.assertEqual((rc, out[0]), (1, 'kc_cmp rekey x1 [FAIL: META]'))

    def test_rekey_changed_m_argument_fails_p2(self):
        m = base_m()
        m[3]['args'][1][1] = 101                                            # S record 1: interval, bytes unchanged
        self.pair(m=m)
        rc, out = self.rekey()
        self.assertEqual(rc, 1, out)
        self.assertEqual(out, ['kc_cmp rekey x1 [FAIL: P2 args]', 'kc_cmp: rekey FAIL (1 ids)'])

    def test_rekey_changed_k_row_fails_k_text(self):
        d = self.pair()
        with open(os.path.join(d, 'k.jsonl'), 'w') as f:
            f.write('{"i":0,"g":-1,"text":"// Klipper state: Shutdown"}\n')
        rc, out = self.rekey()
        self.assertEqual((rc, out[0]), (1, 'kc_cmp rekey x1 [FAIL: K text]'))

    def test_rekey_an_old_id_missing_from_new_is_exit_4(self):
        self.pair('x1')
        self.write_ref(self.old, 'x2')
        rc, out = self.rekey()
        self.assertEqual((rc, out), (4, []))
        self.assertIn('malformed input', self.err)
        self.assertIn('x2', self.err)

    def test_rekey_ids_selects(self):
        self.pair('x1')
        self.write_ref(self.old, 'x2')                                      # absent from new, but not selected
        self.write_ref(self.old, 'x3')
        self.write_ref(self.new, 'x3', e=with_new_rows(OLD_E), meta=NEW_META, settings=True)
        rc, out = self.rekey('--ids', 'x1,x3')
        self.assertEqual((rc, out), (0, ['kc_cmp rekey x1 [ok]', 'kc_cmp rekey x3 [ok]', 'kc_cmp: rekey PASS ids=2']))
        rc, out = self.rekey('--ids', 'x3')
        self.assertEqual((rc, out), (0, ['kc_cmp rekey x3 [ok]', 'kc_cmp: rekey PASS ids=1']))
        rc, out = self.rekey('--ids', 'x2')
        self.assertEqual(rc, 4)

    def test_rekey_ids_naming_an_unknown_id_is_exit_4(self):
        self.pair('x1')
        rc, out = self.rekey('--ids', 'x1,zz')
        self.assertEqual((rc, out), (4, []))
        self.assertIn('zz', self.err)

    def test_rekey_a_failing_id_among_passing_ones_counts_once(self):
        self.pair('x1')
        e = [r for r in with_new_rows(OLD_E) if r['ev'] != 'timer']
        self.write_ref(self.old, 'x2')
        self.write_ref(self.new, 'x2', e=e, meta=NEW_META, settings=True)
        rc, out = self.rekey()
        self.assertEqual(rc, 1)
        self.assertEqual(out, ['kc_cmp rekey x1 [ok]', 'kc_cmp rekey x2 [FAIL: E events]', 'kc_cmp: rekey FAIL (1 ids)'])

    def test_rekey_a_reference_that_stopped_before_ready_does_not_crash(self):
        """No config_end row and no objects.jsonl in the new directory (an error_exit before the marker): the comparison itself is fine."""
        self.write_ref(self.old, 'x1')
        e = [r for r in with_new_rows(OLD_E) if r['ev'] != 'config_end']
        self.write_ref(self.new, 'x1', e=e, meta=NEW_META, settings=False)
        rc, out = self.rekey()
        self.assertEqual((rc, out), (0, ['kc_cmp rekey x1 [ok]', 'kc_cmp: rekey PASS ids=1']))

    def test_rekey_a_directory_only_in_new_is_not_looked_at(self):
        self.pair('x1')
        os.makedirs(os.path.join(self.new, 'c01'))                          # a new scenario: no counterpart, not even a valid reference
        rc, out = self.rekey()
        self.assertEqual((rc, out), (0, ['kc_cmp rekey x1 [ok]', 'kc_cmp: rekey PASS ids=1']))

    # ---- --strict (contract 5.3: both sides current, so nothing is dropped; cfg and obj compared) ---------------------------------

    def strict_pair(self, e_new=None):
        """Old and new both hold the four row kinds and the two artifact files (`settings=True`, `e=with_new_rows(OLD_E)` on both)."""
        self.write_ref(self.old, 'x1', e=with_new_rows(OLD_E), settings=True)
        return self.write_ref(self.new, 'x1', e=with_new_rows(OLD_E) if e_new is None else e_new, settings=True)

    def test_rekey_strict_identical_pair_with_all_four_row_kinds_passes(self):
        self.strict_pair()
        rc, out = self.rekey('--strict')
        self.assertEqual((rc, out), (0, ['kc_cmp rekey x1 [ok]', 'kc_cmp: rekey PASS ids=1']))
        rc, out = self.rekey()                                              # the default drops the four kinds from the new side only
        self.assertEqual((rc, out), (1, ['kc_cmp rekey x1 [FAIL: E events]', 'kc_cmp: rekey FAIL (1 ids)']))

    def test_rekey_strict_one_load_hit_row_differs_fails_e_events(self):
        e = with_new_rows(OLD_E)
        k = next(n for n, r in enumerate(e) if r['ev'] == 'load_hit')
        e[k] = dict(e[k], by='other_caller')
        self.strict_pair(e)
        rc, out = self.rekey('--strict')
        self.assertEqual((rc, out), (1, ['kc_cmp rekey x1 [FAIL: E events]', 'kc_cmp: rekey FAIL (1 ids)']))

    def test_rekey_strict_one_settings_line_differs_fails_cfg_settings(self):
        d = self.strict_pair()
        with open(os.path.join(d, 'settings.jsonl'), 'w') as f:
            f.write('{"i":0,"sec":"mcu","opt":"baud","ty":"int","val":250001,"acc":0,"file":false}\n')
        rc, out = self.rekey('--strict')
        self.assertEqual((rc, out), (1, ['kc_cmp rekey x1 [FAIL: CFG settings]', 'kc_cmp: rekey FAIL (1 ids)']))

    def test_rekey_usage(self):
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(kc_cmp.main(['rekey-check', '--old', self.old]), 2)
            self.assertEqual(kc_cmp.main(['rekey-check', '--old', self.old, '--new', os.path.join(self.tmp, 'nope')]), 2)
            self.pair()
            self.assertEqual(self.rekey('--ids', '')[0], 2)


if __name__ == '__main__':
    unittest.main()
