# SPDX-License-Identifier: GPL-3.0-only
# End-to-end test of kc_ref.py on scenario W1: three virtual runs, the raw M channels, the tape and the stale-input exit. Runs inside the
# noble sandbox (the cwd is the copy root, $KC_WORK and $KC_INPUTS are set):
#   KN --name s2-p0-w1t -- 'python -m unittest discover -s host/tools/kc_ref -p "test_kc_ref_w1.py"'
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
SCENARIO = 'host/test/kc/scenarios/w/w1.json'
M01 = 'host/test/kc/scenarios/m/m01.json'
BARE_CFG = 'host/test/kc/configs/bare1.kcfg'
HERE = os.path.dirname(os.path.abspath(__file__))
KC_REF = os.path.join('host', 'tools', 'kc_ref', 'kc_ref.py')
VOLATILE = ('wall_s', 'rss_kb', 'blocks', 'drain_waited_ms')
W1_CLASS_SIZES = {'C': 45, 'S': 5124, 'T7': 135, 'T10': 10, 'T13': 10, 'D20': 3, 'D21': 2, 'D22': 2, 'D23': 2, 'D24': 2, 'D25': 2, 'D28': 2}
ROW_COUNTS = {'serialqueue_send': 217, 'trapq_append': 129, 'steppersync_flush': 3118, 'trapq_finalize_moves': 3118,
              'itersolve_generate_steps': 6235, 'serialqueue_alloc': 2, 'serialqueue_alloc_commandqueue': 20}


def run_ref(out, *extra, inputs=None):
    cmd = [sys.executable, KC_REF, '--scenario', SCENARIO, '--out', out] + list(extra)
    if inputs:
        cmd += ['--inputs', inputs]
    return subprocess.run(cmd, capture_output=True, text=True)


def read_bytes(path):
    with open(path, 'rb') as f:
        return f.read()


def read_json(path):
    with open(path, encoding='utf-8') as f:
        return json.load(f)


def jsonl(path):
    with open(path, 'rb') as f:
        return [json.loads(line) for line in f.read().decode('ascii').split('\n') if line]


