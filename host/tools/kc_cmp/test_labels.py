# SPDX-License-Identifier: GPL-3.0-only
# Self-test of `kc_cmp.py labels [--cut config] --ref <dir>...` (contract 5.5). Invented E streams only. Stdlib only; runs natively:
#   JP --name s2-p3-base-t05-cmp --no-back -- python3 -I -m unittest discover -s host/tools/kc_cmp -p 'test_*.py'
import contextlib
import io
import json
import os
import shutil
import tempfile
import unittest

import kc_cmp

BEFORE = [
    {'ev': 'timer', 'op': 'register', 'owner': 'ReactorCallback.invoke', 'wake': {'f': '0x0.0p+0'}},
    {'ev': 'load_object', 'name': 'mcu', 'module': 'mcu', 'by': 'Printer._read_config'},
    {'ev': 'load_hit', 'name': 'mcu', 'by': 'add_printer_objects'},
    {'ev': 'add_object', 'name': 'pins', 'by': 'add_printer_objects'},
    {'ev': 'event_handler', 'event': 'klippy:connect', 'owner': 'MCU._connect'},
    {'ev': 'send_event', 'event': 'klippy:mcu_identify', 'handlers': ['MCU._mcu_identify', '<anon>']},
    {'ev': 'invoke', 'event': 'klippy:connect', 'owner': 'MCU._connect'},
    {'ev': 'gcode_cmd', 'op': 'register', 'cmd': 'G1', 'owner': 'GCodeMove.cmd_G1'},
    {'ev': 'gcode_cmd', 'op': 'unregister', 'cmd': 'G99', 'owner': None},
]
MARKER = {'ev': 'config_end', 'k': 1}
AFTER = [{'ev': 'event_handler', 'event': 'klippy:shutdown', 'owner': 'After.cut'}]
CUT_LABELS = ['<anon>', 'GCodeMove.cmd_G1', 'MCU._connect', 'MCU._mcu_identify', 'Printer._read_config', 'ReactorCallback.invoke',
              'add_printer_objects']


class Case(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix='kc_labels-')
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.err = ''

    def write_dir(self, name, rows):
        d = os.path.join(self.tmp, name)
        os.makedirs(d, exist_ok=True)
        if rows is not None:
            with open(os.path.join(d, 'e.jsonl'), 'w') as f:
                for i, r in enumerate(rows):
                    f.write(json.dumps(dict([('i', i)] + list(r.items())), separators=(',', ':')) + '\n')
        return d

    def labels(self, dirs, *extra):
        out, err = io.StringIO(), io.StringIO()
        args = ['labels'] + list(extra) + ['--ref'] + list(dirs)
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            rc = kc_cmp.main(args)
        self.err = err.getvalue()
        return rc, out.getvalue().splitlines()

    def test_labels_cut_stops_at_config_end(self):
        d = self.write_dir('a', BEFORE + [MARKER] + AFTER)
        rc, out = self.labels([d], '--cut', 'config')
        self.assertEqual(rc, 0, out)
        self.assertEqual(out, ['label ' + x for x in CUT_LABELS] + ['labels: 7 distinct'])

    def test_labels_without_cut_reads_every_row(self):
        d = self.write_dir('a', BEFORE + [MARKER] + AFTER)
        rc, out = self.labels([d])
        self.assertEqual(rc, 0, out)
        self.assertEqual(out[1], 'label After.cut')
        self.assertEqual(out[-1], 'labels: 8 distinct')
        self.assertEqual(out[:-1], ['label ' + x for x in sorted(CUT_LABELS + ['After.cut'], key=lambda s: s.encode())])

    def test_labels_a_file_without_config_end_is_fine_without_cut(self):
        d = self.write_dir('a', BEFORE)
        rc, out = self.labels([d])
        self.assertEqual(rc, 0, out)
        self.assertEqual(out[-1], 'labels: 7 distinct')

    def test_labels_second_directory_adds_a_label_once(self):
        a = self.write_dir('a', BEFORE + [MARKER] + AFTER)
        extra = [{'ev': 'event_handler', 'event': 'klippy:ready', 'owner': 'Zed.go'},
                 {'ev': 'send_event', 'event': 'klippy:ready', 'handlers': ['Zed.go', 'MCU._connect']}]
        b = self.write_dir('b', BEFORE + extra + [MARKER] + AFTER)
        rc, out = self.labels([a, b], '--cut', 'config')
        self.assertEqual(rc, 0, out)
        self.assertEqual(out, ['label ' + x for x in sorted(CUT_LABELS + ['Zed.go'], key=lambda s: s.encode())] + ['labels: 8 distinct'])
        self.assertEqual(out.count('label Zed.go'), 1)

    def test_labels_the_same_directory_twice_changes_nothing(self):
        a = self.write_dir('a', BEFORE + [MARKER])
        rc, out = self.labels([a, a], '--cut', 'config')
        self.assertEqual((rc, out[-1]), (0, 'labels: 7 distinct'))

    def test_labels_order_is_bytewise(self):
        d = self.write_dir('a', [{'ev': 'event_handler', 'event': 'x', 'owner': name} for name in ('b', 'B', '_a', 'a', '<z', 'é')] + [MARKER])
        rc, out = self.labels([d], '--cut', 'config')
        self.assertEqual(rc, 0, out)
        self.assertEqual(out[:-1], ['label <z', 'label B', 'label _a', 'label a', 'label b', 'label é'])

    def test_labels_cut_without_config_end_is_exit_4(self):
        d = self.write_dir('a', BEFORE)
        rc, out = self.labels([d], '--cut', 'config')
        self.assertEqual((rc, out), (4, []))
        self.assertIn('malformed input', self.err)
        good = self.write_dir('good', BEFORE + [MARKER])
        rc, out = self.labels([good, d], '--cut', 'config')                 # one bad directory is enough, and nothing is printed
        self.assertEqual((rc, out), (4, []))

    def test_labels_directory_without_e_jsonl_is_exit_4(self):
        d = self.write_dir('empty', None)
        for extra in ((), ('--cut', 'config')):
            rc, out = self.labels([d], *extra)
            self.assertEqual((rc, out), (4, []))
            self.assertIn('e.jsonl', self.err)

    def test_labels_unparsable_e_jsonl_is_exit_4(self):
        d = self.write_dir('bad', BEFORE)
        with open(os.path.join(d, 'e.jsonl'), 'a') as f:
            f.write('not json\n')
        self.assertEqual(self.labels([d])[0], 4)

    def test_labels_a_missing_directory_is_a_usage_error(self):
        self.assertEqual(self.labels([os.path.join(self.tmp, 'nope')])[0], 2)

    def test_labels_needs_ref(self):
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(kc_cmp.main(['labels']), 2)

    def test_labels_null_owner_and_by_are_not_labels(self):
        d = self.write_dir('a', [{'ev': 'gcode_cmd', 'op': 'unregister', 'cmd': 'G99', 'owner': None},
                                 {'ev': 'load_object', 'name': 'x', 'module': 'x', 'by': None}, MARKER])
        rc, out = self.labels([d], '--cut', 'config')
        self.assertEqual((rc, out), (0, ['labels: 0 distinct']))


if __name__ == '__main__':
    unittest.main()
