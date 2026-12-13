# SPDX-License-Identifier: GPL-3.0-only
# Tests of kc_ref.py --real-time (the feed schedule, one real run of m01 against its virtual run, the usage rules, the wall-clock limit) and of
# screen.py (screen, divergence as data, harness error, summarize, summarize --committed); contract 5.1, amendments 59, 60, 79. Runs inside
# the noble sandbox (the cwd is the copy root, $KC_WORK and $KC_INPUTS are set):
#   KN --name s2-p0-rtm -- 'python -m unittest discover -s host/tools/kc_ref -p "test_realtime.py"'
import json
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kc_ref  # noqa: E402  (imports Klipper only inside main())
import kc_scn  # noqa: E402

KC_INPUTS = os.environ.get('KC_INPUTS', '/shared/home/hpc/ratos-esp/kc/inputs')
KC_WORK = os.environ.get('KC_WORK', tempfile.gettempdir())
SCN = 'host/test/kc/scenarios'
M01 = os.path.join(SCN, 'm', 'm01.json')
W1 = os.path.join(SCN, 'w', 'w1.json')
KC_REF = os.path.join('host', 'tools', 'kc_ref', 'kc_ref.py')
SCREEN = os.path.join('host', 'tools', 'kc_ref', 'screen.py')
KC_CMP = os.path.join('host', 'tools', 'kc_cmp', 'kc_cmp.py')
SKR2 = os.path.join(KC_INPUTS, 'dict', 'skr2.dict')


def run(*cmd):
    return subprocess.run([sys.executable] + list(cmd), capture_output=True, text=True)


def read_json(path):
    with open(path, encoding='utf-8') as f:
        return json.load(f)


def read_bytes(path):
    with open(path, 'rb') as f:
        return f.read()


class Schedule(unittest.TestCase):
    def test_jitter_draws_are_reproducible(self):
        chunks = [{'at': 0.0, 'gcode': 'a\n'}, {'at': 1.0, 'gcode': 'b\n'}, {'at': 2.0, 'gcode': 'c\n'}]
        a = kc_ref.feed_schedule(chunks, 2.0, 5.0, 30.0, 7)
        self.assertEqual(a, kc_ref.feed_schedule(chunks, 2.0, 5.0, 30.0, 7))
        self.assertEqual(a, sorted(a))
        self.assertEqual(len(a), 4)                                   # three chunk entries, then the EOF entry
        for t, at in zip(a, (0.0, 1.0, 2.0)):
            self.assertTrue(5.0 + at <= t <= 5.0 + at + 0.030, (t, at))
        rng = random.Random(7)                                        # one draw per chunk, in chunk order, none for the EOF
        self.assertEqual(a[:3], [5.0 + at + rng.uniform(0, 30.0) / 1000.0 for at in (0.0, 1.0, 2.0)])
        self.assertEqual(a[3], a[2])                                  # eof_at 2.0 is before the last chunk's jittered entry: EOF stays in order
        self.assertEqual(kc_ref.feed_schedule(chunks, 4.0, 5.0, 30.0, 7)[3], 9.0)
        self.assertNotEqual(a, kc_ref.feed_schedule(chunks, 2.0, 5.0, 30.0, 8))
        self.assertEqual(kc_ref.feed_schedule(chunks, 2.0, 5.0, 0.0, 7), [5.0, 6.0, 7.0, 7.0])    # no jitter: exactly the scenario's times
        # chunks 1 ms apart with 30 ms of jitter: the entries are clamped, never reordered; the EOF is not before the last chunk
        close = [{'at': k * 0.001, 'gcode': 'x\n'} for k in range(50)]
        s = kc_ref.feed_schedule(close, None, 5.0, 30.0, 3)
        self.assertEqual(len(s), 51)
        self.assertEqual(s, sorted(s))
        self.assertEqual(s[-1], s[-2])
        w1 = kc_scn.load(W1)
        s = kc_ref.feed_schedule(w1['chunks'], w1['eof_at'], w1['ready_to_feed'], 30.0, 1)
        self.assertEqual(len(s), 2)                                   # W1 is one chunk: one chunk time, one jitter draw, the EOF
        self.assertEqual(s[0], w1['ready_to_feed'] + w1['chunks'][0]['at'] + random.Random(1).uniform(0, 30.0) / 1000.0)
        self.assertEqual(s[1], s[0])


