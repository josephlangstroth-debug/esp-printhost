# SPDX-License-Identifier: GPL-3.0-only
# Test of the settings and objects artifacts and of the E rows of the config phase (contract 5.2, 5.3; Task T0.3). Runs inside the noble sandbox
# (the cwd is the copy root, $KC_WORK and $KC_INPUTS are set); the scenario is the bare config of m01, no owner text:
#   KN --name s2-p3-base-t03-artifacts -- 'python -m unittest discover -s host/tools/kc_ref -p "test_artifacts.py"'
import collections
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

KC_INPUTS = os.environ.get('KC_INPUTS', '/shared/home/hpc/ratos-esp/kc/inputs')
KC_WORK = os.environ.get('KC_WORK', tempfile.gettempdir())
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(KC_INPUTS, 'klipper', 'klippy'))
sys.path.insert(0, HERE)
import hooks  # noqa: E402

KC_REF = os.path.join('host', 'tools', 'kc_ref', 'kc_ref.py')
M01 = 'host/test/kc/scenarios/m/m01.json'
FROZEN_E = os.path.join(HERE, '..', '..', 'test', 'kc', 'ref', 'm01', 'e.jsonl')
NEW_KINDS = ('load_hit', 'add_object', 'invoke', 'config_end')
RECORD_KEYS = ['i', 'sec', 'opt', 'ty', 'val', 'acc', 'file']


def run_ref(out, *flags):
    return subprocess.run([sys.executable, KC_REF, '--scenario', M01, '--out', out] + list(flags), capture_output=True, text=True)


def read_bytes(path):
    with open(path, 'rb') as f:
        return f.read()


def jsonl(path):
    return [json.loads(line) for line in read_bytes(path).decode('ascii').split('\n') if line]


def lines(path):
    return read_bytes(path).decode('ascii').split('\n')[:-1]


class GCodeDispatchLike:
    pass


class FakeFileConfig:
    """What settings_records needs of a RawConfigParser: sections() and has_option(section, option)."""

    def __init__(self, sections):
        self._sections = collections.OrderedDict(sections)

    def sections(self):
        return list(self._sections)

    def has_option(self, section, option):
        return section in self._sections and option in self._sections[section]


def grouped(items):
    """Klipper's ConfigValidate._build_status_settings over the flat items."""
    status = {}
    for (section, option), value in items:
        status.setdefault(section, {})[option] = value
    return status


class Records(unittest.TestCase):
    def setUp(self):
        tracked = collections.OrderedDict()
        for key, val in ((('mcu', 'serial'), '/dev/x'), (('mcu', 'baud'), 250000), (('printer', 'max_velocity'), 300.0),
                         (('mcu', 'max_stepper_error'), 2.5e-05), (('printer', 'kinematics'), 'cartesian'), (('stepper_x', 'gear_ratio'), ()),
                         (('fan', 'pair'), (1, 2))):
            tracked[key] = val
        tracked[('mcu', 'baud')] = 115200                    # a re-read: the position stays, the value is the last one
        self.items = list(tracked.items())
        self.fileconfig = FakeFileConfig([('MCU', {'serial'}), ('Printer', {'kinematics'})])

    def test_settings_records(self):
        recs = hooks.settings_records(self.items, grouped(self.items), self.fileconfig)
        got = [(r['i'], r['sec'], r['opt'], r['ty'], r['acc'], r['file']) for r in recs]
        self.assertEqual(got, [(0, 'mcu', 'serial', 'str', 0, True), (1, 'mcu', 'baud', 'int', 1, False),
                               (2, 'mcu', 'max_stepper_error', 'float', 3, False), (3, 'printer', 'max_velocity', 'float', 2, False),
                               (4, 'printer', 'kinematics', 'str', 4, True), (5, 'stepper_x', 'gear_ratio', 'tuple', 5, False),
                               (6, 'fan', 'pair', 'tuple', 6, False)])
        self.assertEqual([r['val'] for r in recs], ['/dev/x', 115200, {'f': '0x1.a36e2eb1c432dp-16'}, {'f': float(300.0).hex()}, 'cartesian', [], [1, 2]])
        for r in recs:
            self.assertEqual(list(r), RECORD_KEYS)

    def test_bool_is_tested_before_int(self):
        items = [(('force_move', 'enable_force_move'), True), (('force_move', 'steps'), 1)]
        recs = hooks.settings_records(items, grouped(items), FakeFileConfig([]))
        self.assertEqual([(r['ty'], r['val']) for r in recs], [('bool', True), ('int', 1)])

    def test_file_follows_the_section_case_and_the_option(self):
        items = [(('temperature_sensor skr_2', 'sensor_type'), 'x'), (('temperature_sensor skr_2', 'pin'), 'y')]
        recs = hooks.settings_records(items, grouped(items), FakeFileConfig([('temperature_sensor SKR_2', {'sensor_type'})]))
        self.assertEqual([r['file'] for r in recs], [True, False])

    def test_unsupported_type_is_a_harness_error(self):
        items = [(('a', 'b'), {1, 2})]
        with self.assertRaises(hooks.HarnessError):
            hooks.settings_records(items, grouped(items), FakeFileConfig([]))

    def test_objects_records(self):
        recs = hooks.objects_records([('gcode', GCodeDispatchLike()), ('adc_temperature', None)])
        self.assertEqual(recs, [{'i': 0, 'name': 'gcode', 'cls': 'GCodeDispatchLike'}, {'i': 1, 'name': 'adc_temperature', 'cls': 'NoneType'}])
        self.assertEqual([list(r) for r in recs], [['i', 'name', 'cls'], ['i', 'name', 'cls']])


