#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""kc_fuzz_surf: the surface fuzz family of gate G7 (contract 5.6, 6.5, D4, D26). Standard library only; runs in the noble sandbox.

  kc_fuzz_surf.py --seeds <a>-<b> --out <dir>       fs<seed:04d>.json and .gcode for the KEPT seed indexes a..b (1-based into kept_seeds())
  kc_fuzz_surf.py --raw-seeds <a>-<b> --out <dir>   the programs of the raw seeds a..b, whatever DROPPED_SEEDS holds (T0.9's screen)
  kc_fuzz_surf.py --list-seeds                      the kept seeds, one per line
  kc_fuzz_surf.py --list-dropped                    DROPPED_SEEDS, ascending, one per line
  kc_fuzz_surf.py --check                           generates every kept program twice in memory (equal) and checks its domain;
                                                    prints `kc_fuzz_surf: ok (1000 seeds)`

A program runs on bare_mesh.kcfg ([probe] offsets -20, -10, z_offset 1.2; [bed_mesh] mesh_min 20,20, mesh_max 180,180, probe_count 5,5)
plus its own `config.autosave` items of section bed_mesh (bicubic_tension, optional fade_start/fade_end, fade_target, split_delta_z,
move_check_distance, mesh_pps, algorithm, zero_reference_position inside or outside the mesh) and its `probe_surface` (seam S1, surface.py).
The text is `G90`, `SET_KINEMATIC_POSITION X=100 Y=100 Z=10`, one `BED_MESH_CALIBRATE PROFILE=<n> PROBE_COUNT=<x>,<y> [MESH_MIN=.. MESH_MAX=..]
MESH_PPS=<x>,<y> ALGORITHM=lagrange|bicubic`, then 2 to 6 G1 moves under the mesh with at most one of BED_MESH_PROFILE SAVE=/LOAD=/REMOVE=,
BED_MESH_OFFSET or BED_MESH_CLEAR among them. Every surface keeps 0 < z - 1.2 < 0.5 on the bed, every fade distance is at least 1.25, every
nozzle position (point - offset) and every move stays inside 0..200 and every G1 Z is at least 1. The PRNG, the CLI and the exit codes are
those of kc_fuzz_moves.py (contract 5.6).
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import kc_fuzz_moves  # noqa: E402  (Rng, num, parse, check_text, the command line)
import kc_scn  # noqa: E402
import surface  # noqa: E402

PROGRAMS = 1000
DROPPED_SEEDS = ()                  # T0.9: the seeds whose reference does not end eof_restart or whose home was not copied, ascending

NAME = 'kc_fuzz_surf'
PREFIX = 'fs'
TITLE = 'fuzz surfaces %d'
CONFIG = 'host/test/kc/configs/bare_mesh.kcfg'
HEADER = ('G90', 'SET_KINEMATIC_POSITION X=100 Y=100 Z=10')
OFFSET = (-20.0, -10.0)             # bare_mesh.kcfg [probe] x_offset, y_offset
Z_OFFSET = 1.2                      # bare_mesh.kcfg [probe] z_offset
CFG_MIN, CFG_MAX = (20.0, 20.0), (180.0, 180.0)
LIMIT = 200.0
FAMILIES = ('flat', 'plane', 'bowl', 'noise')
ALGORITHMS = ('lagrange', 'bicubic')
OPS = ('BED_MESH_PROFILE', 'BED_MESH_OFFSET', 'BED_MESH_CLEAR')
AUTOSAVE_OPTIONS = ('bicubic_tension', 'fade_start', 'fade_end', 'fade_target', 'split_delta_z', 'move_check_distance', 'mesh_pps',
                    'algorithm', 'zero_reference_position')
Z_MIN_MOVE = 1.0
num = kc_fuzz_moves.num
parse = kc_fuzz_moves.parse


def kept_seeds():
    return kc_fuzz_moves.kept(PROGRAMS, DROPPED_SEEDS)


def _hex(v):
    return float.hex(float(v))


def surface_spec(rng, fam):
    """A probe_surface of family `fam` with 0 < z - 1.2 < 0.5 on the whole bed 0..200 (dyadic parameters)."""
    spec = {'family': fam}
    if fam == 'flat':
        spec['a'] = _hex(1.25 + rng.choice(48) / 256.0)
    elif fam == 'bowl':
        neg = rng.choice(2)
        m = rng.choice(4) + 1                                   # |b| * (2 * 200**2) <= 4 * 2**-20 * 80000 < 0.31
        spec['a'] = _hex((1.5625 if neg else 1.25) + rng.choice(16) / 256.0)
        spec['b'] = _hex((-m if neg else m) * 2.0**-20)
        spec['cx'] = _hex(rng.choice(201))
        spec['cy'] = _hex(rng.choice(201))
    else:                                                       # plane and noise: |b * x| + |c * y| <= 2 * 8 * 2**-14 * 200 < 0.2
        spec['a'] = _hex(1.4375 + rng.choice(16) / 256.0)
        spec['b'] = _hex((rng.choice(17) - 8) * 2.0**-14)
        spec['c'] = _hex((rng.choice(17) - 8) * 2.0**-14)
        if fam == 'noise':
            spec['amp'] = _hex(rng.choice(17) * 2.0**-20)
            spec['seed'] = rng.next() >> 1
    return spec


def mesh_points(count, mesh_min, mesh_max):
    """(x_dist, y_dist, points) as bed_mesh.ProbeManager.generate_points makes them for a rectangular bed."""
    x_cnt, y_cnt = count
    min_x, min_y = mesh_min
    max_x, max_y = mesh_max
    x_dist = math.floor((max_x - min_x) / (x_cnt - 1) * 100) / 100
    y_dist = math.floor((max_y - min_y) / (y_cnt - 1) * 100) / 100
    max_x = min_x + x_dist * (x_cnt - 1)
    pos_y, points = min_y, []
    for i in range(y_cnt):
        for j in range(x_cnt):
            points.append((min_x + j * x_dist if not i % 2 else max_x - j * x_dist, pos_y))
        pos_y += y_dist
    return x_dist, y_dist, points


def within(pos, lo, hi):
    return hi[0] >= pos[0] >= lo[0] and hi[1] >= pos[1] >= lo[1]


def nozzle_path(count, mesh_min, mesh_max, zref):
    """The nozzle positions of the probe moves (point - offset), the zero reference point last when it lies outside the mesh."""
    points = mesh_points(count, mesh_min, mesh_max)[2]
    if zref is not None and not within(zref, mesh_min, mesh_max):
        points = points + [zref]
    return [(x - OFFSET[0], y - OFFSET[1]) for x, y in points]


def _xy(text):
    a, b = text.split(',')
    return float(a), float(b)


def program(seed):
    """(scenario dict, G-code text) of `seed`."""
    rng = kc_fuzz_moves.Rng(seed)
    spec = surface_spec(rng, FAMILIES[rng.choice(len(FAMILIES))])
    count = (3 + rng.choice(4), 3 + rng.choice(4))
    pps = (rng.choice(4), rng.choice(4))
    algorithm = ALGORITHMS[rng.choice(2)]
    profile = 'mesh%d' % rng.choice(100)
    call = 'BED_MESH_CALIBRATE PROFILE=%s PROBE_COUNT=%d,%d' % (profile, count[0], count[1])
    mesh_min, mesh_max = CFG_MIN, CFG_MAX
    if rng.choice(2):
        mesh_min = (rng.real(-15, 40), rng.real(-5, 40))
        mesh_max = (rng.real(mesh_min[0] + 60, 175), rng.real(mesh_min[1] + 60, 185))
        call += ' MESH_MIN=%s,%s MESH_MAX=%s,%s' % (num(mesh_min[0]), num(mesh_min[1]), num(mesh_max[0]), num(mesh_max[1]))
    call += ' MESH_PPS=%d,%d ALGORITHM=%s' % (pps[0], pps[1], algorithm)

    items = [('bicubic_tension', num(rng.real(0, 2)))]
    fade = rng.choice(2)
    if fade:
        fade_start = rng.real(0.5, 2.0)
        items += [('fade_start', num(fade_start)), ('fade_end', num(round(fade_start + rng.real(1.25, 3.0), 3)))]
    if rng.choice(3) == 0:
        items.append(('split_delta_z', num(rng.real(0.01, 0.1))))
    if rng.choice(3) == 0:
        items.append(('move_check_distance', num(rng.real(3, 10))))
    if rng.choice(3) == 0:
        items.append(('mesh_pps', '%d, %d' % (rng.choice(4), rng.choice(4))))
    if rng.choice(3) == 0:
        items.append(('algorithm', ALGORITHMS[rng.choice(2)]))
    zmode = rng.choice(3)
    if zmode == 1:                                              # inside the mesh: ZrefMode.IN_MESH
        zref = (rng.real(mesh_min[0] + 1, mesh_max[0] - 1), rng.real(mesh_min[1] + 1, mesh_max[1] - 1))
    elif zmode == 2:                                            # outside: ZrefMode.PROBE, one more probe point
        zref = (rng.real(-18, mesh_min[0] - 2), rng.real(-8, 188))
    else:
        zref = None
    if zref is not None:
        items.append(('zero_reference_position', '%s, %s' % (num(zref[0]), num(zref[1]))))
    elif fade and rng.choice(2):                                # fade_target inside the probed range (bed_mesh.set_mesh checks it)
        vals = [surface.evaluate(spec, x, y) - Z_OFFSET for x, y in nozzle_path(count, mesh_min, mesh_max, None)]
        if max(vals) - min(vals) > 0.01:
            items.append(('fade_target', num(round((max(vals) + min(vals)) / 2, 3))))

    moves = []
    for k in range(2 + rng.choice(5)):
        line = 'G1 X%s Y%s Z%s' % (num(rng.real(0.5, LIMIT - 0.5)), num(rng.real(0.5, LIMIT - 0.5)), num(rng.real(Z_MIN_MOVE, 10)))
        if k == 0 or rng.choice(2):
            line += ' F' + num(rng.real(1200, 9000))
        moves.append(line)
    op = rng.choice(4)
    if op:
        if op == 1:
            key = ('SAVE', 'LOAD', 'REMOVE')[rng.choice(3)]
            text = 'BED_MESH_PROFILE %s=%s' % (key, profile + 'b' if key == 'SAVE' else profile)
        elif op == 2:
            text = 'BED_MESH_OFFSET X=%s Y=%s' % (num(rng.real(-5, 5)), num(rng.real(-5, 5)))
            if rng.choice(2):
                text += ' ZFADE=' + num(rng.real(0, 0.5))
        else:
            text = 'BED_MESH_CLEAR'
        moves.insert(rng.choice(len(moves) + 1), text)

    sid = '%s%04d' % (PREFIX, seed)
    scn = {'id': sid, 'title': TITLE % seed,
           'config': {'kind': 'file', 'path': CONFIG,
                      'autosave': [{'section': 'bed_mesh', 'option': o, 'value': v} for o, v in items]},
           'dict': 'skr2', 'ready_to_feed': 5.0, 'chunks': [{'at': 0.0, 'file': sid + '.gcode'}], 'eof_at': 0.0,
           'cost': {'per_command_ms': 0.0, 'per_1000_steps_ms': 0.0}, 'channels': ['m', 'k', 's', 'e', 't'],
           'expect': {'end': 'eof_restart'}, 'probe_surface': spec}
    return scn, ''.join(line + '\n' for line in list(HEADER) + [call] + moves)


def write_program(seed, outdir):
    return kc_fuzz_moves.write_program_of(program(seed), outdir)


def check_program(seed, scn, text):
    """The first domain problem of the surface program of `seed` (contract 5.6), or None."""
    sid = '%s%04d' % (PREFIX, seed)
    want = {'id': sid, 'title': TITLE % seed, 'dict': 'skr2', 'ready_to_feed': 5.0, 'chunks': [{'at': 0.0, 'file': sid + '.gcode'}],
            'eof_at': 0.0, 'cost': {'per_command_ms': 0.0, 'per_1000_steps_ms': 0.0}, 'channels': ['m', 'k', 's', 'e', 't'],
            'expect': {'end': 'eof_restart'}}
    if sorted(scn) != sorted(list(want) + ['config', 'probe_surface']) or any(scn[k] != v for k, v in want.items()):
        return 'the scenario differs from the one of 5.6'
    cfg = scn['config']
    if sorted(cfg) != ['autosave', 'kind', 'path'] or cfg['kind'] != 'file' or cfg['path'] != CONFIG:
        return 'config is not bare_mesh.kcfg plus autosave'
    why = kc_scn._check_autosave(cfg['autosave']) or kc_scn._check_surface(scn['probe_surface'])
    if why:
        return why
    opts = {}
    for it in cfg['autosave']:
        if it['section'] != 'bed_mesh' or it['option'] not in AUTOSAVE_OPTIONS or it['option'] in opts:
            return 'autosave item %s/%s outside the domain' % (it['section'], it['option'])
        opts[it['option']] = it['value']
    if not 0.0 <= float(opts.get('bicubic_tension', '0.2')) <= 2.0:
        return 'bicubic_tension outside 0..2'
    if ('fade_start' in opts) != ('fade_end' in opts):
        return 'fade_start and fade_end go together'
    fade_dist = float(opts['fade_end']) - float(opts['fade_start']) if 'fade_start' in opts else None
    if fade_dist is not None and not fade_dist > 0:
        return 'fade_start is not below fade_end'
    why = kc_fuzz_moves.check_text(text)
    if why:
        return why
    lines = text.split('\n')[:-1]
    if tuple(lines[:2]) != HEADER or not lines[2].startswith('BED_MESH_CALIBRATE PROFILE='):
        return 'the program does not start %s / %s / BED_MESH_CALIBRATE PROFILE=' % HEADER
    cmd, p = parse(lines[2])
    try:
        count = tuple(int(v) for v in p['PROBE_COUNT'].split(','))
        pps = tuple(int(v) for v in p['MESH_PPS'].split(','))
        if ('MESH_MIN' in p) != ('MESH_MAX' in p):
            return 'MESH_MIN and MESH_MAX go together'
        mesh_min, mesh_max = (_xy(p['MESH_MIN']), _xy(p['MESH_MAX'])) if 'MESH_MIN' in p else (CFG_MIN, CFG_MAX)
        zref = _xy(opts['zero_reference_position']) if 'zero_reference_position' in opts else None
    except (KeyError, ValueError):
        return 'BED_MESH_CALIBRATE parameters outside the domain'
    if len(count) != 2 or not all(3 <= c <= 6 for c in count) or len(pps) != 2 or not all(0 <= v <= 3 for v in pps):
        return 'PROBE_COUNT or MESH_PPS outside the domain'
    if p.get('ALGORITHM') not in ALGORITHMS:
        return 'ALGORITHM outside the domain'
    x_dist, y_dist, _ = mesh_points(count, mesh_min, mesh_max)
    if x_dist < 1 or y_dist < 1:
        return 'mesh points closer than 1 mm'
    path = nozzle_path(count, mesh_min, mesh_max, zref)
    if not all(0.0 <= x <= LIMIT and 0.0 <= y <= LIMIT for x, y in path):
        return 'a nozzle position outside 0..200'
    zs = [surface.evaluate(scn['probe_surface'], x, y) for x, y in path]
    if not all(z > 0 for z in zs):
        return 'a surface value at or below 0'
    if fade_dist is not None and not max(abs(z - Z_OFFSET) for z in zs) < fade_dist:
        return 'the mesh reaches outside the fade distance'
    moves = ops = 0
    for line in lines[3:]:
        cmd, p = parse(line)
        if cmd == 'G1':
            moves += 1
            try:
                x, y, z = (float(p[k]) for k in 'XYZ')
            except (KeyError, ValueError):
                return 'a G1 without X, Y and Z'
            if not (0.0 <= x <= LIMIT and 0.0 <= y <= LIMIT and Z_MIN_MOVE <= z <= LIMIT) or ('F' in p and not float(p['F']) > 0):
                return 'G1 outside the domain: %s' % line
        elif cmd in OPS:
            ops += 1
        else:
            return '%s is not a command of the domain' % cmd
    if not 2 <= moves <= 6 or ops > 1:
        return '%d G1 moves and %d mesh commands' % (moves, ops)
    return None


def main(argv=None):
    return kc_fuzz_moves.cli(sys.argv[1:] if argv is None else argv, sys.modules[__name__])


if __name__ == '__main__':
    sys.exit(main())