class RealM01(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.base = os.path.join(KC_WORK, 'out', 'rtm')
        shutil.rmtree(cls.base, ignore_errors=True)
        cls.virt = os.path.join(cls.base, 'virt')
        cls.rv = run(KC_REF, '--scenario', M01, '--out', cls.virt, '--channels', 'm')
        cls.normalise(os.path.join(cls.virt, 'm01'))

    @staticmethod
    def normalise(d):
        r = run(KC_CMP, 'normalise', '--dir', d, '--dict', SKR2)
        assert r.returncode == 0, r.stderr

    def test_real_run_m01(self):
        self.assertEqual(self.rv.returncode, 0, self.rv.stderr[-2000:])
        out = os.path.join(self.base, 'real')
        r = run(KC_REF, '--scenario', M01, '--out', out, '--real-time', '--jitter-ms', '30', '--jitter-seed', '1')
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        d = os.path.join(out, 'm01')
        meta = read_json(os.path.join(d, 'meta.json'))
        self.assertEqual((meta['mode'], meta['end'], meta['jitter_ms'], meta['jitter_seed']), ('real', 'eof_restart', 30.0, 1))
        self.assertIsNone(meta['virtual_end'])
        self.assertGreaterEqual(meta['wall_s'], 5.0)                  # the feed starts at the ready marker and then waits ready_to_feed
        self.assertTrue(os.path.isfile(os.path.join(d, 't.tape.jsonl')))
        self.normalise(d)
        c = run(KC_CMP, 'compare', '--ref', os.path.join(self.virt, 'm01'), '--got', d, '--channels', 'm')
        self.assertEqual(c.returncode, 0, c.stdout[-2000:])
        self.assertEqual(read_json(os.path.join(self.virt, 'm01', 'meta.json'))['mode'], 'virtual')

    def test_screen_writes_json(self):
        out = os.path.join(self.base, 'screen', 'm01')
        r = run(SCREEN, '--scenario', M01, '--ref', os.path.join(self.virt, 'm01'), '--seeds', '1-2', '--jitter-ms', '30', '--out', out)
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        self.assertEqual(r.stdout, 'screen m01 seed 1 class-equal [ok]\nscreen m01 seed 2 class-equal [ok]\n')
        v = read_json(os.path.join(out, 'screen.json'))
        self.assertEqual(v, {'id': 'm01', 'seeds': [1, 2], 'accepted': True, 'divergence': {}})
        self.assertEqual(read_bytes(os.path.join(out, 'screen.json')), b'{"accepted":true,"divergence":{},"id":"m01","seeds":[1,2]}\n')
        for n in (1, 2):
            self.assertEqual(read_json(os.path.join(out, 'seed%d' % n, 'm01', 'meta.json'))['jitter_seed'], n)

    def test_screen_reports_a_divergence_as_data(self):
        ref = os.path.join(self.base, 'mutated')
        shutil.copytree(os.path.join(self.virt, 'm01'), ref)
        with open(os.path.join(ref, 'm.jsonl'), 'rb') as f:
            lines = f.read().split(b'\n')
        self.assertEqual(lines.pop(), b'')
        with open(os.path.join(ref, 'm.jsonl'), 'wb') as f:           # the reference has one record fewer than any real run
            f.write(b''.join(ln + b'\n' for ln in lines[:-1]))
        out = os.path.join(self.base, 'screen', 'mutated')
        r = run(SCREEN, '--scenario', M01, '--ref', ref, '--seeds', '1', '--jitter-ms', '30', '--out', out)
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])           # a divergence is data: exit 0
        m = re.match(r'^screen m01 seed 1 diverges (\S+) at index \d+ \[ok\]\n$', r.stdout)
        self.assertIsNotNone(m, r.stdout)
        self.assertNotIn('[FAIL', r.stdout)
        v = read_json(os.path.join(out, 'screen.json'))
        self.assertFalse(v['accepted'])
        self.assertIn(m.group(1), v['divergence'])
        self.assertEqual(set(v['divergence'].values()), {1})            # one seed, so each failing class counts once


