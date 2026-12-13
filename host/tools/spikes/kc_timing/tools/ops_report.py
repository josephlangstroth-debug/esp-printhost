#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""ops_report: the operation-count lines of the P10 chip log (contract 5.4 GCH counter table) -> opcounts-<scenario>.json, a table, and
the load estimate of the chip check.

    ops_report.py parse <chip log>... --out-dir <dir>
    ops_report.py estimate <opcounts-*.json>... --speed <mm/s>

The chip image prints, per scenario, from driver_core.c:
    ops scenario=<id> axis=<X|Y|Z|E> steps=<n> adddf3=<n> subdf3=<n> muldf3=<n> divdf3=<n> cmp=<n> conv=<n> total=<n> per_step=<f.2>
    ops-note scenario=<id> shaper=<yes|no>
    ops-other scenario=<id> total=<n>
parse reads them from the logs (one scenario per log in practice; lines of several scenarios are grouped), checks that total is the sum of
its parts, and writes <dir>/opcounts-<scenario>.json with the keys scenario, shaper (true when the shaper cost is inside the X/Y rows),
axes ({"X": {steps, adddf3, subdf3, muldf3, divdf3, cmp, conv, total}, ...}) and other_total. A scenario whose log has no ops line has
its old opcounts file removed (a stale count must not stand for a missing one) and is a FAIL line, like a malformed line, a repeated
axis, or a missing ops-note or ops-other line. The table lines end [ok] or [FAIL: ...]; per_step is printed next to the assumption of
SPEC 5.9 (X, Y and Z about 30, the extruder with pressure advance about 155) as text only.

estimate prices the counts with SPEC 5.9's assumed cycles on the 240 MHz core: 60 per add, sub, compare and conversion, 100 per mul, 170
per div. It is an ESTIMATE: no soft-double cost per operation was measured.

