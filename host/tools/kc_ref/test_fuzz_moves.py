# SPDX-License-Identifier: GPL-3.0-only
# Test of kc_fuzz_moves.py, the moves fuzz family of G5 (contract 5.6, D4, D26): the command line, determinism, the kept-seed list, the
# scenario files, and an independent replay of the programs against the validity domain on MACHINE values. No Klipper runs. Runs inside
# the noble sandbox (the cwd is the copy root):
#   KN --name s2-p4-base-t04-fuzz_moves --cpus 2 --time 25 -- 'python -m unittest discover -s host/tools/kc_ref -p "test_fuzz_moves.py"'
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
import kc_fuzz_moves as gen  # noqa: E402
import kc_scn  # noqa: E402

NEVER = set('M104 M109 M105 M112 RESTART FIRMWARE_RESTART SAVE_CONFIG TURN_OFF_HEATERS TEMPERATURE_WAIT QUERY_ADC PID_CALIBRATE '
            'SET_HEATER_TEMPERATURE TUNING_TOWER MANUAL_PROBE Z_ENDSTOP_CALIBRATE Z_OFFSET_APPLY_ENDSTOP G28 QUERY_ENDSTOPS M119 '
            'SET_INPUT_SHAPER'.split())
PROFILE_B = set('G0 G21 G92 SET_GCODE_OFFSET SAVE_GCODE_STATE M82 SET_RETRACTION G10 G11 GET_RETRACTION FORCE_MOVE STEPPER_BUZZ '
                'SET_STEPPER_ENABLE M18 M84 SET_IDLE_TIMEOUT'.split())
B_ONLY_MARKERS = set('FORCE_MOVE STEPPER_BUZZ SET_RETRACTION SET_GCODE_OFFSET'.split())
HEADER = ['G90', 'SET_KINEMATIC_POSITION X=0 Y=0 Z=0', 'M83']
RATIO, TINY, E_MAX = 0.266, 0.106, 50.0                 # extruder.py:204-230 with bare1.kcfg (nozzle 0.4, filament 1.75)


def run(argv):
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        rc = gen.main(argv)
    return rc, out.getvalue(), err.getvalue()


def words(line):
    """(command, {key: float or text}) by a parser of its own: `K=V` words and `<letter><number>` words."""
    w = line.split()
    out = {}
    for t in w[1:]:
        key, val = t.split('=', 1) if '=' in t else (t[:1], t[1:])
        try:
            out[key] = float(val)
        except ValueError:
            out[key] = val
    return w[0], out


