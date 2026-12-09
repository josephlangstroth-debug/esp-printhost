# SPDX-License-Identifier: GPL-3.0-only
# Test of the committed scenario corpus (contract 4.3, amendments 44, 49, 59; plan 3 contract 6 and T0.8): the 74 ids, validation, the 42 plan 3
# scenarios and their five configs, one kc_ref run of every bare scenario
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
NEW_M = ['m%02d' % n for n in range(21, 41)]
NEW_H = ['h%02d' % n for n in range(1, 11)]
NEW_P = ['p%02d' % n for n in range(1, 13)]
NEW = NEW_M + NEW_H + NEW_P
IDS = sorted(['c00', 'c01', 'c02', 'c03', 'c04'] + BARE + ['w1'] + VARIANTS + NEW_M + NEW_H + NEW_P)
SIX = ['m', 'm2', 'k', 's', 'e', 't']
FIVE = ['m', 'k', 's', 'e', 't']
CONFIGS = os.path.join('host', 'test', 'kc', 'configs')
# the config of every plan 3 id (contract 6.1); an id that is not listed runs on bare1.kcfg
CONFIG_OF = dict([('m22', 'bare_pa0.kcfg'), ('m38', 'bare_shaper.kcfg'), ('h05', 'bare_hmax.kcfg')]
                 + [(s, 'bare_probe.kcfg') for s in ('h07', 'h08', 'h09', 'h10')] + [(s, 'bare_mesh.kcfg') for s in NEW_P])
ERROR_IDS = ('m24', 'm25', 'm26', 'm27', 'h06', 'h10')            # expect.end error_exit; the other 36 new ids end eof_restart
AUTOSAVE_IDS = ('h04', 'p07', 'p08', 'p09', 'p11')                 # the new ids that carry config.autosave (p12 none: Q1 with-trig)
# the never-list of contract 5.6 as T0.8 applies it to the corpus (the H commands G28, QUERY_ENDSTOPS, M119 and m38's SET_INPUT_SHAPER are
# the corpus's own: contract 9 T0.8 item 3)
NEVER = ('M104', 'M109', 'M105', 'M112', 'RESTART', 'FIRMWARE_RESTART', 'SAVE_CONFIG', 'TURN_OFF_HEATERS', 'TEMPERATURE_WAIT', 'QUERY_ADC',
         'PID_CALIBRATE', 'SET_HEATER_TEMPERATURE', 'TUNING_TOWER', 'MANUAL_PROBE', 'Z_ENDSTOP_CALIBRATE', 'Z_OFFSET_APPLY_ENDSTOP')
# the differences of contract 6.1 per config: (section, option, bare1 value, new value), None meaning absent; option None is a whole added
# empty section
DIFFS = {
    'bare_pa0.kcfg': [('extruder', 'pressure_advance', '0.05', '0')],
    'bare_shaper.kcfg': [('input_shaper', None, None, None)],
    'bare_hmax.kcfg': [('stepper_x', 'position_endstop', '0', '200'), ('stepper_x', 'homing_retract_dist', None, '8'),
                       ('stepper_x', 'second_homing_speed', None, '20'), ('stepper_y', 'homing_retract_dist', None, '0')],
    'bare_probe.kcfg': [('probe', 'pin', None, '^PA3'), ('probe', 'x_offset', None, '-20'), ('probe', 'y_offset', None, '-10'),
                        ('probe', 'z_offset', None, '1.5'), ('probe', 'speed', None, '5'), ('probe', 'lift_speed', None, '20'),
                        ('probe', 'samples', None, '1'), ('stepper_z', 'endstop_pin', '^PA2', 'probe:z_virtual_endstop'),
                        ('stepper_z', 'position_endstop', '0', None), ('stepper_z', 'position_min', '0', '-5')],
    'bare_mesh.kcfg': [('probe', 'pin', None, '^PA3'), ('probe', 'x_offset', None, '-20'), ('probe', 'y_offset', None, '-10'),
                       ('probe', 'z_offset', None, '1.2'), ('probe', 'speed', None, '15'), ('probe', 'lift_speed', None, '50'),
                       ('bed_mesh', 'speed', None, '200'), ('bed_mesh', 'horizontal_move_z', None, '5'), ('bed_mesh', 'mesh_min', None, '20, 20'),
                       ('bed_mesh', 'mesh_max', None, '180, 180'), ('bed_mesh', 'probe_count', None, '5, 5'), ('skew_correction', None, None, None),
                       ('exclude_object', None, None, None)],
}


def scenario_path(sid):
    for sub in ('c', 'm', 'w', 'h', 'p'):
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


def gcode_of(sid):
    with open(os.path.join(SCN, sid[0], sid + '.gcode'), 'rb') as f:
        return f.read()


