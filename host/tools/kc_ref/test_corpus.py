# SPDX-License-Identifier: GPL-3.0-only
# Test of the committed scenario corpus (contract 4.3, amendments 44, 49, 59): the 32 ids, validation, one kc_ref run of every bare scenario
# and of two W variants, the bare config and kc_ref_all.sh (its --dry-run, which needs no cluster). Runs inside the noble sandbox (the cwd is
# the copy root, $KC_WORK and $KC_INPUTS are set):
#   KN --name s2-p0-corp -- 'python -m unittest discover -s host/tools/kc_ref -p "test_corpus.py"'
import contextlib
import io
import json
import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kc_scn  # noqa: E402

KC_WORK = os.environ.get('KC_WORK', tempfile.gettempdir())
SCN = 'host/test/kc/scenarios'
KC_REF = os.path.join('host', 'tools', 'kc_ref', 'kc_ref.py')
ALL_SH = os.path.join('host', 'tools', 'kc_ref', 'kc_ref_all.sh')
BARE = ['m%02d' % n for n in range(1, 21)]
VARIANTS = ['w1_gap0.02', 'w1_gap0.5', 'w1_gap2.0', 'w1_r2f0.5', 'w1_r2f2.5', 'w1_cost2']
IDS = sorted(['c00', 'c01', 'c02', 'c03', 'c04'] + BARE + ['w1'] + VARIANTS)
SIX = ['m', 'm2', 'k', 's', 'e', 't']
FIVE = ['m', 'k', 's', 'e', 't']


def scenario_path(sid):
    for sub in ('c', 'm', 'w'):
        p = os.path.join(SCN, sub, sid + '.json')
        if os.path.isfile(p):
            return p
    raise AssertionError('no scenario file for %s' % sid)


def read_json(path):
    with open(path, encoding='utf-8') as f:
        return json.load(f)


def jsonl(path):
    with open(path, 'rb') as f:
        return [json.loads(line) for line in f.read().decode('ascii').split('\n') if line]


def run_ref(sid, out, *extra):
    cmd = [sys.executable, KC_REF, '--scenario', scenario_path(sid), '--out', out] + list(extra)
    return subprocess.run(cmd, capture_output=True, text=True)


