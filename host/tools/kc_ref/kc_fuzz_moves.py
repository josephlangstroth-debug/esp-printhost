#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""kc_fuzz_moves: the moves fuzz family of gate G5 (contract 5.6, 6.5, D4, D26). Standard library only; runs in the noble sandbox.

  kc_fuzz_moves.py --seeds <a>-<b> --out <dir>      fm<seed:04d>.json and .gcode for the KEPT seed indexes a..b (1-based into kept_seeds())
  kc_fuzz_moves.py --raw-seeds <a>-<b> --out <dir>  the programs of the raw seeds a..b, whatever DROPPED_SEEDS holds (T0.9's screen)
  kc_fuzz_moves.py --list-seeds                     the kept seeds, one per line
  kc_fuzz_moves.py --list-dropped                   DROPPED_SEEDS, ascending, one per line
  kc_fuzz_moves.py --check                          generates every kept program twice in memory (equal) and checks its domain;
                                                    prints `kc_fuzz_moves: ok (1000 seeds)`

The kept seeds are the first PROGRAMS integers >= 1 that are not in DROPPED_SEEDS (filled once by T0.9's screen). A program is 30 to 60
lines of G-code that start `G90`, `SET_KINEMATIC_POSITION X=0 Y=0 Z=0`, `M83` and stay inside the validity domain of contract 5.6 on
MACHINE values (bare1.kcfg: axes 0..200, the default extrusion limits): State models gcode_move (flags, last/base/homing position,
speed, extrude factor, saved states, firmware retraction) and the toolhead (homed axes, limits), and the generator draws every value
from the room the state leaves, quantised to three decimals. Profile A (seed % 5 != 0) emits G1 (XY, optional Z and E), G1 E, G4, M400,
M204, SET_VELOCITY_LIMIT, M220, M221, SET_PRESSURE_ADVANCE, G92 E0, G90/G91 and M114; profile B adds G0, G21, G92 X Y Z,
SET_GCODE_OFFSET, SAVE/RESTORE_GCODE_STATE, M82/M83, SET_RETRACTION, G10, G11, GET_RETRACTION, FORCE_MOVE, STEPPER_BUZZ,
SET_STEPPER_ENABLE, M18/M84 (each followed at once by SET_KINEMATIC_POSITION) and SET_IDLE_TIMEOUT, one of them forced into its first ten
lines. The PRNG is the splitmix64 stream of contract 5.6 (surface.splitmix64). Exit codes: 0 ok; 2 usage; 3 a check failed.
"""
import argparse
import json
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import surface  # noqa: E402  (standard library only)

PROGRAMS = 1000
DROPPED_SEEDS = ()                  # T0.9: the seeds whose reference does not end eof_restart, ascending

NAME = 'kc_fuzz_moves'
PREFIX = 'fm'
TITLE = 'fuzz moves %d'
CONFIG = 'host/test/kc/configs/bare1.kcfg'
MASK = (1 << 64) - 1
GOLDEN = 0x9E3779B97F4A7C15
HEADER = ('G90', 'SET_KINEMATIC_POSITION X=0 Y=0 Z=0', 'M83')
MIN_LINES, MAX_LINES = 30, 60
STOP_BYTES = 4000                   # no line is added once the program holds this many bytes (a fixed rule, not a drop)
CHUNK_LIMIT = 4096                  # the program is one chunk, under this many bytes
LIMIT = 200.0                       # bare1.kcfg: position_min 0 and position_max 200 on X, Y and Z
MARGIN = 0.001                      # a drawn coordinate keeps this far from a limit, so the three-decimal rounding stays inside
XY_E_RATIO, XY_E_TINY = 0.25, 0.1   # an XY move extrudes at most max(0.1, 0.25 * d) (Klipper: 0.266 * d or 0.4 * 0.266)
E_ONLY = 5.0                        # any other E move moves the filament at most 5 mm (Klipper: 50)
FILAMENT_AREA = math.pi * (1.75 * .5) ** 2
MAX_EXTRUDE_RATIO = 4. * 0.4 ** 2 / FILAMENT_AREA
MAX_E_VELOCITY, MAX_E_ACCEL = 300. * MAX_EXTRUDE_RATIO, 3000. * MAX_EXTRUDE_RATIO
MAX_Z_VELOCITY, MAX_Z_ACCEL = 25., 200.
TIME_BUDGET = 150.0                 # estimated print seconds after which a G1 goes at F12000 without Z (kc_ref stops at 600 virtual s)
TIME_LIMIT = 450.0                  # --check: the estimated print time of a program stays below this
STEPPERS = ('stepper_x', 'stepper_y', 'stepper_z')
NEVER = ('M104 M109 M105 M112 RESTART FIRMWARE_RESTART SAVE_CONFIG TURN_OFF_HEATERS TEMPERATURE_WAIT QUERY_ADC PID_CALIBRATE '
         'SET_HEATER_TEMPERATURE TUNING_TOWER MANUAL_PROBE Z_ENDSTOP_CALIBRATE Z_OFFSET_APPLY_ENDSTOP G28 QUERY_ENDSTOPS M119 '
         'SET_INPUT_SHAPER').split()
CMDS_A = frozenset('G90 G91 M83 SET_KINEMATIC_POSITION G1 G4 M400 M204 SET_VELOCITY_LIMIT M220 M221 SET_PRESSURE_ADVANCE G92 M114'.split())
B_ONLY = frozenset('G0 G21 SET_GCODE_OFFSET SAVE_GCODE_STATE RESTORE_GCODE_STATE M82 SET_RETRACTION G10 G11 GET_RETRACTION FORCE_MOVE '
                   'STEPPER_BUZZ SET_STEPPER_ENABLE M18 M84 SET_IDLE_TIMEOUT'.split())
CMDS_B = CMDS_A | B_ONLY


class Bad(Exception):
    """A line leaves the validity domain of contract 5.6."""


class Rng:
    """The splitmix64 stream of contract 5.6: state += 0x9E3779B97F4A7C15, the output is the finalised state."""

    def __init__(self, seed):
        self.state = seed & MASK

    def next(self):
        r = surface.splitmix64(self.state)
        self.state = (self.state + GOLDEN) & MASK
        return r

    def real(self, lo, hi):
        return round(lo + (hi - lo) * ((self.next() >> 11) * 2.0**-53), 3)

    def choice(self, n):
        return self.next() % n

    def weighted(self, table):
        r = self.next() % sum(w for _, w in table)
        for item, w in table:
            if r < w:
                return item
            r -= w
        raise AssertionError('unreachable')


def num(v):
    """The shortest repr of a quantised value (never -0.0)."""
    return repr(v + 0.0)


def parse(line):
    """(command, {parameter: text}) of a G-code line: `G1 X1 E2` and `SET_X A=1 B=2` styles."""
    w = line.split()
    params = {}
    for t in w[1:]:
        if '=' in t:
            k, v = t.split('=', 1)
        else:
            k, v = t[0], t[1:]
        params[k] = v
    return w[0], params


def never_words(text):
    return sorted(set(re.split(r'[\s=]+', text)) & set(NEVER))


def kept(programs, dropped):
    out, s = [], 1
    while len(out) < programs:
        if s not in dropped:
            out.append(s)
        s += 1
    return out


def kept_seeds():
    return kept(PROGRAMS, DROPPED_SEEDS)


def _f(p, k, default=None):
    if k not in p:
        if default is None:
            raise Bad('missing %s' % k)
        return default
    try:
        v = float(p[k])
    except ValueError:
        raise Bad('%s=%s is not a number' % (k, p[k]))
    if not math.isfinite(v):
        raise Bad('%s=%s is not finite' % (k, p[k]))
    return v


class State:
    """gcode_move and toolhead state that decides validity (gcode_move.py:113-143, 163-172, 182-209; toolhead.py Move; extruder.py
    check_move; cartesian.py limits), plus an upper estimate of the print time."""

    def __init__(self):
        self.abs_xyz = self.abs_e = True
        self.last = [0.0] * 4
        self.base = [0.0] * 4
        self.homing = [0.0] * 4
        self.speed = 25.0
        self.speed_factor = 1. / 60.
        self.ef = 1.0
        self.saved = {}
        self.homed = False
        self.max_velocity, self.accel = 300.0, 3000.0
        self.retracted = False
        self.retract = [0.8, 35.0, 0.1, 25.0]       # bare1 [firmware_retraction]: length, speed, unretract extra, unretract speed
        self.f_given = False
        self.buzzed = False
        self.t = 0.0

    def copy(self):
        s = State.__new__(State)
        s.__dict__.update(self.__dict__)
        s.last, s.base, s.homing, s.retract = list(self.last), list(self.base), list(self.homing), list(self.retract)
        s.saved = dict(self.saved)                  # saved states are never changed in place
        return s

    def apply(self, line):
        cmd, p = parse(line)
        h = getattr(self, 'c_' + cmd, None)
        if h is None:
            raise Bad('%s is not a command of the domain' % cmd)
        h(p)

    # -- moves ---------------------------------------------------------------------------------------------------------------------
    def move(self, new, speed):
        if not self.homed:
            raise Bad('move while the axes are not homed')
        d = [new[i] - self.last[i] for i in range(4)]
        move_d = math.sqrt(sum([x * x for x in d[:3]]))
        if move_d < .000000001:
            if d[3]:
                if abs(d[3]) > E_ONLY:
                    raise Bad('extrude-only move of %r mm' % d[3])
                v = min(speed, MAX_E_VELOCITY)
                self.t += abs(d[3]) / v + v / MAX_E_ACCEL
            self.last = [self.last[0], self.last[1], self.last[2], new[3]]
            return
        for i in range(3):
            if d[i] and not 0.0 <= new[i] <= LIMIT:
                raise Bad('%s=%r is out of range' % ('XYZ'[i], new[i]))
        if d[3]:
            if (not d[0] and not d[1]) or d[3] < 0:
                if abs(d[3]) > E_ONLY:
                    raise Bad('E move of %r mm' % d[3])
            elif d[3] > max(XY_E_TINY, XY_E_RATIO * move_d):
                raise Bad('extrusion %r over %r mm' % (d[3], move_d))
        v, a = min(speed, self.max_velocity), self.accel
        if d[2]:
            zr = move_d / abs(d[2])
            v, a = min(v, MAX_Z_VELOCITY * zr), min(a, MAX_Z_ACCEL * zr)
        self.t += move_d / v + v / a
        self.last = list(new)

    def c_G1(self, p):
        new = list(self.last)
        for i, ax in enumerate('XYZ'):
            if ax in p:
                v = _f(p, ax)
                new[i] = new[i] + v if not self.abs_xyz else v + self.base[i]
        if 'E' in p:
            v = _f(p, 'E') * self.ef
            if not self.abs_xyz or not self.abs_e:
                new[3] = new[3] + v
            else:
                new[3] = v + self.base[3]
        if 'F' in p:
            f = _f(p, 'F')
            if not f > 0:
                raise Bad('F must be above 0')
            self.speed = f * self.speed_factor
            self.f_given = True
        self.move(new, self.speed)

    c_G0 = c_G1

    def c_SET_KINEMATIC_POSITION(self, p):
        pos = [_f(p, ax, self.last[i]) for i, ax in enumerate('XYZ')]
        if not all(0.0 <= v <= LIMIT for v in pos):
            raise Bad('SET_KINEMATIC_POSITION out of range')
        self.last[:3] = pos
        self.homed = True

    # -- coordinate state ------------------------------------------------------------------------------------------------------------
    def c_G90(self, p):
        self.abs_xyz = True

    def c_G91(self, p):
        self.abs_xyz = False

    def c_M82(self, p):
        self.abs_e = True

    def c_M83(self, p):
        self.abs_e = False

    def c_G21(self, p):
        pass

    def c_M114(self, p):
        pass

    def c_M400(self, p):
        pass

    def c_GET_RETRACTION(self, p):
        pass

    def c_G92(self, p):
        offs = [_f(p, ax) if ax in p else None for ax in 'XYZE']
        for i, off in enumerate(offs):
            if off is not None:
                if i == 3:
                    off *= self.ef
                self.base[i] = self.last[i] - off
        if offs == [None] * 4:
            self.base = list(self.last)

    def c_M220(self, p):
        s = _f(p, 'S')
        if not s > 0:
            raise Bad('M220 S must be above 0')
        value = s / (60. * 100.)
        self.speed = (self.speed / self.speed_factor) * value
        self.speed_factor = value

    def c_M221(self, p):
        s = _f(p, 'S')
        if not s > 0:
            raise Bad('M221 S must be above 0')
        new = s / 100.
        last_e = self.last[3]
        e_value = (last_e - self.base[3]) / self.ef
        self.base[3] = last_e - e_value * new
        self.ef = new

    def c_SET_GCODE_OFFSET(self, p):
        delta = [0.0] * 4
        for i, ax in enumerate('XYZE'):
            if ax in p:
                off = _f(p, ax)
            elif ax + '_ADJUST' in p:
                off = _f(p, ax + '_ADJUST') + self.homing[i]
            else:
                continue
            delta[i] = off - self.homing[i]
            self.base[i] += delta[i]
            self.homing[i] = off
        if int(p.get('MOVE', '0')):
            speed = _f(p, 'MOVE_SPEED', self.speed)
            if not speed > 0:
                raise Bad('MOVE_SPEED must be above 0')
            self.move([self.last[i] + delta[i] for i in range(4)], speed)

    def c_SAVE_GCODE_STATE(self, p):
        self.saved[p.get('NAME', 'default')] = {
            'abs_xyz': self.abs_xyz, 'abs_e': self.abs_e, 'base': list(self.base), 'last': list(self.last),
            'homing': list(self.homing), 'speed': self.speed, 'speed_factor': self.speed_factor, 'ef': self.ef}

    def c_RESTORE_GCODE_STATE(self, p):
        st = self.saved.get(p.get('NAME', 'default'))
        if st is None:
            raise Bad('RESTORE_GCODE_STATE of an unknown state')
        self.abs_xyz, self.abs_e = st['abs_xyz'], st['abs_e']
        self.base, self.homing = list(st['base']), list(st['homing'])
        self.speed, self.speed_factor, self.ef = st['speed'], st['speed_factor'], st['ef']
        self.base[3] += self.last[3] - st['last'][3]
        if int(p.get('MOVE', '0')):
            speed = _f(p, 'MOVE_SPEED', self.speed)
            self.move(list(st['last'][:3]) + [self.last[3]], speed)

    # -- toolhead and extruder settings ----------------------------------------------------------------------------------------------
    def c_G4(self, p):
        ms = _f(p, 'P', 0.0)
        if ms < 0:
            raise Bad('G4 P must be at least 0')
        self.t += ms / 1000.

    def c_M204(self, p):
        s = _f(p, 'S')
        if not s > 0:
            raise Bad('M204 S must be above 0')
        self.accel = s

    def c_SET_VELOCITY_LIMIT(self, p):
        v, a = _f(p, 'VELOCITY'), _f(p, 'ACCEL')
        if not (v > 0 and a > 0):
            raise Bad('SET_VELOCITY_LIMIT values must be above 0')
        self.max_velocity, self.accel = v, a

    def c_SET_PRESSURE_ADVANCE(self, p):
        if _f(p, 'ADVANCE') < 0:
            raise Bad('ADVANCE must be at least 0')
        if 'SMOOTH_TIME' in p and not 0 <= _f(p, 'SMOOTH_TIME') <= 0.2:
            raise Bad('SMOOTH_TIME must be from 0 to 0.2')

    # -- firmware retraction (firmware_retraction.py: the script it runs) ------------------------------------------------------------
    def c_SET_RETRACTION(self, p):
        r = [_f(p, k, self.retract[i]) for i, k in enumerate(('RETRACT_LENGTH', 'RETRACT_SPEED', 'UNRETRACT_EXTRA_LENGTH',
                                                               'UNRETRACT_SPEED'))]
        if r[0] < 0 or r[2] < 0 or r[1] < 1 or r[3] < 1:
            raise Bad('SET_RETRACTION value below its minimum')
        self.retract = r
        self.retracted = False

    def _retraction(self, e, speed):
        for line in ('SAVE_GCODE_STATE NAME=_retract_state', 'G91', 'G1 E%.5f F%d' % (e, speed * 60),
                     'RESTORE_GCODE_STATE NAME=_retract_state'):
            self.apply(line)

    def c_G10(self, p):
        if not self.retracted:
            self._retraction(-self.retract[0], self.retract[1])
            self.retracted = True

    def c_G11(self, p):
        if self.retracted:
            self._retraction(self.retract[0] + self.retract[2], self.retract[3])
            self.retracted = False

    # -- steppers --------------------------------------------------------------------------------------------------------------------
    def c_FORCE_MOVE(self, p):
        if p.get('STEPPER') not in STEPPERS:
            raise Bad('FORCE_MOVE of an unknown stepper')
        dist, vel = _f(p, 'DISTANCE'), _f(p, 'VELOCITY')
        if not vel > 0:
            raise Bad('FORCE_MOVE VELOCITY must be above 0')
        self.t += abs(dist) / vel + 0.2              # the toolhead position stays (force_move.py manual_move)

    def c_STEPPER_BUZZ(self, p):
        if p.get('STEPPER') not in STEPPERS:
            raise Bad('STEPPER_BUZZ of an unknown stepper')
        self.buzzed = True
        self.t += 10.5

    def c_SET_STEPPER_ENABLE(self, p):
        if p.get('STEPPER') not in STEPPERS + ('extruder',) or p.get('ENABLE') not in ('0', '1'):
            raise Bad('SET_STEPPER_ENABLE outside the domain')
        self.t += 0.2

    def c_M18(self, p):
        self.homed = False                          # stepper_enable:motor_off clears the limits (cartesian.py _motor_off)
        self.t += 0.2

    c_M84 = c_M18

    def c_SET_IDLE_TIMEOUT(self, p):
        if not _f(p, 'TIMEOUT') > 600:
            raise Bad('SET_IDLE_TIMEOUT must outlast the program')


# -- emitters: each returns the lines to add or None (the state is the one before them) ----------------------------------------------
def _relative_e(st):
    return not st.abs_xyz or not st.abs_e


def _e_param(rng, st, target):
    d = [target[i] - st.last[i] for i in range(3)]
    move_d = math.sqrt(sum([x * x for x in d]))
    if move_d >= .000000001 and (d[0] or d[1]):
        de = rng.real(0.0, max(XY_E_TINY, XY_E_RATIO * move_d) - 0.002)
    else:
        de = rng.real(-E_ONLY + 0.002, E_ONLY - 0.002)
    if _relative_e(st):
        return round(de / st.ef, 3)
    return round((st.last[3] + de - st.base[3]) / st.ef, 3)


def _draw(rng, st, i):
    """A coordinate parameter for axis i and its machine value, both inside 0..200."""
    if st.abs_xyz:
        g = rng.real(-st.base[i] + MARGIN, LIMIT - st.base[i] - MARGIN)
        return g, g + st.base[i]
    g = rng.real(-st.last[i] + MARGIN, LIMIT - st.last[i] - MARGIN)
    return g, st.last[i] + g


def e_g1(rng, st, room, word='G1'):
    fast = st.t > TIME_BUDGET
    parts, target = [word], list(st.last)
    for i, ax in enumerate('XYZ'):
        if ax == 'Z' and (rng.choice(4) or fast):
            continue
        g, m = _draw(rng, st, i)
        if 0.0 <= m <= LIMIT:
            target[i] = m
            parts.append(ax + num(g))
    if rng.choice(2) == 0:
        parts.append('E' + num(_e_param(rng, st, target)))
    if fast:
        parts.append('F12000.0')
    elif not st.f_given or rng.choice(3) == 0:
        parts.append('F' + num(rng.real(600, 12000)))
    return [' '.join(parts)]


def e_g0(rng, st, room):
    return e_g1(rng, st, room, 'G0')


def e_g1e(rng, st, room):
    line = 'G1 E' + num(_e_param(rng, st, st.last[:3]))
    if not st.f_given or rng.choice(3) == 0:
        line += ' F' + num(rng.real(600, 12000))
    return [line]


def e_g4(rng, st, room):
    return ['G4 P' + num(rng.real(0, 500))]


def e_m400(rng, st, room):
    return ['M400']


def e_m204(rng, st, room):
    return ['M204 S' + num(rng.real(500, 5000))]


def e_svl(rng, st, room):
    return ['SET_VELOCITY_LIMIT VELOCITY=%s ACCEL=%s' % (num(rng.real(50, 300)), num(rng.real(500, 5000)))]


def e_m220(rng, st, room):
    return ['M220 S' + num(rng.real(50, 200))]


def e_m221(rng, st, room):
    return ['M221 S' + num(rng.real(50, 150))]


def e_spa(rng, st, room):
    adv = 0.0 if rng.choice(4) == 0 else rng.real(0, 0.1)
    line = 'SET_PRESSURE_ADVANCE ADVANCE=' + num(adv)
    if rng.choice(2):
        line += ' SMOOTH_TIME=' + num(rng.real(0.01, 0.2))
    return [line]


def e_g92e0(rng, st, room):
    return ['G92 E0']


def e_mode(rng, st, room):
    return ['G91' if st.abs_xyz else 'G90']


def e_m114(rng, st, room):
    return ['M114']


def e_g21(rng, st, room):
    return ['G21']


def e_g92xyz(rng, st, room):
    return ['G92 X%s Y%s Z%s' % tuple(num(rng.real(0, LIMIT)) for _ in range(3))]


def e_sgo(rng, st, room):
    offs = {}
    for i, ax in enumerate('XYZ'):
        if rng.choice(2):
            offs[i] = rng.real(-5, 5)
    if not offs:
        offs[2] = rng.real(-1, 1)
    line = 'SET_GCODE_OFFSET ' + ' '.join('%s=%s' % ('XYZ'[i], num(v)) for i, v in sorted(offs.items()))
    if rng.choice(2) and all(0.0 <= st.last[i] + (v - st.homing[i]) <= LIMIT for i, v in offs.items()):
        line += ' MOVE=1'
    return [line]


SAVE_NAMES = ('default', 's1', 's2')


def e_save(rng, st, room):
    name = SAVE_NAMES[rng.choice(len(SAVE_NAMES))]
    return ['SAVE_GCODE_STATE' + ('' if name == 'default' else ' NAME=' + name)]


def e_restore(rng, st, room):
    names = [n for n in SAVE_NAMES if n in st.saved]
    if not names:
        return None
    name = names[rng.choice(len(names))]
    line = 'RESTORE_GCODE_STATE' + ('' if name == 'default' else ' NAME=' + name)
    if rng.choice(2) and st.t <= TIME_BUDGET:
        line += ' MOVE=1'
    return [line]


def e_m82(rng, st, room):
    return ['M83' if st.abs_e else 'M82']


def e_setr(rng, st, room):
    return ['SET_RETRACTION RETRACT_LENGTH=%s RETRACT_SPEED=%s UNRETRACT_EXTRA_LENGTH=%s UNRETRACT_SPEED=%s'
            % (num(rng.real(0, 3)), num(rng.real(5, 60)), num(rng.real(0, 0.5)), num(rng.real(5, 60)))]


def e_g10(rng, st, room):
    return ['G10']


def e_g11(rng, st, room):
    return ['G11']


def e_getr(rng, st, room):
    return ['GET_RETRACTION']


def e_fmove(rng, st, room):
    return ['FORCE_MOVE STEPPER=%s DISTANCE=%s VELOCITY=%s'
            % (STEPPERS[rng.choice(3)], num(rng.real(-5, 5)), num(rng.real(5, 20)))]


def e_buzz(rng, st, room):
    if st.buzzed:
        return None
    return ['STEPPER_BUZZ STEPPER=' + STEPPERS[rng.choice(3)]]


def e_sse(rng, st, room):
    return ['SET_STEPPER_ENABLE STEPPER=%s ENABLE=%d' % ((STEPPERS + ('extruder',))[rng.choice(4)], rng.choice(2))]


def e_off(rng, st, room):
    if room < 2:
        return None
    word = ('M18', 'M84')[rng.choice(2)]
    return [word, 'SET_KINEMATIC_POSITION X=%s Y=%s Z=%s' % tuple(num(rng.real(1, LIMIT - 1)) for _ in range(3))]


def e_sit(rng, st, room):
    return ['SET_IDLE_TIMEOUT TIMEOUT=' + num(rng.real(900, 3600))]


PROFILE_A = ((e_g1, 40), (e_g1e, 5), (e_g4, 3), (e_m400, 2), (e_m204, 3), (e_svl, 3), (e_m220, 3), (e_m221, 3), (e_spa, 3),
             (e_g92e0, 3), (e_mode, 5), (e_m114, 2))
FORCED_B = ((e_g0, 1), (e_g21, 1), (e_g92xyz, 1), (e_sgo, 1), (e_save, 1), (e_m82, 1), (e_setr, 1), (e_g10, 1), (e_getr, 1),
            (e_fmove, 1), (e_buzz, 1), (e_sse, 1), (e_off, 1), (e_sit, 1))
PROFILE_B = PROFILE_A + ((e_g0, 4), (e_g21, 1), (e_g92xyz, 3), (e_sgo, 3), (e_save, 2), (e_restore, 2), (e_m82, 3), (e_setr, 2),
                         (e_g10, 2), (e_g11, 2), (e_getr, 1), (e_fmove, 2), (e_buzz, 1), (e_sse, 2), (e_off, 2), (e_sit, 1))


def gcode(seed):
    """The program text of `seed`."""
    rng = Rng(seed)
    profile_b = seed % 5 == 0
    n = MIN_LINES + rng.choice(MAX_LINES - MIN_LINES + 1)
    st = State()
    lines = list(HEADER)
    for line in lines:
        st.apply(line)
    force_at = len(HEADER) + rng.choice(10) if profile_b else None
    size = sum(len(line) + 1 for line in lines)
    while len(lines) < n and size < STOP_BYTES:
        forced = force_at is not None and len(lines) >= force_at
        fallback = 'G21' if forced else 'M400'
        emit = rng.weighted(FORCED_B if forced else (PROFILE_B if profile_b else PROFILE_A))
        cand = emit(rng, st, n - len(lines))
        if cand is None:
            cand = [fallback]
        trial = st.copy()
        try:
            for line in cand:
                trial.apply(line)
        except Bad:
            cand, trial = [fallback], st.copy()
            trial.apply(fallback)
        st = trial
        lines.extend(cand)
        size += sum(len(line) + 1 for line in cand)
        if forced:
            force_at = None
    return ''.join(line + '\n' for line in lines)


def scenario(seed):
    sid = '%s%04d' % (PREFIX, seed)
    return {'id': sid, 'title': TITLE % seed, 'config': {'kind': 'file', 'path': CONFIG}, 'dict': 'skr2', 'ready_to_feed': 5.0,
            'chunks': [{'at': 0.0, 'file': sid + '.gcode'}], 'eof_at': 0.0, 'cost': {'per_command_ms': 0.0, 'per_1000_steps_ms': 0.0},
            'channels': ['m', 'k', 's', 'e', 't'], 'expect': {'end': 'eof_restart'}}


def program(seed):
    """(scenario dict, G-code text) of `seed`."""
    return scenario(seed), gcode(seed)


def write_program(seed, outdir):
    """Write <id>.json (indent 2, a final newline) and <id>.gcode into `outdir`; returns the id."""
    return write_program_of(program(seed), outdir)


def write_program_of(prog, outdir):
    scn, text = prog
    with open(os.path.join(outdir, scn['id'] + '.json'), 'w', encoding='ascii') as f:
        json.dump(scn, f, indent=2)
        f.write('\n')
    with open(os.path.join(outdir, scn['id'] + '.gcode'), 'w', encoding='ascii', newline='') as f:
        f.write(text)
    return scn['id']


def check_text(text):
    """The problems every program text of both families is checked for (ASCII, newline end, one chunk, no never-list word)."""
    try:
        raw = text.encode('ascii')
    except UnicodeEncodeError:
        return 'not ASCII'
    if not text.endswith('\n'):
        return 'does not end with a newline'
    if len(raw) >= CHUNK_LIMIT:
        return '%d bytes' % len(raw)
    bad = never_words(text)
    if bad:
        return 'holds %s' % ' '.join(bad)
    return None


def check_program(seed, scn, text):
    """The first domain problem of the program of `seed` (contract 5.6), or None."""
    if scn != scenario(seed):
        return 'the scenario differs from the one of 5.6'
    why = check_text(text)
    if why:
        return why
    lines = text.split('\n')[:-1]
    if not MIN_LINES <= len(lines) <= MAX_LINES:
        return '%d lines' % len(lines)
    if tuple(lines[:3]) != HEADER:
        return 'the first lines are not %s' % ' / '.join(HEADER)
    profile_b = seed % 5 == 0
    allowed = CMDS_B if profile_b else CMDS_A
    st = State()
    for k, line in enumerate(lines):
        cmd, p = parse(line)
        if cmd not in allowed:
            return 'line %d: %s is not in profile %s' % (k + 1, cmd, 'B' if profile_b else 'A')
        if cmd == 'G92' and not profile_b and line != 'G92 E0':
            return 'line %d: profile A sets only G92 E0' % (k + 1)
        if cmd in ('M18', 'M84') and not (k + 1 < len(lines) and lines[k + 1].startswith('SET_KINEMATIC_POSITION ')):
            return 'line %d: %s is not followed by SET_KINEMATIC_POSITION' % (k + 1, cmd)
        try:
            st.apply(line)
        except Bad as e:
            return 'line %d (%s): %s' % (k + 1, line, e)
    if st.t > TIME_LIMIT:
        return 'estimated print time %.1f s' % st.t
    if profile_b and not any(parse(line)[0] in B_ONLY for line in lines):
        return 'profile B program without a profile B command'
    return None


# -- the command line (shared by kc_fuzz_surf.py) ------------------------------------------------------------------------------------
class _Parser(argparse.ArgumentParser):
    def error(self, message):
        self.print_usage(sys.stderr)
        print('%s: %s' % (self.prog.rsplit('.', 1)[0], message), file=sys.stderr)
        raise SystemExit(2)


def _range(text):
    m = re.match(r'^([0-9]+)-([0-9]+)$', text or '')
    if not m or not 1 <= int(m.group(1)) <= int(m.group(2)):
        return None
    return int(m.group(1)), int(m.group(2))


def cli(argv, gen):
    """The command line of contract 5.6 for the generator module `gen` (NAME, PREFIX, DROPPED_SEEDS, kept_seeds, program,
    write_program, check_program)."""
    p = _Parser(prog=gen.NAME + '.py')
    g = p.add_mutually_exclusive_group(required=True)
    g.add_argument('--seeds')
    g.add_argument('--raw-seeds')
    g.add_argument('--list-seeds', action='store_true')
    g.add_argument('--list-dropped', action='store_true')
    g.add_argument('--check', action='store_true')
    p.add_argument('--out')
    try:
        a = p.parse_args(argv)
    except SystemExit as e:
        return e.code if isinstance(e.code, int) else 2
    writes = a.seeds is not None or a.raw_seeds is not None
    if writes != (a.out is not None):
        print('%s: --out goes with --seeds or --raw-seeds, and only with them' % gen.NAME, file=sys.stderr)
        return 2
    if a.list_seeds:
        sys.stdout.write(''.join('%d\n' % s for s in gen.kept_seeds()))
        return 0
    if a.list_dropped:
        sys.stdout.write(''.join('%d\n' % s for s in sorted(gen.DROPPED_SEEDS)))
        return 0
    if a.check:
        seeds = gen.kept_seeds()
        failed = 0
        for s in seeds:
            first, second = gen.program(s), gen.program(s)
            why = 'two generations differ' if first != second else gen.check_program(s, *first)
            if why:
                failed += 1
                print('%s: seed %d: %s' % (gen.NAME, s, why), file=sys.stderr)
        if failed:
            print('%s: FAIL (%d of %d seeds)' % (gen.NAME, failed, len(seeds)))
            return 3
        print('%s: ok (%d seeds)' % (gen.NAME, len(seeds)))
        return 0
    r = _range(a.seeds if a.seeds is not None else a.raw_seeds)
    if r is None:
        print('%s: a range is <a>-<b> with 1 <= a <= b' % gen.NAME, file=sys.stderr)
        return 2
    if a.seeds is not None:
        kept_list = gen.kept_seeds()
        if r[1] > len(kept_list):
            print('%s: --seeds %d-%d: the kept list has %d seeds' % (gen.NAME, r[0], r[1], len(kept_list)), file=sys.stderr)
            return 2
        seeds = kept_list[r[0] - 1:r[1]]
    else:
        seeds = range(r[0], r[1] + 1)
    try:
        os.makedirs(a.out, exist_ok=True)
        for s in seeds:
            gen.write_program(s, a.out)
    except OSError as e:
        print('%s: cannot write into %s: %s' % (gen.NAME, a.out, e), file=sys.stderr)
        return 2
    return 0


def main(argv=None):
    return cli(sys.argv[1:] if argv is None else argv, sys.modules[__name__])


if __name__ == '__main__':
    sys.exit(main())