class Replay:
    """An independent model of the machine state that decides validity (contract 5.6): flags, last/base/homing position, extrude
    factor, saved states, firmware retraction, homed axes. fail() collects the first problem."""

    def __init__(self):
        self.rel_xyz = self.rel_e = False
        self.pos = [0.0, 0.0, 0.0, 0.0]
        self.base = [0.0, 0.0, 0.0, 0.0]
        self.home = [0.0, 0.0, 0.0, 0.0]
        self.ef = 1.0
        self.saved = {}
        self.homed = False
        self.ret = {'RETRACT_LENGTH': 0.8, 'UNRETRACT_EXTRA_LENGTH': 0.1}
        self.retracted = False

    def to(self, new, line):
        if not self.homed:
            raise AssertionError('move before homing: ' + line)
        d = [n - o for n, o in zip(new, self.pos)]
        dist = math.sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2])
        for i in range(3):
            if d[i] and not 0.0 <= new[i] <= 200.0:
                raise AssertionError('axis %d at %r: %s' % (i, new[i], line))
        if d[3]:
            if (d[0] or d[1]) and d[3] > 0:
                if not (d[3] <= RATIO * dist or d[3] <= TINY):
                    raise AssertionError('extrusion %r over %r mm: %s' % (d[3], dist, line))
            elif abs(d[3]) > E_MAX:
                raise AssertionError('E move %r: %s' % (d[3], line))
        self.pos = new

    def e_move(self, e, line):
        """A relative E move of e (gcode units) as G10/G11 run it, inside a saved and restored state."""
        before = self.pos[3]
        self.to(self.pos[:3] + [before + e * self.ef], line)
        self.base[3] += self.pos[3] - before

    def step(self, line):
        cmd, p = words(line)
        if cmd in ('G1', 'G0'):
            new = list(self.pos)
            for i, ax in enumerate('XYZ'):
                if ax in p:
                    new[i] = self.pos[i] + p[ax] if self.rel_xyz else p[ax] + self.base[i]
            if 'E' in p:
                v = p['E'] * self.ef
                new[3] = self.pos[3] + v if (self.rel_xyz or self.rel_e) else v + self.base[3]
            if 'F' in p and not p['F'] > 0:
                raise AssertionError('F: ' + line)
            self.to(new, line)
        elif cmd == 'SET_KINEMATIC_POSITION':
            for i, ax in enumerate('XYZ'):
                self.pos[i] = p.get(ax, self.pos[i])
                if not 0.0 <= self.pos[i] <= 200.0:
                    raise AssertionError(line)
            self.homed = True
        elif cmd in ('G90', 'G91'):
            self.rel_xyz = cmd == 'G91'
        elif cmd in ('M82', 'M83'):
            self.rel_e = cmd == 'M83'
        elif cmd == 'G92':
            for i, ax in enumerate('XYZE'):
                if ax in p:
                    self.base[i] = self.pos[i] - p[ax] * (self.ef if ax == 'E' else 1.0)
        elif cmd == 'M221':
            if not p['S'] > 0:
                raise AssertionError(line)
            new = p['S'] / 100.0
            self.base[3] = self.pos[3] - (self.pos[3] - self.base[3]) / self.ef * new
            self.ef = new
        elif cmd == 'SET_GCODE_OFFSET':
            delta = [0.0, 0.0, 0.0, 0.0]
            for i, ax in enumerate('XYZ'):
                if ax in p:
                    delta[i] = p[ax] - self.home[i]
                    self.base[i] += delta[i]
                    self.home[i] = p[ax]
            if p.get('MOVE'):
                self.to([a + b for a, b in zip(self.pos, delta)], line)
        elif cmd == 'SAVE_GCODE_STATE':
            self.saved[p.get('NAME', 'default')] = (self.rel_xyz, self.rel_e, list(self.base), list(self.pos), list(self.home), self.ef)
        elif cmd == 'RESTORE_GCODE_STATE':
            rel_xyz, rel_e, base, pos, home, ef = self.saved[p.get('NAME', 'default')]
            self.rel_xyz, self.rel_e, self.base, self.home, self.ef = rel_xyz, rel_e, list(base), list(home), ef
            self.base[3] += self.pos[3] - pos[3]
            if p.get('MOVE'):
                self.to(pos[:3] + [self.pos[3]], line)
        elif cmd == 'SET_RETRACTION':
            self.ret.update((k, p[k]) for k in self.ret if k in p)
            self.retracted = False
        elif cmd == 'G10':
            if not self.retracted:
                self.e_move(-float('%.5f' % self.ret['RETRACT_LENGTH']), line)
                self.retracted = True
        elif cmd == 'G11':
            if self.retracted:
                self.e_move(float('%.5f' % (self.ret['RETRACT_LENGTH'] + self.ret['UNRETRACT_EXTRA_LENGTH'])), line)
                self.retracted = False
        elif cmd in ('M18', 'M84'):
            self.homed = False
        elif cmd in ('M204', 'M220'):
            if not p['S'] > 0:
                raise AssertionError(line)
        elif cmd == 'G4':
            if not p.get('P', 0.0) >= 0:
                raise AssertionError(line)
        elif cmd == 'SET_VELOCITY_LIMIT':
            if not all(p[k] > 0 for k in p):
                raise AssertionError(line)
        elif cmd == 'SET_PRESSURE_ADVANCE':
            if not (p['ADVANCE'] >= 0 and p.get('SMOOTH_TIME', 0.0) <= 0.2):
                raise AssertionError(line)
        elif cmd not in ('M400', 'M114', 'G21', 'GET_RETRACTION', 'FORCE_MOVE', 'STEPPER_BUZZ', 'SET_STEPPER_ENABLE', 'SET_IDLE_TIMEOUT'):
            raise AssertionError('command outside the domain: ' + line)