class M01Run(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.base = os.path.join(KC_WORK, 'out', 'artifacts')
        shutil.rmtree(cls.base, ignore_errors=True)
        cls.r = run_ref(cls.base, '--channels', 'm,k,e')
        cls.d = os.path.join(cls.base, 'm01')
        assert cls.r.returncode == 0, cls.r.stderr[-2000:]
        cls.e = jsonl(os.path.join(cls.d, 'e.jsonl'))
        cls.k = jsonl(os.path.join(cls.d, 'k.jsonl'))

    def test_settings_file(self):
        path = os.path.join(self.d, 'settings.jsonl')
        text = lines(path)
        self.assertEqual(len(text), 98)                                        # F5 C3: bare1-settings-ordered.tsv
        self.assertEqual(text[:4], [
            '{"i":0,"sec":"mcu","opt":"serial","ty":"str","val":"/dev/serial/by-id/kc-bare1-unused","acc":0,"file":true}',
            '{"i":1,"sec":"mcu","opt":"baud","ty":"int","val":250000,"acc":1,"file":false}',
            '{"i":2,"sec":"mcu","opt":"max_stepper_error","ty":"float","val":{"f":"0x1.a36e2eb1c432dp-16"},"acc":2,"file":false}',
            '{"i":3,"sec":"force_move","opt":"enable_force_move","ty":"bool","val":true,"acc":3,"file":true}'])
        recs = jsonl(path)
        for r in recs:
            self.assertEqual(list(r), RECORD_KEYS)
        self.assertEqual([r['i'] for r in recs], list(range(98)))
        zv = [r for r in recs if (r['sec'], r['opt']) == ('printer', 'max_z_velocity')]
        self.assertEqual(len(zv), 1)
        self.assertEqual((zv[0]['i'], zv[0]['acc']), (13, 61))                 # grouped order against flat order
        self.assertEqual(len({(r['sec'], r['opt']) for r in recs}), 98)
        self.assertEqual(sorted(r['acc'] for r in recs), list(range(98)))

    def test_objects_file(self):
        path = os.path.join(self.d, 'objects.jsonl')
        recs = jsonl(path)
        self.assertEqual([r['name'] for r in recs[:7]], 'gcode gcode_io webhooks configfile pins error_mcu mcu'.split())
        self.assertEqual(lines(path)[0], '{"i":0,"name":"gcode","cls":"GCodeDispatch"}')
        self.assertEqual([r['i'] for r in recs], list(range(len(recs))))
        for r in recs:
            self.assertEqual(list(r), ['i', 'name', 'cls'])
        self.assertIn('NoneType', {r['cls'] for r in recs})

    def test_e_new_rows(self):
        e = self.e
        self.assertTrue(any(r['ev'] == 'load_hit' and r['name'] == 'mcu' for r in e))
        self.assertTrue(any(r['ev'] == 'add_object' and r['name'] == 'pins' and r['by'] == 'add_printer_objects' for r in e))
        for event in ('klippy:mcu_identify', 'klippy:connect', 'klippy:ready'):
            owners = [r['owner'] for r in e if r['ev'] == 'event_handler' and r['event'] == event]
            invoked = [r['owner'] for r in e if r['ev'] == 'invoke' and r['event'] == event]
            self.assertTrue(owners, event)
            self.assertEqual(invoked, owners, event)
        self.assertEqual([r for r in e if r['ev'] == 'invoke' and r['event'] == 'klippy:shutdown'], [])
        self.assertEqual({r['event'] for r in e if r['ev'] == 'invoke'}, {'klippy:mcu_identify', 'klippy:connect', 'klippy:ready'})
        ends = [r for r in e if r['ev'] == 'config_end']
        self.assertEqual(len(ends), 1)
        self.assertEqual(ends[0]['k'], 1)
        self.assertEqual(ends[0]['k'], sum(1 for r in self.k if r['g'] == -1))        # m01 runs no macro
        shapes = {'load_hit': ['i', 'ev', 'name', 'by'], 'add_object': ['i', 'ev', 'name', 'by'], 'invoke': ['i', 'ev', 'event', 'owner'],
                  'config_end': ['i', 'ev', 'k']}
        for r in e:
            if r['ev'] in shapes:
                self.assertEqual(list(r), shapes[r['ev']], r)
        self.assertEqual([r['i'] for r in e], list(range(len(e))))

    def test_nothing_else_moved(self):
        def project(rows):
            return [{k: v for k, v in r.items() if k != 'i'} for r in rows if r['ev'] not in NEW_KINDS]
        self.assertEqual(project(self.e), project(jsonl(FROZEN_E)))


class Channels(unittest.TestCase):
    def test_without_e_neither_file_is_written(self):
        out = os.path.join(KC_WORK, 'out', 'artifacts-mk')
        shutil.rmtree(out, ignore_errors=True)
        r = run_ref(out, '--channels', 'm,k')
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        files = os.listdir(os.path.join(out, 'm01'))
        self.assertNotIn('settings.jsonl', files)
        self.assertNotIn('objects.jsonl', files)
        self.assertNotIn('e.jsonl', files)

    def test_cfg_needs_e(self):
        out = os.path.join(KC_WORK, 'out', 'artifacts-cfg')
        shutil.rmtree(out, ignore_errors=True)
        r = run_ref(out, '--channels', 'm,cfg')
        self.assertEqual(r.returncode, 2, r.stderr[-2000:])
        self.assertIn('kc_ref: channels cfg and obj need channel e', r.stderr)
        self.assertFalse(os.path.exists(out))
        r = run_ref(out, '--channels', 'm,k,obj')
        self.assertEqual(r.returncode, 2, r.stderr[-2000:])


if __name__ == '__main__':
    unittest.main()
