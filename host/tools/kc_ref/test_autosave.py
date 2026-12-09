# SPDX-License-Identifier: GPL-3.0-only
# Test of the `config.autosave` scenario key (contract 5.8): render_autosave, the schema check and build_pi. No Klipper runs. Runs inside the
# noble sandbox (the cwd is the copy root, $KC_WORK is set):
#   KN --name s2-p3-base-t04-autosave -- 'python -m unittest discover -s host/tools/kc_ref -p "test_autosave.py"'
import contextlib
import copy
import io
import json
import os
import shutil
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kc_ref  # noqa: E402
import kc_scn  # noqa: E402

KC_WORK = os.environ.get('KC_WORK', tempfile.gettempdir())
SCN = 'host/test/kc/scenarios'
H = ('\n#*# <---------------------- SAVE_CONFIG ---------------------->\n'
     '#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.\n#*#\n')


def item(section, option, value):
    return {'section': section, 'option': option, 'value': value}


def read_json(path):
    with open(path, encoding='utf-8') as f:
        return json.load(f)


def read_bytes(path):
    with open(path, 'rb') as f:
        return f.read()


class Render(unittest.TestCase):
    def test_one_item(self):
        self.assertEqual(kc_scn.render_autosave([item('stepper_x', 'step_pulse_duration', '0.000002')]),
                         H + '#*# [stepper_x]\n#*# step_pulse_duration = 0.000002\n')

    def test_two_items_of_one_section(self):
        self.assertEqual(kc_scn.render_autosave([item('fan', 'hardware_pwm', 'True'), item('fan', 'cycle_time', '0.0001')]),
                         H + '#*# [fan]\n#*# hardware_pwm = True\n#*# cycle_time = 0.0001\n')

    def test_two_sections_in_first_appearance_order(self):
        got = kc_scn.render_autosave([item('a', 'x', '1'), item('b', 'y', '2'), item('a', 'z', '3')])
        self.assertEqual(got, H + '#*# [a]\n#*# x = 1\n#*# z = 3\n#*#\n#*# [b]\n#*# y = 2\n')
        self.assertTrue(got.endswith('= 2\n'))                      # nothing follows the last line

    def test_the_header_constant_is_the_one_of_klipper(self):
        self.assertEqual(kc_scn.AUTOSAVE_HEADER, H)

    def test_multi_line_points_value(self):
        # configfile.py:356-362: RawConfigParser joins the value lines with "\n\t", then each line is ('#*# ' + l).strip()
        got = kc_scn.render_autosave([item('bed_mesh preload', 'points', '\n  0.100000, 0.200000\n  0.300000, 0.400000'),
                                      item('bed_mesh preload', 'x_count', '2')])
        self.assertEqual(got, H + '#*# [bed_mesh preload]\n#*# points =\n#*# \t  0.100000, 0.200000\n#*# \t  0.300000, 0.400000\n'
                                  '#*# x_count = 2\n')

    def test_value_with_a_first_line(self):
        self.assertEqual(kc_scn.render_autosave([item('s', 'o', 'a\nb')]), H + '#*# [s]\n#*# o = a\n#*# \tb\n')