class CorpusFiles(unittest.TestCase):
    def test_list_prints_the_32_ids_sorted_bytewise(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = kc_scn.main(['list', SCN])
        self.assertEqual(rc, 0)
        ids = out.getvalue().split('\n')
        self.assertEqual(ids.pop(), '')
        self.assertEqual(len(ids), 32)
        self.assertEqual(ids, IDS)
        self.assertEqual(ids, sorted(ids, key=lambda s: s.encode()))

    def test_every_scenario_validates(self):
        for sid in IDS:
            kc_scn.validate(scenario_path(sid))                 # raises ScnError
        err = io.StringIO()
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            rc = kc_scn.main(['validate'] + [scenario_path(s) for s in IDS])
        self.assertEqual((rc, out.getvalue(), err.getvalue()), (0, 'kc_scn: ok (32 scenarios)\n', ''))

    def test_chunk_counts(self):
        for sid in ('w1', 'w1_r2f0.5', 'w1_r2f2.5', 'w1_cost2'):
            self.assertEqual(len(kc_scn.load(scenario_path(sid))['chunks']), 1, sid)
        for sid in ('w1_gap0.02', 'w1_gap0.5', 'w1_gap2.0'):
            self.assertEqual(len(kc_scn.load(scenario_path(sid))['chunks']), 13, sid)

    def test_channels_and_config(self):
        for sid in BARE:
            s = read_json(scenario_path(sid))
            self.assertEqual(s['channels'], FIVE, sid)                       # one MCU: no m2
            self.assertEqual(s['config'], {'kind': 'file', 'path': 'host/test/kc/configs/bare1.kcfg'}, sid)
            self.assertEqual((s['dict'], s['ready_to_feed'], 'rpi_dict' in s), ('skr2', 5.0, False), sid)
            self.assertEqual(s['expect'], {'end': 'error_exit' if sid == 'm20' else 'eof_restart'}, sid)
        for sid in ['c00', 'c01', 'c02', 'c03', 'c04', 'w1'] + VARIANTS:
            self.assertEqual(read_json(scenario_path(sid))['channels'], SIX, sid)

    def test_autosave_scenarios(self):
        item = lambda section, option, value: {'section': section, 'option': option, 'value': value}
        want = {'c01': [item('stepper_x', 'step_pulse_duration', '0.000002')],
                'c02': [item('heater_bed', 'pwm_cycle_time', '0.05')],
                'c03': [item('fan', 'hardware_pwm', 'True'), item('fan', 'cycle_time', '0.0001')],
                'c04': [item('output_pin kc_extra', 'pin', 'PB4')]}
        for sid, items in want.items():
            s = read_json(scenario_path(sid))
            self.assertEqual(s['config'], {'kind': 'owner', 'autosave': items}, sid)
            self.assertEqual(s['expect'], {'end': 'eof_restart'}, sid)
            self.assertEqual((s['ready_to_feed'], s['chunks'], s['eof_at'], s['dict'], s['rpi_dict']), (5.0, [], 0.0, 'skr2', 'linux'), sid)
            self.assertEqual(s['cost'], {'per_command_ms': 0.0, 'per_1000_steps_ms': 0.0}, sid)
            self.assertEqual(list(s), list(read_json(scenario_path('c00'))), sid)        # the keys of c00.json, in its order
            self.assertNotIn('gcode_macro', json.dumps(s).lower(), sid)

    def test_variants_carry_no_class_sizes(self):
        for sid in VARIANTS:
            self.assertEqual(read_json(scenario_path(sid))['expect'], {'end': 'eof_restart'}, sid)
        self.assertIn('class_sizes', read_json(scenario_path('w1'))['expect'])

    def test_gcode_files(self):
        for sid in BARE:
            path = os.path.join(SCN, 'm', sid + '.gcode')
            with open(path, 'rb') as f:
                data = f.read()
            self.assertLess(len(data), 4096, sid)
            self.assertTrue(data.startswith(b'G90\nSET_KINEMATIC_POSITION X=0 Y=0 Z=0\n'), sid)
            self.assertTrue(data.endswith(b'\n'), sid)
        with open(os.path.join(SCN, 'm', 'm12.gcode'), 'rb') as f:
            lines = f.read().decode('ascii').split('\n')[2:-1]
        self.assertEqual(len(lines), 200)
        self.assertEqual(lines[0], 'G1 X0.5 Y0.2 F6000')
        self.assertEqual([l for l in lines[1:] if 'F' in l], [])           # the feed is on the first line only
        self.assertEqual(lines[1], 'G1 X1.0 Y0')
        self.assertEqual(lines[-1], 'G1 X100.0 Y0')

    def test_first_five_keep_their_content(self):
        first = {'m01': 'G1 X50 F3000\n', 'm02': 'G1 X30 Y40 F6000\n', 'm03': 'G1 Z5 F600\n', 'm04': 'M83\nG1 E5 F300\n',
                 'm05': 'M83\nG1 X20 Y10 E1 F3000\n'}
        for sid, body in first.items():
            with open(os.path.join(SCN, 'm', sid + '.gcode'), encoding='ascii') as f:
                self.assertEqual(f.read(), 'G90\nSET_KINEMATIC_POSITION X=0 Y=0 Z=0\n' + body, sid)

    def test_no_macro_text(self):
        for sid in BARE:
            with open(os.path.join(SCN, 'm', sid + '.gcode'), encoding='ascii') as f:
                self.assertNotIn('gcode_macro', f.read().lower(), sid)

    def test_allow_json(self):
        with open(os.path.join('host', 'test', 'kc', 'allow.json'), 'rb') as f:
            self.assertEqual(f.read(), b'{"version":1,"entries":[]}\n')

    def test_bare_config_has_the_required_sections(self):
        with open(os.path.join('host', 'test', 'kc', 'configs', 'bare1.kcfg'), encoding='ascii') as f:
            text = f.read()
        sections = [l.strip() for l in text.split('\n') if l.startswith('[')]
        self.assertEqual(sections, ['[printer]', '[force_move]', '[mcu]', '[stepper_x]', '[stepper_y]', '[stepper_z]', '[extruder]',
                                    '[firmware_retraction]'])
        for want in ('enable_force_move: True', 'min_extrude_temp: 0', 'position_max: 200', 'pressure_advance: 0.05', 'control: watermark',
                     'sensor_type: EPCOS 100K B57560G104F', 'max_z_accel: 200'):
            self.assertIn(want, text)


class RefAllDryRun(unittest.TestCase):
    """kc_ref_all.sh --dry-run lists the jobs without a cluster (srun and ssh exist only on the laptop side)."""

    def run_all(self, *args, env=None):
        e = dict(os.environ)
        e.pop('GATE_PREFIX', None)
        e.update(env or {})
        return subprocess.run(['bash', ALL_SH, SCN, '/shared/home/hpc/ratos-esp/kc/work/s2-p0-dry'] + list(args) + ['--dry-run'],
                              capture_output=True, text=True, env=e)

    def jobs(self, r):
        return [l.split() for l in r.stdout.split('\n') if l.startswith('kc_ref_all: job ')]

    def test_all_32(self):
        r = self.run_all()
        self.assertEqual(r.returncode, 0, r.stderr)
        jobs = self.jobs(r)
        self.assertEqual([j[3] for j in jobs], IDS[:])
        self.assertEqual(r.stdout.split('\n')[-2], 'kc_ref_all: dry run, 32 of 32 scenarios, nothing executed')

    def test_skip_leaves_30_of_32(self):
        r = self.run_all('--skip', 'm01,m02')
        self.assertEqual(r.returncode, 0, r.stderr)
        ids = [j[3] for j in self.jobs(r)]
        self.assertEqual(len(ids), 30)
        self.assertEqual(ids, [s for s in IDS if s not in ('m01', 'm02')])
        self.assertEqual(r.stdout.split('\n')[-2], 'kc_ref_all: dry run, 30 of 32 scenarios, nothing executed')

    def test_job_names_follow_prefix_and_tag(self):
        r = self.run_all('--tag', 'r2', '--skip', 'm01')
        names = {j[3]: j[2] for j in self.jobs(r)}
        self.assertEqual(names['m02'], 's2-p0-ref-m02-r2')
        self.assertEqual(names['w1_gap0.5'], 's2-p0-ref-w1_gap0.5-r2')
        r = self.run_all(env={'GATE_PREFIX': 's2-m-'})
        names = {j[3]: j[2] for j in self.jobs(r)}
        self.assertEqual(names['m20'], 's2-m-ref-m20')
        self.assertFalse([n for n in names.values() if n.startswith('s2-p0-')])

    def test_variant_and_jobs_are_reported(self):
        r = self.run_all('--variant', 'record', '--jobs', '2')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('kc_ref_all: variant record', r.stdout)
        self.assertIn('kc_ref_all: jobs 2', r.stdout)

    def test_usage_errors_exit_2(self):
        for args in (['--jobs', '9'], ['--jobs', '0'], ['--jobs', 'x'], ['--skip', 'm99'], ['--tag', 'a b'], ['--variant', 'bogus'], ['--nope']):
            r = self.run_all(*args)
            self.assertEqual(r.returncode, 2, (args, r.stdout, r.stderr))
            self.assertEqual(self.jobs(r), [], args)
        r = subprocess.run(['bash', ALL_SH, SCN, 'relative/out', '--dry-run'], capture_output=True, text=True)
        self.assertEqual(r.returncode, 2)
        r = subprocess.run(['bash', ALL_SH, SCN], capture_output=True, text=True)
        self.assertEqual(r.returncode, 2)


class BareRuns(unittest.TestCase):
    """One kc_ref run of every bare scenario (m20 is the error scenario) and of two W variants."""

    @classmethod
    def setUpClass(cls):
        cls.base = os.path.join(KC_WORK, 'out', 'corpus')
        cls.runs = {}
        for sid in BARE + ['w1_gap0.5', 'w1_r2f0.5']:
            out = os.path.join(cls.base, sid)
            r = run_ref(sid, out)
            d = os.path.join(out, sid)
            meta = read_json(os.path.join(d, 'meta.json')) if os.path.exists(os.path.join(d, 'meta.json')) else None
            cls.runs[sid] = (r, d, meta)

    def test_m01_to_m19(self):
        for sid in BARE[:19]:
            r, d, meta = self.runs[sid]
            self.assertEqual(r.returncode, 0, '%s: %s' % (sid, r.stderr[-2000:]))
            self.assertEqual(meta['end'], 'eof_restart', sid)
            self.assertGreaterEqual(meta['class_sizes']['C'], 20, sid)
            self.assertGreater(meta['class_sizes'].get('S', 0), 0, sid)
            self.assertFalse(os.path.exists(os.path.join(d, 'm2.jsonl')), sid)             # one MCU
            self.assertEqual(meta['n']['m2'], 0, sid)
            self.assertTrue(os.path.getsize(os.path.join(d, 't.tape.jsonl')) > 0, sid)
            k = os.path.join(d, 'k.jsonl')                          # K is mandatory: a missing file or a `!!` line (a G-code error) fails the scenario
            self.assertTrue(os.path.isfile(k), '%s: no k.jsonl' % sid)
            for rec in jsonl(k):
                self.assertFalse(str(rec.get('text', '')).startswith('!!'), '%s: %r' % (sid, rec))

    def test_m20_is_the_error_exit(self):
        r, d, meta = self.runs['m20']
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        self.assertEqual(meta['end'], 'error_exit')
        self.assertGreater(meta['class_sizes'].get('S', 0), 0)
        self.assertGreater(os.path.getsize(os.path.join(d, 't.tape.jsonl')), 0)
        self.assertFalse(os.path.exists(os.path.join(d, 'm2.jsonl')))

    def test_w_variants_run_and_meet_their_expectation(self):
        for sid in ('w1_gap0.5', 'w1_r2f0.5'):
            r, d, meta = self.runs[sid]
            self.assertEqual(r.returncode, 0, '%s: %s' % (sid, r.stderr[-2000:]))
            self.assertEqual(meta['end'], 'eof_restart', sid)
            self.assertTrue(os.path.exists(os.path.join(d, 'm2.jsonl')), sid)

    def test_cost2_variant_runs_without_inherited_class_sizes(self):
        # a variant may measure other class sizes than W1 (D22 is 3 under cost 0.5) and must still exit 0
        r = run_ref('w1_cost2', os.path.join(self.base, 'cost2'))
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])


if __name__ == '__main__':
    unittest.main()
