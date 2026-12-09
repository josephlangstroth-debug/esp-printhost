# SPDX-License-Identifier: GPL-3.0-only
# Test of kc_fuzz_surf.py, the surface fuzz family of G7 (contract 5.6, D4, D26): the command line, determinism, the kept-seed list, the
# scenario files, and an independent check of every program against the surface domain (probe points, mesh distances, fade, moves). No
# Klipper runs. Runs inside the noble sandbox (the cwd is the copy root):
#   KN --name s2-p4-base-t04-fuzz_surf --cpus 2 --time 25 -- 'python -m unittest discover -s host/tools/kc_ref -p "test_fuzz_surf.py"'
import contextlib
import io
import json
import math
import os
import shutil
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kc_fuzz_surf as gen  # noqa: E402
import kc_scn  # noqa: E402
import surface  # noqa: E402

NEVER = set('M104 M109 M105 M112 RESTART FIRMWARE_RESTART SAVE_CONFIG TURN_OFF_HEATERS TEMPERATURE_WAIT QUERY_ADC PID_CALIBRATE '
            'SET_HEATER_TEMPERATURE TUNING_TOWER MANUAL_PROBE Z_ENDSTOP_CALIBRATE Z_OFFSET_APPLY_ENDSTOP'.split())
HEADER = ['G90', 'SET_KINEMATIC_POSITION X=100 Y=100 Z=10']
OPS = {'BED_MESH_PROFILE', 'BED_MESH_OFFSET', 'BED_MESH_CLEAR'}
OFFSETS = (-20.0, -10.0)
BARE1 = 'host/test/kc/configs/bare1.kcfg'


def run(argv):
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        rc = gen.main(argv)
    return rc, out.getvalue(), err.getvalue()


def params(line):
    return dict(t.split('=', 1) for t in line.split()[1:])


def pair(text):
    a, b = text.split(',')
    return float(a), float(b)


def probe_points(cnt, lo, hi):
    """The probe points of bed_mesh.ProbeManager.generate_points (rectangular bed), written out again; (x_dist, y_dist, points)."""
    xd = math.floor((hi[0] - lo[0]) / (cnt[0] - 1) * 100) / 100
    yd = math.floor((hi[1] - lo[1]) / (cnt[1] - 1) * 100) / 100
    right = lo[0] + xd * (cnt[0] - 1)
    pts, y = [], lo[1]
    for row in range(cnt[1]):
        xs = [lo[0] + j * xd for j in range(cnt[0])] if row % 2 == 0 else [right - j * xd for j in range(cnt[0])]
        pts.extend((x, y) for x in xs)
        y += yd
    return xd, yd, pts


class Cli(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix='fs-', dir=os.environ.get('KC_WORK'))
        self.addCleanup(shutil.rmtree, self.tmp, True)

    def test_check(self):
        self.assertEqual(run(['--check']), (0, 'kc_fuzz_surf: ok (1000 seeds)\n', ''))

    def test_program_is_deterministic(self):
        for s in (1, 2, 5, 999, 1000):
            self.assertEqual(gen.program(s), gen.program(s), s)

    def test_kept_seeds(self):
        want = [s for s in range(1, gen.PROGRAMS + len(gen.DROPPED_SEEDS) + 1) if s not in gen.DROPPED_SEEDS][:gen.PROGRAMS]
        self.assertEqual(gen.PROGRAMS, 1000)
        self.assertEqual(gen.kept_seeds(), want)
        self.assertEqual(len(want), 1000)

    def test_list_seeds_and_dropped(self):
        self.assertEqual(run(['--list-seeds']), (0, ''.join('%d\n' % s for s in gen.kept_seeds()), ''))
        self.assertEqual(run(['--list-dropped']), (0, ''.join('%d\n' % s for s in sorted(gen.DROPPED_SEEDS)), ''))

    def test_seeds_index_the_kept_list(self):
        rc, out, err = run(['--seeds', '3-4', '--out', self.tmp])
        self.assertEqual((rc, err), (0, ''))
        ids = ['fs%04d' % s for s in gen.kept_seeds()[2:4]]
        self.assertEqual(sorted(os.listdir(self.tmp)), sorted(i + ext for i in ids for ext in ('.json', '.gcode')))
        for i, s in zip(ids, gen.kept_seeds()[2:4]):
            scn, text = gen.program(s)
            with open(os.path.join(self.tmp, i + '.json'), encoding='ascii') as f:
                self.assertEqual(f.read(), json.dumps(scn, indent=2) + '\n')
            with open(os.path.join(self.tmp, i + '.gcode'), 'rb') as f:
                self.assertEqual(f.read(), text.encode('ascii'))

    def test_raw_seeds_ignore_the_dropped_list(self):
        rc, out, err = run(['--raw-seeds', '1-2', '--out', self.tmp])
        self.assertEqual((rc, err), (0, ''))
        self.assertEqual(sorted(os.listdir(self.tmp)), ['fs0001.gcode', 'fs0001.json', 'fs0002.gcode', 'fs0002.json'])

    def test_usage(self):
        for argv in (['--nope'], [], ['--raw-seeds', '1-2'], ['--seeds', '0-2', '--out', self.tmp], ['--seeds', '1-1001', '--out', self.tmp],
                     ['--list-dropped', '--out', self.tmp]):
            self.assertEqual(run(argv)[0], 2, argv)

    def test_scenario_files_validate(self):
        # bare_mesh.kcfg arrives in T0.8 (which adds the real validation to test_corpus.py): a copy on bare1.kcfg is validated here
        for s in gen.kept_seeds()[:20]:
            sid = gen.write_program(s, self.tmp)
            scn = gen.program(s)[0]
            want = {'id': sid, 'title': 'fuzz surfaces %d' % s, 'dict': 'skr2', 'ready_to_feed': 5.0,
                    'chunks': [{'at': 0.0, 'file': sid + '.gcode'}], 'eof_at': 0.0,
                    'cost': {'per_command_ms': 0.0, 'per_1000_steps_ms': 0.0}, 'channels': ['m', 'k', 's', 'e', 't'],
                    'expect': {'end': 'eof_restart'}}
            self.assertEqual({k: v for k, v in scn.items() if k not in ('config', 'probe_surface')}, want)
            self.assertEqual((scn['config']['kind'], scn['config']['path']), ('file', 'host/test/kc/configs/bare_mesh.kcfg'))
            path = os.path.join(self.tmp, sid + '.json')
            with open(path, encoding='ascii') as f:
                d = json.load(f)
            d['config']['path'] = BARE1
            with open(path, 'w', encoding='ascii') as f:
                json.dump(d, f)
            kc_scn.validate(path)                                       # raises ScnError