class W1Case(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.base = os.path.join(KC_WORK, 'out')
        cls.runs = []
        for n in (1, 2, 3):
            out = os.path.join(cls.base, 'r%d' % n)
            r = run_ref(out)
            cls.runs.append((out, os.path.join(out, 'w1'), r))
        cls.r1 = cls.runs[0][2]
        d = cls.runs[0][1]
        cls.meta = read_json(os.path.join(d, 'meta.json'))
        cls.m = jsonl(os.path.join(d, 'm.jsonl'))
        cls.m2 = jsonl(os.path.join(d, 'm2.jsonl'))
        cls.tape = jsonl(os.path.join(d, 't.tape.jsonl'))
        cls.header, cls.rows = cls.tape[0], cls.tape[1:]

    def test_exit_codes_and_files(self):
        for out, d, r in self.runs:
            self.assertEqual(r.returncode, 0, r.stderr[-2000:])
            self.assertEqual(sorted(os.listdir(d)), sorted(['meta.json', 'm.jsonl', 'm2.jsonl', 'k.jsonl', 's.jsonl', 'e.jsonl', 'settings.jsonl',
                                                            'objects.jsonl', 't.tape.jsonl',
                                                            'raw.serial', 'raw.serial-rpi']))
        self.assertNotIn('not built yet', self.r1.stderr)                  # the K, S and E channels are built (Task P0.8)

    def test_meta_run1(self):
        m = self.meta
        self.assertEqual((m['scenario'], m['mode'], m['variant'], m['end']), ('w1', 'virtual', 'base', 'eof_restart'))
        self.assertEqual(m['n'], {'m': 5339, 'm2': 2})
        self.assertEqual(list(m), ['scenario', 'mode', 'klipper', 'python', 'variant', 'cost_ms', 'cost_per_1000_steps_ms', 'ready_to_feed',
                                   'feed_rounding', 'ready_t0', 'end', 'virtual_end', 'n', 'class_sizes', 'blocks', 'jitter_ms', 'jitter_seed',
                                   'wall_s', 'rss_kb', 'drain_waited_ms', 'inputs'])
        self.assertEqual((m['klipper'], m['python']), ('2817b348e23c779b68ae5f27f2b9b9af8cfcf0da', '3.12.3'))
        self.assertEqual((m['cost_ms'], m['cost_per_1000_steps_ms'], m['ready_to_feed'], m['feed_rounding'], m['ready_t0']),
                         (0.0, 0.0, 5.0, 'exact', 0.0))
        self.assertEqual((m['jitter_ms'], m['jitter_seed']), (None, None))
        self.assertEqual(m['class_sizes'], W1_CLASS_SIZES)       # computed in memory by kc_chan from the raw records (P0.4)
        self.assertAlmostEqual(m['virtual_end'], 6.974, places=3)      # F2 8.3: 6.97 s
        self.assertGreater(m['blocks'], 1000)
        self.assertGreater(m['wall_s'], 0.0)
        self.assertGreater(m['rss_kb'], 1000)
        self.assertGreaterEqual(m['drain_waited_ms'], 0)
        self.assertIn('input:dict/skr2.dict', m['inputs'])
        self.assertEqual(len(m['inputs']), len(read_bytes(os.path.join(KC_INPUTS, 'inputs.sha256')).splitlines()))

    def test_m_records(self):
        m, m2 = self.m, self.m2
        self.assertEqual(len(m), 5339)
        self.assertEqual(len(m2), 2)
        self.assertEqual(sum(1 for r in m if r['phase'] == 'C'), 45)
        self.assertEqual((sum(1 for r in m if r['py']), sum(1 for r in m2 if r['py'])), (215, 2))
        for r in m + m2:
            self.assertEqual(list(r), ['i', 'q', 'phase', 'py', 'name', 'bytes', 'args', 'min_clock', 'req_clock', 'notify_id'])
            if not r['py']:
                self.assertIsNone(r['q'])
                self.assertEqual((r['min_clock'], r['req_clock'], r['notify_id']), (None, None, None))
            else:
                self.assertIsInstance(r['q'], int)
                self.assertIsInstance(r['min_clock'], int)
        self.assertEqual([r['i'] for r in m], list(range(5339)))
        self.assertTrue(all(r['phase'] == 'R' for r in m if r['name'] in ('queue_step', 'set_next_step_dir')))

    def test_guard_values(self):
        def one(recs, name, **want):
            hits = [r for r in recs if r['name'] == name and r['phase'] == 'C']
            self.assertEqual(len(hits), 1, name)
            for k, v in want.items():
                self.assertEqual(dict(map(tuple, hits[0]['args']))[k], v)
        one(self.m, 'allocate_oids', count=29)
        one(self.m, 'finalize_config', crc=942140474)
        one(self.m2, 'allocate_oids', count=0)
        one(self.m2, 'finalize_config', crc=3912464276)

    def test_python_ints_above_32_bits_survive(self):
        big = [r for r in self.m if r['py'] and any(isinstance(v, int) and v >= 2 ** 32 for _, v in r['args'])]
        self.assertEqual(len(big), 88)                        # F2 3.4: 26 trsync_start, 26 trsync_set_timeout, 26 endstop_home, 10 queue_digital_out
        self.assertEqual(sum(1 for r in big if r['name'] == 'trsync_start'), 26)

    def test_tape_header_and_counts(self):
        self.assertEqual(list(self.header), ['tape', 'klipper', 'scenario', 'python', 'dict_sha256'])
        self.assertEqual((self.header['tape'], self.header['scenario']), (1, 'w1'))
        self.assertEqual([r['n'] for r in self.rows], list(range(len(self.rows))))
        counts = collections.Counter(r['fn'] for r in self.rows if 'fn' in r)
        for fn, n in ROW_COUNTS.items():
            self.assertEqual(counts[fn], n, fn)
        self.assertEqual(len(counts), 36)
        self.assertNotIn('serialqueue_get_stats', counts)
        self.assertEqual(sum(counts.values()), 15335)

    def test_tape_events(self):
        ev = [(i, r) for i, r in enumerate(self.rows) if 'ev' in r]
        ready = [i for i, r in ev if r['ev'] == 'READY']
        self.assertEqual(len(ready), 1)
        self.assertEqual(sum(1 for r in self.rows[:ready[0]] if r.get('fn') == 'serialqueue_send'), 47)
        drains = [r for _, r in ev if r['ev'] == 'DRAIN']
        self.assertEqual(len(drains), 2)
        for r in drains:
            self.assertEqual(sorted(r), ['ev', 'n', 't'])
        glines = [r for _, r in ev if r['ev'] == 'GLINE']
        self.assertEqual(len(glines), 2452)                   # measured: the 13 input lines plus every macro-produced line
        self.assertEqual([r['i'] for r in glines], list(range(len(glines))))
        self.assertTrue(all(i > ready[0] for i, r in ev if r['ev'] == 'GLINE'))

    def test_tape_serialqueue_send_rows_match_py_records(self):
        sends = [r for r in self.rows if r.get('fn') == 'serialqueue_send']
        py = sorted(r['bytes'] for r in self.m + self.m2 if r['py'])
        self.assertEqual(sorted(bytes(r['a'][2][:r['a'][3]]).hex() for r in sends), py)

    def test_runs_are_deterministic(self):
        d1 = self.runs[0][1]
        t1 = read_bytes(os.path.join(d1, 't.tape.jsonl'))
        m1 = {k: v for k, v in read_json(os.path.join(d1, 'meta.json')).items() if k not in VOLATILE}
        for _, d, r in self.runs[1:]:
            self.assertEqual(r.returncode, 0, r.stderr[-2000:])
            self.assertEqual(read_bytes(os.path.join(d, 't.tape.jsonl')), t1)
            self.assertEqual({k: v for k, v in read_json(os.path.join(d, 'meta.json')).items() if k not in VOLATILE}, m1)

    def test_every_class_of_w1_has_the_reference_size(self):
        names = collections.Counter(r['name'] for r in self.m if r['phase'] == 'R')
        self.assertEqual((names['queue_step'], names['set_next_step_dir']), (5017, 107))
        self.assertEqual(sum(1 for r in self.m if r['name'] in ('trsync_start', 'trsync_set_timeout', 'stepper_stop_on_trigger', 'endstop_home')
                             and r['phase'] == 'R'), 135 + 10 + 10)


class UsageCase(unittest.TestCase):
    def test_bad_variant_and_rounding_exit_2(self):          # the variants run in test_variants.py (P0.10); --real-time is P0.9
        out = os.path.join(KC_WORK, 'out', 'usage')
        self.assertEqual(run_ref(out, '--variant', 'nonsense').returncode, 2)
        self.assertEqual(run_ref(out, '--feed-rounding', 'sometimes').returncode, 2)

    def test_cost_per_1000_steps_flag_is_refused(self):
        out = os.path.join(KC_WORK, 'out', 'cost1000')
        shutil.rmtree(out, ignore_errors=True)
        r = run_ref(out, '--cost-per-1000-steps-ms', '1')
        self.assertEqual(r.returncode, 2, r.stderr[-2000:])
        self.assertIn('kc_ref: --cost-per-1000-steps-ms must be 0 (inert, amendment 90)', r.stderr)
        self.assertFalse(os.path.exists(out))
        r = run_ref(out, '--real-time', '--cost-per-1000-steps-ms', '1')            # the inert knob is named before the clock mismatch
        self.assertEqual(r.returncode, 2, r.stderr[-2000:])
        self.assertIn('--cost-per-1000-steps-ms must be 0 (inert, amendment 90)', r.stderr)
        self.assertFalse(os.path.exists(out))

    def test_pi_only(self):
        cmd = [sys.executable, KC_REF, '--scenario', M01, '--pi-only']
        r = subprocess.run(cmd, capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        self.assertEqual(r.stdout, 'kc_ref: private home built for m01\n')
        self.assertEqual(read_bytes('/home/pi/printer_data/config/printer.cfg'), read_bytes(BARE_CFG))
        r = subprocess.run(cmd + ['--out', os.path.join(KC_WORK, 'out', 'pionly')], capture_output=True, text=True)
        self.assertEqual(r.returncode, 2, r.stderr[-2000:])
        self.assertIn('kc_ref: --pi-only takes no --out', r.stderr)
        self.assertFalse(os.path.exists(os.path.join(KC_WORK, 'out', 'pionly')))

    def test_out_is_required_without_pi_only(self):
        r = subprocess.run([sys.executable, KC_REF, '--scenario', M01], capture_output=True, text=True)
        self.assertEqual(r.returncode, 2, r.stderr[-2000:])
        self.assertIn('kc_ref: --out is required', r.stderr)

    def pi_dir(self, marker, stale):
        sys.path.insert(0, HERE)
        import kc_ref
        import kc_scn
        pi = os.path.realpath(tempfile.mkdtemp(prefix='pi-', dir=KC_WORK))
        self.addCleanup(shutil.rmtree, pi, True)
        with open(os.path.join(pi, 'keep.txt'), 'w') as f:
            f.write('keep')
        if marker:
            open(os.path.join(pi, '.kc_noble_home'), 'w').close()
        if stale:
            os.makedirs(os.path.join(pi, 'stale', 'deeper'))
        saved = kc_ref.PI
        kc_ref.PI = pi
        self.addCleanup(setattr, kc_ref, 'PI', saved)
        return kc_ref, kc_scn.load(M01), pi

    def test_build_pi_refuses_a_home_without_the_marker(self):
        kc_ref, scn, pi = self.pi_dir(marker=False, stale=False)
        with self.assertRaises(kc_ref.UsageError) as cm:
            kc_ref.build_pi(KC_INPUTS, scn)
        self.assertIn('/home/pi is not the private home of a kc_noble job', str(cm.exception))
        self.assertTrue(os.path.isfile(os.path.join(pi, 'keep.txt')))
        self.assertFalse(os.path.exists(os.path.join(pi, 'printer_data')))

    def test_build_pi_keeps_the_marker(self):
        kc_ref, scn, pi = self.pi_dir(marker=True, stale=True)
        cfg = kc_ref.build_pi(KC_INPUTS, scn)
        self.assertTrue(os.path.isfile(os.path.join(pi, '.kc_noble_home')))
        self.assertFalse(os.path.exists(os.path.join(pi, 'stale')))
        self.assertFalse(os.path.exists(os.path.join(pi, 'keep.txt')))
        self.assertEqual(cfg, os.path.join(pi, 'printer_data', 'config', 'printer.cfg'))
        self.assertTrue(os.path.isfile(cfg))

    def test_missing_scenario_exits_2(self):
        r = subprocess.run([sys.executable, KC_REF, '--scenario', 'host/test/kc/scenarios/w/nope.json', '--out', os.path.join(KC_WORK, 'out', 'usage')],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 2)

    def test_limit_exits_4(self):
        out = os.path.join(KC_WORK, 'out', 'limit')
        r = run_ref(out, '--max-virtual-s', '1.0')
        self.assertEqual(r.returncode, 4, r.stderr[-2000:])
        self.assertIn('virtual-time limit', r.stderr)
        meta = read_json(os.path.join(out, 'w1', 'meta.json'))
        self.assertEqual(meta['end'], 'limit')
        self.assertFalse(os.path.exists(os.path.join(out, 'w1', 'm.jsonl')))

    def test_expect_mismatch_exits_3(self):
        tmp = tempfile.mkdtemp(prefix='scn-', dir=KC_WORK)
        try:
            scn = read_json(SCENARIO)
            scn['expect'] = {'end': 'error_exit'}
            shutil.copyfile('host/test/kc/scenarios/w/w1.gcode', os.path.join(tmp, 'w1.gcode'))
            with open(os.path.join(tmp, 'w1.json'), 'w') as f:
                json.dump(scn, f)
            out = os.path.join(KC_WORK, 'out', 'expect')
            cmd = [sys.executable, KC_REF, '--scenario', os.path.join(tmp, 'w1.json'), '--out', out]
            r = subprocess.run(cmd, capture_output=True, text=True)
            self.assertEqual(r.returncode, 3, r.stderr[-2000:])
            self.assertIn("expect.end is 'error_exit' but the run ended 'eof_restart'", r.stderr)
            self.assertTrue(os.path.exists(os.path.join(out, 'w1', 'm.jsonl')))      # the channels stay for inspection
        finally:
            shutil.rmtree(tmp, ignore_errors=True)

    def test_expect_class_sizes_mismatch_exits_3(self):
        tmp = tempfile.mkdtemp(prefix='scn-', dir=KC_WORK)
        try:
            shutil.copyfile('host/test/kc/scenarios/w/w1.gcode', os.path.join(tmp, 'w1.gcode'))
            for n, (sizes, want) in enumerate((({'C': 45, 'S': 5123}, 'expect.class_sizes mismatch: S want 5123 got 5124'),
                                               ({'T7': 135, 'D99': 1}, 'expect.class_sizes mismatch: D99 want 1 got 0'))):
                scn = read_json(SCENARIO)
                scn['expect']['class_sizes'] = sizes
                with open(os.path.join(tmp, 'w1.json'), 'w') as f:
                    json.dump(scn, f)
                out = os.path.join(KC_WORK, 'out', 'sizes%d' % n)
                r = subprocess.run([sys.executable, KC_REF, '--scenario', os.path.join(tmp, 'w1.json'), '--out', out],
                                   capture_output=True, text=True)
                self.assertEqual(r.returncode, 3, r.stderr[-2000:])
                self.assertIn('kc_ref: ' + want, r.stderr)
                self.assertEqual(read_json(os.path.join(out, 'w1', 'meta.json'))['class_sizes'], W1_CLASS_SIZES)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)

    def test_channels_flag_selects_the_files(self):
        out = os.path.join(KC_WORK, 'out', 'chan')
        r = run_ref(out, '--channels', 'm')
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        self.assertNotIn('not built yet', r.stderr)
        self.assertEqual(sorted(os.listdir(os.path.join(out, 'w1'))), ['m.jsonl', 'meta.json', 'raw.serial', 'raw.serial-rpi'])
        r = run_ref(out, '--channels', 'm,bogus')
        self.assertEqual(r.returncode, 2)

    def test_flags_override_the_scenario_and_are_recorded(self):
        # the timing flags change the experiment, and with them the D class of W1 (D22 3 instead of 2): the committed class_sizes
        # expectation would trip (exit 3), so this run uses a copy of the scenario without it
        tmp = tempfile.mkdtemp(prefix='scn-', dir=KC_WORK)
        try:
            shutil.copyfile('host/test/kc/scenarios/w/w1.gcode', os.path.join(tmp, 'w1.gcode'))
            scn = read_json(SCENARIO)
            del scn['expect']['class_sizes']
            with open(os.path.join(tmp, 'w1.json'), 'w') as f:
                json.dump(scn, f)
            out = os.path.join(KC_WORK, 'out', 'flags')
            r = subprocess.run([sys.executable, KC_REF, '--scenario', os.path.join(tmp, 'w1.json'), '--out', out, '--cost-ms', '0.5',
                                '--ready-to-feed', '4.0', '--feed-rounding', 'ms', '--channels', 'm,t'], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
        meta = read_json(os.path.join(out, 'w1', 'meta.json'))
        self.assertEqual((meta['cost_ms'], meta['ready_to_feed'], meta['feed_rounding']), (0.5, 4.0, 'ms'))
        self.assertGreater(meta['virtual_end'], 4.0)

    def test_stale_input_exits_5(self):
        tmp = tempfile.mkdtemp(prefix='stale-', dir=KC_WORK)
        try:
            for name in os.listdir(KC_INPUTS):
                if name != 'dict':
                    os.symlink(os.path.join(KC_INPUTS, name), os.path.join(tmp, name))
            os.mkdir(os.path.join(tmp, 'dict'))
            os.symlink(os.path.join(KC_INPUTS, 'dict', 'linux.dict'), os.path.join(tmp, 'dict', 'linux.dict'))
            with open(os.path.join(KC_INPUTS, 'dict', 'skr2.dict'), 'rb') as f:
                data = f.read()
            with open(os.path.join(tmp, 'dict', 'skr2.dict'), 'wb') as f:
                f.write(data + b' ')
            out = os.path.join(KC_WORK, 'out', 'stale')
            shutil.rmtree(out, ignore_errors=True)
            r = run_ref(out, inputs=tmp)
            self.assertEqual(r.returncode, 5, r.stderr[-2000:])
            self.assertIn('STALE input:dict/skr2.dict', r.stderr)
            self.assertNotIn('STALE input:dict/linux.dict', r.stderr)
            self.assertFalse(os.path.exists(os.path.join(out, 'w1', 'meta.json')))
        finally:
            shutil.rmtree(tmp, ignore_errors=True)


if __name__ == '__main__':
    unittest.main()