def parse_kcfg(name):
    """{section: {option: value}} of a config file: comment and blank lines dropped, `key: value` split at the first colon."""
    with open(os.path.join(CONFIGS, name), encoding='ascii') as f:
        text = f.read()
    secs, cur = {}, None
    for raw in text.split('\n'):
        line = raw.strip()
        if not line or line.startswith('#'):
            continue
        if line.startswith('['):
            assert line.endswith(']') and line[1:-1] not in secs, (name, line)
            cur = line[1:-1]
            secs[cur] = {}
            continue
        key, sep, value = line.partition(':')
        assert sep and cur is not None and key.strip() not in secs[cur], (name, line)
        secs[cur][key.strip()] = value.strip()
    return secs


def run_ref(sid, out, *extra):
    cmd = [sys.executable, KC_REF, '--scenario', scenario_path(sid), '--out', out] + list(extra)
    return subprocess.run(cmd, capture_output=True, text=True)


class CorpusFiles(unittest.TestCase):
    def test_list_prints_the_74_ids_sorted_bytewise(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = kc_scn.main(['list', SCN])
        self.assertEqual(rc, 0)
        ids = out.getvalue().split('\n')
        self.assertEqual(ids.pop(), '')
        self.assertEqual(len(ids), 74)
        self.assertEqual(ids, IDS)
        self.assertEqual(ids, sorted(ids, key=lambda s: s.encode()))

    def test_every_scenario_validates(self):
        for sid in IDS:
            kc_scn.validate(scenario_path(sid))                 # raises ScnError
        err = io.StringIO()
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            rc = kc_scn.main(['validate'] + [scenario_path(s) for s in IDS])
        self.assertEqual((rc, out.getvalue(), err.getvalue()), (0, 'kc_scn: ok (74 scenarios)\n', ''))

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


class NewScenarios(unittest.TestCase):
    """The 42 plan 3 scenarios and the five configs (contract 6, 9 T0.8)."""

    def test_new_ids_name_their_config(self):
        for sid in NEW:
            cfg = read_json(scenario_path(sid))['config']
            self.assertEqual((cfg['kind'], cfg['path']), ('file', 'host/test/kc/configs/' + CONFIG_OF.get(sid, 'bare1.kcfg')), sid)

    def test_new_scenarios_shape(self):
        base = list(read_json(scenario_path('m01')))                        # the keys of m01.json, in its order
        for sid in NEW:
            s = read_json(scenario_path(sid))
            self.assertEqual(list(s), base + (['probe_surface'] if sid in NEW_P else []), sid)
            self.assertEqual(s['id'], sid)
            self.assertTrue(s['title'] and '\n' not in s['title'], sid)
            self.assertEqual(s['chunks'], [{'at': 0.0, 'file': sid + '.gcode'}], sid)
            self.assertEqual(s['channels'], FIVE, sid)
            self.assertEqual((s['dict'], s['ready_to_feed'], s['eof_at'], 'rpi_dict' in s), ('skr2', 5.0, 0.0, False), sid)
            self.assertEqual(s['cost'], {'per_command_ms': 0.0, 'per_1000_steps_ms': 0.0}, sid)
            self.assertEqual(s['expect'], {'end': 'error_exit' if sid in ERROR_IDS else 'eof_restart'}, sid)
            self.assertEqual(list(s['config']), ['kind', 'path'] + (['autosave'] if sid in AUTOSAVE_IDS else []), sid)
            kc_scn.validate(scenario_path(sid))                                # raises ScnError
        self.assertEqual(sum(1 for sid in NEW if sid not in ERROR_IDS), 36)

    def test_probe_surface_only_on_p(self):
        for sid in NEW:
            s = read_json(scenario_path(sid))
            if sid in NEW_P:
                self.assertIsNone(kc_scn._check_surface(s['probe_surface']), sid)
            else:
                self.assertNotIn('probe_surface', s, sid)

    def test_new_gcode_files(self):
        for sid in NEW:
            data = gcode_of(sid)
            self.assertLess(len(data), 4096, sid)
            self.assertTrue(data.endswith(b'\n'), sid)
            self.assertTrue(data.startswith(b'G90\n'), sid)
            text = data.decode('ascii')
            words = [ln.split()[0].upper() for ln in text.split('\n') if ln.split()]
            self.assertEqual([w for w in words if w in NEVER], [], sid)
            self.assertNotIn('gcode_macro', text.lower(), sid)

    def test_preambles(self):
        for sid in NEW_P:
            self.assertEqual(gcode_of(sid).split(b'\n')[1], b'SET_KINEMATIC_POSITION X=100 Y=100 Z=10', sid)
        for sid in NEW_M:
            if sid not in ('m21', 'm23', 'm24'):
                self.assertEqual(gcode_of(sid).split(b'\n')[1], b'SET_KINEMATIC_POSITION X=0 Y=0 Z=0', sid)
        self.assertEqual(gcode_of('m21'), b'G90\n')
        self.assertEqual(gcode_of('m23'), b'G90\nM83\nG1 E5 F300\nG1 E-2 F1200\n')
        for sid in NEW_H:
            self.assertEqual(b'SET_KINEMATIC_POSITION' in gcode_of(sid), sid == 'h03', sid)

    def test_p12_is_the_with_trig_form(self):
        # Q1 is with-trig (plan 3 contract entry 146): the three trig lines follow the mesh calibration, no autosave skew profile is loaded
        lines = gcode_of('p12').split(b'\n')
        want = [b'BED_MESH_CALIBRATE PROFILE=cal ALGORITHM=bicubic',
                b'SET_SKEW XY=141.4,141.5,100.1 XZ=141.3,141.4,100 YZ=141.5,141.3,100',
                b'GET_CURRENT_SKEW',
                b'CALC_MEASURED_SKEW AC=141.4 BD=141.5 AD=100.1']
        at = [lines.index(w) if w in lines else -1 for w in want]
        self.assertNotIn(-1, at, at)
        self.assertTrue(all(a < b for a, b in zip(at, at[1:])), at)
        self.assertNotIn(b'SKEW_PROFILE LOAD=sk0', lines)
        autosave = read_json(scenario_path('p12'))['config'].get('autosave', [])
        self.assertEqual([i for i in autosave if i['section'].startswith('skew_correction')], [])

    def test_configs_differ_by_the_table(self):
        bare = parse_kcfg('bare1.kcfg')
        for name, rows in DIFFS.items():
            secs = parse_kcfg(name)
            added = []
            for section, option, old, new in rows:
                if option is None:                                             # a whole added empty section
                    self.assertEqual(secs.pop(section, None), {}, (name, section))
                    continue
                self.assertEqual(secs.get(section, {}).get(option), new, (name, section, option))
                if section not in bare and section not in added:
                    added.append(section)
                if old is None:
                    secs[section].pop(option, None)
                else:
                    secs[section][option] = old
            for section in added:
                self.assertEqual(secs.pop(section, None), {}, (name, section))   # every option of an added section is in the table
            self.assertEqual(secs, bare, name)

    def test_bare_mesh_reserves_options(self):
        mesh = parse_kcfg('bare_mesh.kcfg')['bed_mesh']
        for opt in ('mesh_pps', 'algorithm', 'tension', 'fade_start', 'fade_end', 'fade_target', 'split_delta_z', 'move_check_distance',
                    'zero_reference_position'):
            self.assertNotIn(opt, mesh)
        self.assertEqual([o for o in mesh if o.startswith('faulty_region_')], [])
        probe = parse_kcfg('bare_probe.kcfg')
        self.assertNotIn('homing_retract_dist', probe['stepper_z'])
        self.assertNotIn('second_homing_speed', probe['stepper_z'])
        self.assertNotIn('bed_mesh', probe)

    def test_configs_have_no_marker_words(self):
        words = ('gcode_macro ' 'RatOS', 'RATOS' '_', 'PRIME' '_BLOB')       # plan 2 contract rule 4, built from adjacent literals
        names = sorted(os.listdir(CONFIGS))
        self.assertEqual(names, ['bare1.kcfg', 'bare_hmax.kcfg', 'bare_mesh.kcfg', 'bare_pa0.kcfg', 'bare_probe.kcfg', 'bare_shaper.kcfg'])
        for name in names:
            with open(os.path.join(CONFIGS, name), encoding='ascii') as f:
                text = f.read()
            self.assertEqual([w for w in words if w in text], [], name)

    def test_fuzz_surface_scenarios_validate(self):
        import kc_fuzz_surf
        with tempfile.TemporaryDirectory(prefix='corpus-fs-', dir=KC_WORK) as tmp:
            for seed in range(1, 6):
                sid = kc_fuzz_surf.write_program(seed, tmp)
                kc_scn.validate(os.path.join(tmp, sid + '.json'))             # the real bare_mesh.kcfg: raises ScnError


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

    def test_all_74(self):
        r = self.run_all()
        self.assertEqual(r.returncode, 0, r.stderr)
        jobs = self.jobs(r)
        self.assertEqual([j[3] for j in jobs], IDS[:])
        self.assertEqual(r.stdout.split('\n')[-2], 'kc_ref_all: dry run, 74 of 74 scenarios, nothing executed')

    def test_skip_leaves_72_of_74(self):
        r = self.run_all('--skip', 'm01,m02')
        self.assertEqual(r.returncode, 0, r.stderr)
        ids = [j[3] for j in self.jobs(r)]
        self.assertEqual(len(ids), 72)
        self.assertEqual(ids, [s for s in IDS if s not in ('m01', 'm02')])
        self.assertEqual(r.stdout.split('\n')[-2], 'kc_ref_all: dry run, 72 of 74 scenarios, nothing executed')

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