class Domain(unittest.TestCase):
    def test_every_program(self):
        for s in gen.kept_seeds():
            scn, text = gen.program(s)
            text.encode('ascii')
            self.assertTrue(text.endswith('\n'), s)
            self.assertLess(len(text.encode('ascii')), 4096, s)
            self.assertEqual({w for line in text.split('\n') for w in line.replace('=', ' ').split()} & NEVER, set(), s)
            self.check(s, scn, text.split('\n')[:-1])

    def check(self, s, scn, lines):
        self.assertEqual(lines[:2], HEADER, s)
        self.assertTrue(lines[2].startswith('BED_MESH_CALIBRATE PROFILE='), s)
        p = params(lines[2])
        cnt = pair(p['PROBE_COUNT'])
        pps = pair(p['MESH_PPS'])
        self.assertTrue(all(c in (3, 4, 5, 6) for c in cnt), (s, cnt))
        self.assertTrue(all(v in (0, 1, 2, 3) for v in pps), (s, pps))
        self.assertIn(p['ALGORITHM'], ('lagrange', 'bicubic'), s)
        lo, hi = (pair(p['MESH_MIN']), pair(p['MESH_MAX'])) if 'MESH_MIN' in p else ((20.0, 20.0), (180.0, 180.0))
        self.assertEqual('MESH_MIN' in p, 'MESH_MAX' in p, s)
        xd, yd, pts = probe_points([int(c) for c in cnt], lo, hi)
        self.assertTrue(xd >= 1 and yd >= 1, (s, xd, yd))
        auto = scn['config']['autosave']
        self.assertLessEqual(len(auto), 20, s)
        opts = {it['option']: it['value'] for it in auto}
        self.assertEqual(len(opts), len(auto), s)
        self.assertTrue(0.0 <= float(opts['bicubic_tension']) <= 2.0, s)
        fade = None
        if 'fade_start' in opts or 'fade_end' in opts:
            self.assertLess(float(opts['fade_start']), float(opts['fade_end']), s)
            fade = float(opts['fade_end']) - float(opts['fade_start'])
        if 'zero_reference_position' in opts:
            ref = pair(opts['zero_reference_position'])
            if not (lo[0] <= ref[0] <= hi[0] and lo[1] <= ref[1] <= hi[1]):
                pts = pts + [ref]                                       # the extra probe point of a reference outside the mesh
        nozzle = [(x - OFFSETS[0], y - OFFSETS[1]) for x, y in pts]
        self.assertTrue(all(0.0 <= x <= 200.0 and 0.0 <= y <= 200.0 for x, y in nozzle), s)
        self.assertIsNone(kc_scn._check_surface(scn['probe_surface']), s)
        zs = [surface.evaluate(scn['probe_surface'], x, y) for x, y in nozzle]
        self.assertTrue(all(z > 0 for z in zs), s)
        if fade is not None:
            self.assertLess(max(abs(z - 1.2) for z in zs), fade, s)
        moves = [line for line in lines[3:] if line.startswith('G1 ')]
        ops = [line for line in lines[3:] if line.split()[0] in OPS]
        self.assertEqual(len(moves) + len(ops), len(lines) - 3, s)
        self.assertTrue(2 <= len(moves) <= 6, s)
        self.assertLessEqual(len(ops), 1, s)
        for line in moves:
            w = {t[0]: float(t[1:]) for t in line.split()[1:]}
            self.assertTrue(0.0 <= w['X'] <= 200.0 and 0.0 <= w['Y'] <= 200.0 and w['Z'] > 0.5, (s, line))
            self.assertTrue(w.get('F', 1.0) > 0, (s, line))


if __name__ == '__main__':
    unittest.main()