class RealUsage(unittest.TestCase):
    def test_flags_belong_to_their_clock(self):
        out = os.path.join(KC_WORK, 'out', 'rtm-usage')
        for flags in (['--jitter-ms', '10'], ['--jitter-seed', '3'], ['--real-time', '--cost-ms', '1'],
                      ['--real-time', '--cost-per-1000-steps-ms', '1'], ['--real-time', '--feed-rounding', 'ms'],
                      ['--real-time', '--jitter-ms', '-1'], ['--real-time', '--jitter-ms', 'nan']):
            r = run(KC_REF, '--scenario', M01, '--out', out, *flags)
            self.assertEqual(r.returncode, 2, (flags, r.stderr))

    def test_wall_clock_limit_exits_4(self):
        out = os.path.join(KC_WORK, 'out', 'rtm-limit')
        r = run(KC_REF, '--scenario', M01, '--out', out, '--real-time', '--max-virtual-s', '2')
        self.assertEqual(r.returncode, 4, r.stderr[-2000:])
        self.assertIn('wall-clock limit', r.stderr)
        meta = read_json(os.path.join(out, 'm01', 'meta.json'))
        self.assertEqual((meta['mode'], meta['end']), ('real', 'limit'))
        self.assertFalse(os.path.exists(os.path.join(out, 'm01', 'm.jsonl')))

    def test_screen_harness_error_exits_3(self):
        tmp = tempfile.mkdtemp(prefix='rtm-', dir=KC_WORK)
        try:
            ref = os.path.join(tmp, 'ref')
            os.makedirs(ref)
            with open(os.path.join(ref, 'm.jsonl'), 'wb') as f:
                f.write(b'')
            fake = os.path.join(tmp, 'inputs')                      # a dictionary and nothing else: kc_ref refuses to run (exit 2)
            os.makedirs(os.path.join(fake, 'dict'))
            shutil.copyfile(SKR2, os.path.join(fake, 'dict', 'skr2.dict'))
            r = run(SCREEN, '--scenario', M01, '--ref', ref, '--seeds', '1', '--out', os.path.join(tmp, 'out'), '--inputs', fake)
            self.assertEqual(r.returncode, 3, r.stderr)
            self.assertEqual(r.stdout, 'screen m01 seed 1 [FAIL: harness error]\n')
            self.assertFalse(os.path.exists(os.path.join(tmp, 'out', 'screen.json')))
            self.assertEqual(run(SCREEN, '--scenario', M01, '--ref', os.path.join(tmp, 'absent'), '--out', os.path.join(tmp, 'o2')).returncode, 2)
            self.assertEqual(run(SCREEN, '--scenario', M01, '--ref', ref, '--seeds', '0', '--out', os.path.join(tmp, 'o2')).returncode, 2)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)


class Summarize(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix='rtm-sum-', dir=KC_WORK)

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def put(self, *parts, text):
        p = os.path.join(self.tmp, *parts)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'w', encoding='ascii') as f:
            f.write(text)
        return p

    def test_summarize_merges_and_is_deterministic(self):
        screens = os.path.join(self.tmp, 'screens')
        self.put('screens', 'm02', 'screen.json', text=json.dumps({'id': 'm02', 'seeds': [1, 2, 3, 4, 5], 'accepted': False,
                                                                   'divergence': {'S': 3, 'D10': 1}}))
        self.put('screens', 'c00', 'screen.json', text=json.dumps({'id': 'c00', 'seeds': [1, 2, 3, 4, 5], 'accepted': True, 'divergence': {}}))
        os.makedirs(os.path.join(screens, 'm03', 'seed1'))                # a screen that never finished: no screen.json, left out
        outs = []
        for n in (1, 2):
            out = os.path.join(self.tmp, 'acceptance%d.json' % n)
            r = run(SCREEN, 'summarize', '--screens', screens, '--out', out)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertEqual(r.stdout, 'acceptance c00 accepted [ok]\nacceptance m02 excluded [ok]\nacceptance 2 scenarios [ok]\n')
            outs.append(read_bytes(out))
        self.assertEqual(outs[0], outs[1])
        self.assertEqual(outs[0], b'{"c00":{"accepted":true,"divergence":{}},"m02":{"accepted":false,"divergence":{"D10":1,"S":3}}}\n')

    def test_summarize_rejects_a_malformed_screen_json(self):
        self.put('screens', 'm02', 'screen.json', text=json.dumps({'id': 'm02', 'accepted': 'yes', 'divergence': {}}))
        r = run(SCREEN, 'summarize', '--screens', os.path.join(self.tmp, 'screens'), '--out', os.path.join(self.tmp, 'a.json'))
        self.assertEqual(r.returncode, 3, r.stdout)
        self.assertFalse(os.path.exists(os.path.join(self.tmp, 'a.json')))

    def test_summarize_committed(self):
        f = self.put('acceptance.json', text=json.dumps({'w1': {'accepted': True, 'divergence': {}}, 'm05': {'accepted': False, 'divergence': {'S': 2}}}))
        r = run(SCREEN, 'summarize', '--committed', f)
        self.assertEqual((r.returncode, r.stdout), (0, 'committed m05 excluded\ncommitted w1 accepted\n'), r.stderr)


if __name__ == '__main__':
    unittest.main()