Exit codes: 0 ok, 1 a FAIL table line, 2 usage.
"""
import argparse
import glob
import json
import os
import re
import sys
from fractions import Fraction

PARTS = ('adddf3', 'subdf3', 'muldf3', 'divdf3', 'cmp', 'conv')
FIELDS = ('steps',) + PARTS + ('total',)
AXES = 'XYZE'
SPEC_ASSUMED = {'X': 'about 30', 'Y': 'about 30', 'Z': 'about 30', 'E': 'about 155 with pressure advance'}

CLOCK_HZ = 240_000_000
CYCLES = {'adddf3': 60, 'subdf3': 60, 'cmp': 60, 'conv': 60, 'muldf3': 100, 'divdf3': 170}   # SPEC 5.9, assumed
# steps per mm of the D2 scenarios (X, Y: 1/320 mm per step; E: extrusion ratio 0.0165 of the path at 2298.03 steps/mm); Z has no entry: a speed along
# Z is not a print speed, so the estimate gives its cycles per step and steps per second per core but no load
STEPS_PER_MM = {'X': Fraction(320), 'Y': Fraction(320), 'E': Fraction('0.0165') * Fraction('2298.03')}

OPS_RE = re.compile(r'^ops scenario=(\S+) axis=([XYZE]) ' + ' '.join(r'%s=(\d+)' % k for k in FIELDS) + r' per_step=(\d+\.\d\d)$')
NOTE_RE = re.compile(r'^ops-note scenario=(\S+) shaper=(yes|no)$')
OTHER_RE = re.compile(r'^ops-other scenario=(\S+) total=(\d+)$')


def parse_ops(line):
    """One "ops" line -> (scenario, axis, {"steps":.., "adddf3":.., ..., "total":..}), the eight counts as integers. ValueError if the
    line is not an ops line or its total is not adddf3+subdf3+muldf3+divdf3+cmp+conv."""
    m = OPS_RE.match(line.rstrip("\r\n"))
    if not m:
        raise ValueError("not an ops line: %r" % line.rstrip("\r\n"))
    vals = dict(zip(FIELDS, (int(x) for x in m.groups()[2:2 + len(FIELDS)])))
    want = sum(vals[k] for k in PARTS)
    if vals["total"] != want:
        raise ValueError("total=%d is not the sum of its parts %d" % (vals["total"], want))
    return m.group(1), m.group(2), vals


def parse_line(line):
    """The eight counts of one "ops" line (see parse_ops)."""
    return parse_ops(line)[2]


def per_step(c):
    """total*100/steps in integer arithmetic, printed f.2 as the driver does ('0.00' without steps)."""
    ps = c['total'] * 100 // c['steps'] if c['steps'] else 0
    return '%d.%02d' % (ps // 100, ps % 100)


def read_log(path):
    """{scenario: {"axes": {axis: counts}, "shaper": bool|None, "other": int|None}} of one chip log; ValueError on a bad line."""
    out = {}
    with open(path, 'rb') as f:
        text = f.read().decode('utf-8', errors='replace')
    for line in text.splitlines():
        if line.startswith('ops scenario='):
            sid, axis, counts = parse_ops(line)
            sc = out.setdefault(sid, {'axes': {}, 'shaper': None, 'other': None})
            if axis in sc['axes']:
                raise ValueError('scenario %s: axis %s twice in one log (a boot loop or two runs?)' % (sid, axis))
            sc['axes'][axis] = counts
        elif line.startswith('ops-note '):
            m = NOTE_RE.match(line)
            if not m:
                raise ValueError('bad ops-note line: %r' % line)
            out.setdefault(m.group(1), {'axes': {}, 'shaper': None, 'other': None})['shaper'] = m.group(2) == 'yes'
        elif line.startswith('ops-other '):
            m = OTHER_RE.match(line)
            if not m:
                raise ValueError('bad ops-other line: %r' % line)
            out.setdefault(m.group(1), {'axes': {}, 'shaper': None, 'other': None})['other'] = int(m.group(2))
    return out


def scenario_of_name(path):
    """qemu-<id>.log -> <id>, else the file name without its extension."""
    base = os.path.basename(path)
    m = re.match(r'^qemu-(.+)\.log$', base)
    return m.group(1) if m else os.path.splitext(base)[0]


def json_path(out_dir, sid):
    return os.path.join(out_dir, 'opcounts-%s.json' % sid)


def parse(logs, out_dir):
    """Prints the table, writes the json files; returns the number of FAIL lines."""
    os.makedirs(out_dir, exist_ok=True)
    fails = 0
    for path in logs:
        try:
            found = read_log(path)
        except (OSError, ValueError) as e:
            sid = scenario_of_name(path)
            if os.path.exists(json_path(out_dir, sid)):
                os.remove(json_path(out_dir, sid))
            print('opcounts %s [FAIL: %s: %s]' % (sid, os.path.basename(path), e))
            fails += 1
            continue
        if not found:
            sid = scenario_of_name(path)
            if os.path.exists(json_path(out_dir, sid)):
                os.remove(json_path(out_dir, sid))
            print('opcounts %s [FAIL: no ops line in %s]' % (sid, os.path.basename(path)))
            fails += 1
            continue
        for sid in sorted(found):
            sc = found[sid]
            if os.path.exists(json_path(out_dir, sid)):
                os.remove(json_path(out_dir, sid))
            if not sc['axes']:
                print('opcounts %s [FAIL: no ops line, only a note or an other count]' % sid)
                fails += 1
                continue
            if sc['shaper'] is None or sc['other'] is None:
                print('opcounts %s [FAIL: no %s line]' % (sid, 'ops-note' if sc['shaper'] is None else 'ops-other'))
                fails += 1
                continue
            axes = {a: sc['axes'][a] for a in AXES if a in sc['axes']}
            with open(json_path(out_dir, sid), 'w') as f:
                json.dump({'scenario': sid, 'shaper': sc['shaper'], 'axes': axes, 'other_total': sc['other']}, f, indent=1)
                f.write('\n')
            print('opcounts %s shaper=%s other=%d [ok]' % (sid, 'yes' if sc['shaper'] else 'no', sc['other']))
            for a, c in axes.items():
                print('opcounts %s axis=%s steps=%d adddf3=%d subdf3=%d muldf3=%d divdf3=%d cmp=%d conv=%d total=%d per_step=%s '
                      '(SPEC 5.9 assumes %s) [ok]' % (sid, a, c['steps'], c['adddf3'], c['subdf3'], c['muldf3'], c['divdf3'], c['cmp'],
                                                      c['conv'], c['total'], per_step(c), SPEC_ASSUMED[a]))
    return fails


def cycles_per_step(c):
    """Assumed core cycles per step of one axis row (a Fraction), or None without steps."""
    if not c['steps']:
        return None
    cyc = sum(CYCLES[k] * c[k] for k in PARTS)
    return Fraction(cyc, c['steps'])


def estimate_rows(doc, speed):
    """The estimate of one opcounts document at speed mm/s (a Fraction or a number string): a list of dicts, one per axis, with
    cycles_per_step, steps_per_s_core (steps one core could make per second), steps_per_s (the demand at that speed along one axis),
    load_1core and load_2core (demand / capacity; two ideal cores halve it), diag_steps_per_s (45 degree XY diagonal, X and Y rows)."""
    speed = Fraction(str(speed))
    rows = []
    for a in AXES:
        c = doc['axes'].get(a)
        if c is None:
            continue
        cps = cycles_per_step(c)
        row = {'axis': a, 'cycles_per_step': cps}
        demand = speed * STEPS_PER_MM[a] if a in STEPS_PER_MM else None
        row['steps_per_s'] = demand
        if cps:
            row['steps_per_s_core'] = Fraction(CLOCK_HZ) / cps
            row['load_1core'] = demand * cps / CLOCK_HZ if demand is not None else None
            row['load_2core'] = row['load_1core'] / 2 if demand is not None else None
        else:
            row['steps_per_s_core'] = row['load_1core'] = row['load_2core'] = None
        if a in 'XY':
            # at 45 degrees each of X and Y moves speed/sqrt(2) of the path; 33,941 steps/s per axis at 150 mm/s and 320 steps/mm
            row['diag_steps_per_s'] = float(speed) / (2 ** 0.5) * float(STEPS_PER_MM[a])
        rows.append(row)
    return rows


def fnum(x, digits=2):
    return 'n/a' if x is None else ('%.*f' % (digits, float(x)))


def estimate(files, speed):
    """Prints the ESTIMATE table; returns the number of unreadable files."""
    fails = 0
    print('ESTIMATE (SPEC 5.9 assumed cycles: 60 per add/sub/compare/convert, 100 per mul, 170 per div, %d MHz; not measured)'
          % (CLOCK_HZ // 1_000_000))
    for path in files:
        try:
            with open(path) as f:
                doc = json.load(f)
            rows = estimate_rows(doc, speed)
        except (OSError, ValueError, KeyError) as e:
            print('estimate %s [FAIL: %s]' % (os.path.basename(path), e))
            fails += 1
            continue
        for r in rows:
            diag = ' diag_steps_per_s=%d' % round(r['diag_steps_per_s']) if 'diag_steps_per_s' in r else ''
            print('estimate %s axis=%s shaper=%s cycles_per_step=%s steps_per_s_core=%s demand_steps_per_s=%s%s load_1core=%s load_2core=%s'
                  % (doc['scenario'], r['axis'], 'yes' if doc.get('shaper') else 'no', fnum(r['cycles_per_step']),
                     fnum(r['steps_per_s_core'], 0), fnum(r['steps_per_s'], 0), diag, fnum(r['load_1core']), fnum(r['load_2core'])))
    return fails


def main(argv):
    ap = argparse.ArgumentParser(description='operation counts of the P10 chip logs')
    sub = ap.add_subparsers(dest='cmd', required=True)
    p = sub.add_parser('parse')
    p.add_argument('logs', nargs='+')
    p.add_argument('--out-dir', required=True)
    e = sub.add_parser('estimate')
    e.add_argument('files', nargs='+')
    e.add_argument('--speed', required=True, help='mm/s along one axis')
    args = ap.parse_args(argv)
    if args.cmd == 'parse':
        return 1 if parse(args.logs, args.out_dir) else 0
    files = [f for pat in args.files for f in (sorted(glob.glob(pat)) or [pat])]
    return 1 if estimate(files, args.speed) else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