class Check(unittest.TestCase):
    def setUp(self):
        self.base = read_json(os.path.join(SCN, 'c', 'c00.json'))
        self.dir = os.path.join(SCN, 'c')

    def check(self, items, kind='owner', path=None):
        d = copy.deepcopy(self.base)
        d['id'] = 'c01'
        d['config'] = {'kind': kind}
        if path is not None:
            d['config']['path'] = path
        d['config']['autosave'] = items
        return kc_scn._check(d, 'c01', self.dir)

    def test_valid_under_owner_and_file(self):
        ok = [item('stepper_x', 'step_pulse_duration', '0.000002')]
        self.assertIsNone(self.check(ok))
        self.assertIsNone(self.check(ok, kind='file', path='host/test/kc/configs/bare1.kcfg'))

    def test_valid_empty_list_and_twenty_items(self):
        self.assertIsNone(self.check([]))
        self.assertIsNone(self.check([item('s%d' % i, 'o', 'v') for i in range(20)]))

    def test_no_autosave_key_is_valid(self):
        self.assertIsNone(kc_scn._check(dict(self.base, id='c01'), 'c01', self.dir))

    def test_each_problem_names_its_item(self):
        good = item('s', 'o', 'v')
        bad = [item('', 'o', 'v'), item('a[b', 'o', 'v'), item('a]b', 'o', 'v'), item('s', 'a=b', 'v'), item('s', 'a#b', 'v'),
               item('s', 'a\nb', 'v'), item('s', 'o', ''), {'section': 's', 'option': 'o'}, dict(good, extra='x'),
               item('s', '', 'v'), item('a\nb', 'o', 'v'), item('s', 'o', 5), 'text', None]
        for b in bad:
            why = self.check([b])
            self.assertTrue(why and why.startswith('config.autosave[0]'), (b, why))
            why = self.check([good, b])
            self.assertTrue(why and why.startswith('config.autosave[1]'), (b, why))

    def test_a_value_may_hold_the_characters_a_section_may_not(self):
        self.assertIsNone(self.check([item('s', 'o', 'a=b#c[d]')]))

    def test_newline_in_a_value_is_valid(self):
        self.assertIsNone(self.check([item('s', 'o', 'a\nb')]))

    def test_twenty_items_count_options_not_lines(self):
        rows = '\n  0.1, 0.2\n  0.3, 0.4\n  0.5, 0.6'                  # a three-row value is one item
        self.assertIsNone(self.check([item('s%d' % i, 'o', rows) for i in range(20)]))
        why = self.check([item('s%d' % i, 'o', rows) for i in range(21)])
        self.assertTrue(why and why.startswith('config.autosave[20]'), why)

    def test_twenty_one_items(self):
        why = self.check([item('s%d' % i, 'o', 'v') for i in range(21)])
        self.assertTrue(why and why.startswith('config.autosave[20]'), why)

    def test_not_a_list(self):
        self.assertEqual(self.check({'section': 's'}), 'config.autosave must be a list')
        self.assertEqual(self.check('x'), 'config.autosave must be a list')

    def test_validate_reports_the_scenario_id(self):
        tmp = tempfile.mkdtemp(prefix='scn-', dir=KC_WORK)
        self.addCleanup(shutil.rmtree, tmp, True)
        d = copy.deepcopy(self.base)
        d['id'] = 'x1'
        d['config'] = {'kind': 'owner', 'autosave': [item('s', 'o=', 'v')]}
        path = os.path.join(tmp, 'x1.json')
        with open(path, 'w') as f:
            json.dump(d, f)
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            rc = kc_scn.main(['validate', path])
        self.assertEqual(rc, 2)
        self.assertTrue(err.getvalue().startswith('kc_scn: x1: config.autosave[0] '), err.getvalue())


class BuildPi(unittest.TestCase):
    def setUp(self):
        self.pi = os.path.realpath(tempfile.mkdtemp(prefix='pi-', dir=KC_WORK))
        self.addCleanup(shutil.rmtree, self.pi, True)
        open(os.path.join(self.pi, '.kc_noble_home'), 'w').close()
        saved = kc_ref.PI
        kc_ref.PI = self.pi
        self.addCleanup(setattr, kc_ref, 'PI', saved)
        self.tmp = tempfile.mkdtemp(prefix='kcfg-', dir=KC_WORK)
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.items = [item('stepper_x', 'step_pulse_duration', '0.000002'), item('fan', 'hardware_pwm', 'True')]

    def scenario(self, text, autosave=True):
        path = os.path.join(self.tmp, 'cfg.kcfg')
        with open(path, 'w', newline='') as f:
            f.write(text)
        cfg = {'kind': 'file', 'path': os.path.abspath(path)}      # ROOT joined with an absolute path is that path
        if autosave:
            cfg['autosave'] = self.items
        return {'id': 'x1', 'config': cfg}

    def built(self, scn):
        return read_bytes(kc_ref.build_pi('unused', scn))

    def test_appends_after_a_file_without_a_trailing_newline(self):
        got = self.built(self.scenario('[printer]\nx: 1'))
        self.assertEqual(got, ('[printer]\nx: 1' + '\n' + kc_scn.render_autosave(self.items)).encode())

    def test_appends_after_a_file_with_a_trailing_newline(self):
        got = self.built(self.scenario('[printer]\nx: 1\n'))
        self.assertEqual(got, ('[printer]\nx: 1\n' + kc_scn.render_autosave(self.items)).encode())

    def test_without_autosave_the_copy_is_byte_identical(self):
        for text in ('[printer]\nx: 1', '[printer]\nx: 1\n'):
            self.assertEqual(self.built(self.scenario(text, autosave=False)), text.encode())

    def test_the_autosave_key_alone_changes_the_file(self):
        text = '[printer]\nx: 1\n'
        self.assertNotEqual(self.built(self.scenario(text)), self.built(self.scenario(text, autosave=False)))

    def test_an_empty_autosave_list_adds_nothing(self):
        scn = self.scenario('[printer]\nx: 1')
        scn['config']['autosave'] = []
        self.assertEqual(self.built(scn), b'[printer]\nx: 1')


class Corpus(unittest.TestCase):
    def test_list_prints_32_ids_and_c01_to_c04(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = kc_scn.main(['list', SCN])
        ids = out.getvalue().split('\n')
        self.assertEqual((rc, ids.pop()), (0, ''))
        self.assertEqual(len(ids), 32)
        self.assertTrue({'c01', 'c02', 'c03', 'c04'} <= set(ids))


if __name__ == '__main__':
    unittest.main()