class Cli(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix='fm-', dir=os.environ.get('KC_WORK'))
        self.addCleanup(shutil.rmtree, self.tmp, True)

    def test_check(self):
        self.assertEqual(run(['--check']), (0, 'kc_fuzz_moves: ok (1000 seeds)\n', ''))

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
        ids = ['fm%04d' % s for s in gen.kept_seeds()[2:4]]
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
        self.assertEqual(sorted(os.listdir(self.tmp)), ['fm0001.gcode', 'fm0001.json', 'fm0002.gcode', 'fm0002.json'])

    def test_usage(self):
        for argv in (['--nope'], [], ['--seeds', '1-2'], ['--seeds', '0-2', '--out', self.tmp], ['--seeds', '3-2', '--out', self.tmp],
                     ['--seeds', '1-1001', '--out', self.tmp], ['--check', '--out', self.tmp], ['--check', '--list-seeds']):
            self.assertEqual(run(argv)[0], 2, argv)

    def test_scenario_files_validate(self):
        for s in gen.kept_seeds()[:20]:
            sid = gen.write_program(s, self.tmp)
            scn = gen.program(s)[0]
            self.assertEqual(scn, {'id': sid, 'title': 'fuzz moves %d' % s,
                                   'config': {'kind': 'file', 'path': 'host/test/kc/configs/bare1.kcfg'}, 'dict': 'skr2',
                                   'ready_to_feed': 5.0, 'chunks': [{'at': 0.0, 'file': sid + '.gcode'}], 'eof_at': 0.0,
                                   'cost': {'per_command_ms': 0.0, 'per_1000_steps_ms': 0.0}, 'channels': ['m', 'k', 's', 'e', 't'],
                                   'expect': {'end': 'eof_restart'}})
            kc_scn.validate(os.path.join(self.tmp, sid + '.json'))      # raises ScnError


class Domain(unittest.TestCase):
    def test_every_program_text(self):
        for s in gen.kept_seeds():
            text = gen.program(s)[1]
            text.encode('ascii')
            self.assertTrue(text.endswith('\n'), s)
            self.assertLess(len(text.encode('ascii')), 4096, s)
            found = {w for line in text.split('\n') for w in line.replace('=', ' ').split()} & NEVER
            self.assertEqual(found, set(), s)

    def test_first_200_kept_programs_replay(self):
        for s in gen.kept_seeds()[:200]:
            lines = gen.program(s)[1].split('\n')[:-1]
            self.assertEqual(lines[:3], HEADER, s)
            self.assertTrue(30 <= len(lines) <= 60, (s, len(lines)))
            r = Replay()
            for k, line in enumerate(lines):
                if line.split()[0] in ('M18', 'M84'):
                    self.assertTrue(lines[k + 1].startswith('SET_KINEMATIC_POSITION '), (s, k))
                try:
                    r.step(line)
                except (AssertionError, KeyError) as e:
                    self.fail('seed %d line %d: %s' % (s, k + 1, e))

    def test_profile_b(self):
        count = 0                                   # programs that hold a profile B command (G92 E0 is profile A's)
        for s in gen.kept_seeds():
            lines = gen.program(s)[1].split('\n')[:-1]
            cmds = {line.split()[0] for line in lines}
            has_b = any(line.split()[0] in PROFILE_B and line != 'G92 E0' for line in lines)
            count += has_b
            if s % 5 == 0:
                self.assertTrue(has_b, s)
            else:
                self.assertEqual(cmds & B_ONLY_MARKERS, set(), s)
                self.assertFalse(has_b, s)
        self.assertEqual(count, len([s for s in gen.kept_seeds() if s % 5 == 0]))
        self.assertGreaterEqual(count, 150)


if __name__ == '__main__':
    unittest.main()
