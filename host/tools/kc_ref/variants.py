#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""variants: private copies of the pinned Klipper with the numeric sensitivity patches of SPEC 5.7 and 5.8.8, and the `record` variant
(contract 4.7 V3, 5.1). Standard library only; runs inside the noble sandbox (the chelper build of `fma` and `all` needs gcc and cffi).

  variants.py make --variant base|fma|pow2mul|sumnaive|all|record --inputs <KC_INPUTS> --dest <dir>

`--dest` receives a private copy of $KC_INPUTS/klipper's `klippy` directory (`<dest>/klippy`, the RatOS symlinks kept) and the marker
`<dest>/.kc_variant.json`; kc_ref.py --variant V uses $KC_VARIANTS/V/klipper, which it makes on first use through `ensure` (a temporary
sibling directory and one rename, so parallel first uses cannot see a half-made copy).

  fma       chelper/__init__.py SSE_FLAGS gets `-mfma -ffp-contract=fast`, c_helper.so is deleted and rebuilt (one chelper.get_ffi() call)
  pow2mul   every `x**2` site of SITES in toolhead.py and kinematics/extruder.py becomes `kc_record.mul2(site, x)` = `x*x` (counts the call)
  sumnaive  a left-to-right `sum` is inserted into toolhead.py extras/homing.py extras/bed_mesh.py extras/probe.py after the first blank line
            that follows their first import (setup_var.sh, Python 3.11 semantics; counts the calls per file as `<file>:sum`)
  all       fma + pow2mul + sumnaive
  record    every site of SITES calls a recording helper that returns exactly what the original expression returned
  base      the copy without a patch

The replaced sites come from SITES by (file, line, old_text), never by a regular expression over a whole file: a site that is not on its
line exactly once (an identifier character or a dot in front of it counts as another token) is exit 3 `variants: site <file>:<line> not found`.
`kc_record.py`, written into the copy, counts the calls through each replaced site (`kc_record.hits()`, kc_ref.py puts it into meta.json as
`variant_hits`) and, when the environment variable KC_RECORD_OUT names a file, appends one JSON line per call: {"site","fn","x"|"xs"[,"n"]}
with doubles as hex floats (`float.hex()`), integers as JSON integers, `fn` one of the 13 kinds pow2 pow3 sum round log exp mathpow int
sqrt tan acos degrees radians (KINDS; the last six since plan 3 T0.6, contract 9 T0.6 and D7).

Exit codes: 0 done; 2 usage or input error; 3 a site is missing or the chelper build failed.
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
VARIANTS = ('base', 'fma', 'pow2mul', 'sumnaive', 'all', 'record')
MARKER = '.kc_variant.json'
KC_TREE_KEY = 'input:klipper-tree'

FMA_FLAGS_OLD = 'SSE_FLAGS = "-mfpmath=sse -msse2"'
FMA_FLAGS_NEW = 'SSE_FLAGS = "-mfpmath=sse -msse2 -mfma -ffp-contract=fast"'
FMA_SITE = ('chelper/__init__.py', 18)
SUM_FILES = ('toolhead.py', 'extras/homing.py', 'extras/bed_mesh.py', 'extras/probe.py')
POW2MUL_FILES = ('toolhead.py', 'kinematics/extruder.py')

# (file below klippy/, 1-based line of the pinned Klipper 2817b348, kind, text of the site on that line). Kinds: KINDS (pow2 pow3 sum
# round log exp mathpow, then int sqrt tan acos degrees radians). SPEC 5.7: x**2 (toolhead 46 52 60 616, extruder 148 149 234, the
# bed_mesh sqrt terms), sum (toolhead 25, homing 58 205, bed_mesh 721 1315 1493, probe 21), round (bed_mesh 680 1404 1409 1498, heaters 144), the thermistor x**3 / y**2 (26 54 64) and math.log, math.exp,
# math.pow (23-25 45 53 65 68). bed_mesh 1493 holds two float sums (the outer one adds the row sums); the integer sum of line 1494 is no site.
# Plan 3 T0.6 (contract 9 T0.6, D7) adds the last 11 rows: the int and sqrt sites that plan 2 ported with py_int and py_sqrt (mcu 523-524,
# tmc2130 142 149, toolhead 617) and the sites that plan 3 ports through the D7 functions (skew_correction 16 86 95, force_move 11); the text
# is the call prefix, the arguments follow on the line or the next, and two sites of one line are replaced in table order. Not recorded:
# the rapid-scan sites of bed_mesh 1177 to 1208 (atan, degrees, radians, sin, cos: unreachable in plan 3, D34), mcu 525 (math.ceil is exact)
# and named_offsets (RatOS Python outside the Klipper tree: isclose has vector families only). RECORDER_EXEMPT lists the table rows that
# test_sites_follow_the_table would otherwise require.
SITES = (
    ('toolhead.py', 25, 'sum', 'sum([d*d for d in axes_d[:3]])'),
    ('toolhead.py', 46, 'pow2', 'velocity**2'),
    ('toolhead.py', 52, 'pow2', 'speed**2'),
    ('toolhead.py', 60, 'pow2', 'speed**2'),
    ('toolhead.py', 616, 'pow2', 'self.square_corner_velocity**2'),
    ('kinematics/extruder.py', 148, 'pow2', '(filament_diameter * .5)**2'),
    ('kinematics/extruder.py', 149, 'pow2', 'self.nozzle_diameter**2'),
    ('kinematics/extruder.py', 234, 'pow2', '(self.instant_corner_v / abs(diff_r))**2'),
    ('extras/homing.py', 58, 'sum', 'sum([d*d for d in axes_d[:3]])'),
    ('extras/homing.py', 205, 'sum', 'sum([d*d for d in axes_d[:3]])'),
    ('extras/bed_mesh.py', 558, 'pow2', 'adjusted_mesh_size[0] ** 2'),
    ('extras/bed_mesh.py', 559, 'pow2', 'adjusted_mesh_size[1] ** 2'),
    ('extras/bed_mesh.py', 564, 'pow2', 'adapted_origin[0]**2'),
    ('extras/bed_mesh.py', 565, 'pow2', 'adapted_origin[1]**2'),
    ('extras/bed_mesh.py', 680, 'round', 'round(p[0], 2)'),
    ('extras/bed_mesh.py', 680, 'round', 'round(p[1], 2)'),
    ('extras/bed_mesh.py', 721, 'sum', 'sum([p[2] for p in positions[idx:idx+len(pts)]])'),
    ('extras/bed_mesh.py', 1315, 'sum', 'sum([d*d for d in axes_d[:3]])'),
    ('extras/bed_mesh.py', 1404, 'round', 'round(z, 6)'),
    ('extras/bed_mesh.py', 1409, 'round', 'round(z, 6)'),
    ('extras/bed_mesh.py', 1493, 'sum', 'sum([sum(x) for x in self.mesh_matrix])'),
    ('extras/bed_mesh.py', 1493, 'sum', 'sum(x)'),
    ('extras/bed_mesh.py', 1498, 'round', 'round(avg_z, 2)'),
    ('extras/probe.py', 21, 'sum', 'sum([pos[i] for pos in positions])'),
    ('extras/heaters.py', 144, 'round', 'round(smoothed_temp, 2)'),
    ('extras/thermistor.py', 23, 'log', 'math.log(r1)'),
    ('extras/thermistor.py', 24, 'log', 'math.log(r2)'),
    ('extras/thermistor.py', 25, 'log', 'math.log(r3)'),
    ('extras/thermistor.py', 26, 'pow3', 'ln_r1**3'),
    ('extras/thermistor.py', 26, 'pow3', 'ln_r2**3'),
    ('extras/thermistor.py', 26, 'pow3', 'ln_r3**3'),
    ('extras/thermistor.py', 45, 'log', 'math.log(r1)'),
    ('extras/thermistor.py', 53, 'log', 'math.log(r - self.inline_resistor)'),
    ('extras/thermistor.py', 54, 'pow3', 'ln_r**3'),
    ('extras/thermistor.py', 64, 'pow3', '(self.c2 / (3. * self.c3))**3'),
    ('extras/thermistor.py', 64, 'pow2', 'y**2'),
    ('extras/thermistor.py', 65, 'mathpow', 'math.pow(x - y, 1./3.)'),
    ('extras/thermistor.py', 65, 'mathpow', 'math.pow(x + y, 1./3.)'),
    ('extras/thermistor.py', 68, 'exp', 'math.exp(ln_r)'),
    ('mcu.py', 523, 'int', 'int('),
    ('mcu.py', 524, 'int', 'int('),
    ('extras/tmc2130.py', 142, 'int', 'int('),
    ('extras/tmc2130.py', 142, 'sqrt', 'math.sqrt('),
    ('extras/tmc2130.py', 149, 'sqrt', 'math.sqrt('),
    ('toolhead.py', 617, 'sqrt', 'math.sqrt('),
    ('extras/skew_correction.py', 16, 'tan', 'math.tan('),
    ('extras/skew_correction.py', 16, 'acos', 'math.acos('),
    ('extras/skew_correction.py', 86, 'degrees', 'math.degrees('),
    ('extras/skew_correction.py', 95, 'degrees', 'math.degrees('),
    ('extras/force_move.py', 11, 'radians', 'math.radians('),
)
KINDS = ('pow2', 'pow3', 'sum', 'round', 'log', 'exp', 'mathpow', 'int', 'sqrt', 'tan', 'acos', 'degrees', 'radians')
CALL_PREFIX = {'sum': 'sum(', 'round': 'round(', 'log': 'math.log(', 'exp': 'math.exp(', 'mathpow': 'math.pow(', 'int': 'int(',
               'sqrt': 'math.sqrt(', 'tan': 'math.tan(', 'acos': 'math.acos(', 'degrees': 'math.degrees(', 'radians': 'math.radians('}
# rows of numerics_sites.txt that test_sites_follow_the_table would require and that are not recorded: (file, line, reason)
RAPID_SCAN = 'rapid scan, unreachable in plan 3 (D34)'
EXACT = 'exact operation'
RECORDER_EXEMPT = (
    ('extras/bed_mesh.py', 414, EXACT),
    ('extras/bed_mesh.py', 535, EXACT),
    ('extras/bed_mesh.py', 537, EXACT),
    ('extras/bed_mesh.py', 599, EXACT),
    ('extras/bed_mesh.py', 935, EXACT),
    ('extras/bed_mesh.py', 936, EXACT),
    ('extras/bed_mesh.py', 984, EXACT),
    ('extras/bed_mesh.py', 1177, RAPID_SCAN),
    ('extras/bed_mesh.py', 1206, RAPID_SCAN),
    ('extras/bed_mesh.py', 1207, RAPID_SCAN),
    ('extras/bed_mesh.py', 1208, RAPID_SCAN),
    ('extras/bed_mesh.py', 1494, 'integer sum, no float input'),
    ('extras/bed_mesh.py', 1515, EXACT),
    ('extras/force_move.py', 24, 'pow2 site not in the 11 rows of contract 9 T0.6'),
)

RECORD_PY = '''# Written by host/tools/kc_ref/variants.py into the variant's klippy directory; not part of Klipper.
# Counts the calls through each replaced numeric site and, when KC_RECORD_OUT names a file, appends one JSON line per call.
import atexit
import json
import math
import os

_hits = {}
_fh = None
_opened = False


def hit(site):
    _hits[site] = _hits.get(site, 0) + 1


def hits():
    return dict(_hits)


def close():
    global _fh, _opened
    if _fh is not None:
        _fh.close()
    _fh, _opened = None, False


def _enc(v):
    if isinstance(v, float):
        return v.hex()
    if isinstance(v, (bool, int)):
        return int(v)
    raise TypeError('kc_record: cannot record %r' % (v,))


def _rec(site, fn, **kw):
    global _fh, _opened
    if not _opened:
        _opened = True
        path = os.environ.get('KC_RECORD_OUT')
        if path:
            _fh = open(path, 'a', encoding='ascii', newline='\\n')
            atexit.register(close)
    if _fh is not None:
        d = {'site': site, 'fn': fn}
        d.update(kw)
        _fh.write(json.dumps(d, separators=(',', ':')) + '\\n')


def mul2(site, x):
    hit(site)
    return x * x


def rec_pow2(site, x):
    hit(site)
    _rec(site, 'pow2', x=_enc(x))
    return x ** 2


def rec_pow3(site, x):
    hit(site)
    _rec(site, 'pow3', x=_enc(x))
    return x ** 3


def rec_sum(site, it, start=0):
    xs = list(it)
    hit(site)
    _rec(site, 'sum', xs=[_enc(v) for v in xs])
    return sum(xs, start)


def rec_round(site, x, n):
    hit(site)
    _rec(site, 'round', x=_enc(x), n=_enc(n))
    return round(x, n)


def rec_log(site, x):
    hit(site)
    _rec(site, 'log', x=_enc(x))
    return math.log(x)


def rec_exp(site, x):
    hit(site)
    _rec(site, 'exp', x=_enc(x))
    return math.exp(x)


def rec_mathpow(site, x, y):
    hit(site)
    if y == 1. / 3.:
        _rec(site, 'mathpow', x=_enc(x))
    else:
        _rec(site, 'mathpow', x=_enc(x), y=_enc(y))
    return math.pow(x, y)


def rec_int(site, x):
    hit(site)
    _rec(site, 'int', x=_enc(x))
    return int(x)


def rec_sqrt(site, x):
    hit(site)
    _rec(site, 'sqrt', x=_enc(x))
    return math.sqrt(x)


def rec_tan(site, x):
    hit(site)
    _rec(site, 'tan', x=_enc(x))
    return math.tan(x)


def rec_acos(site, x):
    hit(site)
    _rec(site, 'acos', x=_enc(x))
    return math.acos(x)


def rec_degrees(site, x):
    hit(site)
    _rec(site, 'degrees', x=_enc(x))
    return math.degrees(x)


def rec_radians(site, x):
    hit(site)
    _rec(site, 'radians', x=_enc(x))
    return math.radians(x)
'''

SUM_BLOCK = '''import kc_record as _kcr
def sum(it, start=0):
    _kcr.hit('%s:sum')
    s = start
    for x in it:
        s = s + x
    return s

'''


class VariantError(Exception):
    def __init__(self, code, msg):
        Exception.__init__(self, msg)
        self.code = code
        self.msg = msg


class Stale(Exception):
    pass


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()


def site_label(path, line):
    return '%s:%d' % (os.path.basename(path), line)


def site_missing(path, line):
    return VariantError(3, 'variants: site %s:%d not found' % (path, line))


def read_lines(path):
    with open(path, 'rb') as f:
        return f.read().decode('utf-8').splitlines(keepends=True)


def write_lines(path, lines):
    tmp = path + '.kc_tmp'
    with open(tmp, 'wb') as f:
        f.write(''.join(lines).encode('utf-8'))
    shutil.copymode(path, tmp)
    os.replace(tmp, path)


def find_site(line, old):
    """Index of `old` in `line` when it occurs exactly once as a token start (no identifier character or dot in front), else None."""
    hits = []
    i = line.find(old)
    while i >= 0:
        prev = line[i - 1] if i else ''
        if not (prev.isalnum() or prev in '_.'):
            hits.append(i)
        i = line.find(old, i + 1)
    return hits[0] if len(hits) == 1 else None


def replacement(kind, site, old, mode):
    """Text that replaces the site `old`; mode is 'record' or 'pow2mul'."""
    if kind in ('pow2', 'pow3'):
        m = re.match(r'^(.*?)\s*\*\*\s*(%s)$' % kind[-1], old)
        if m is None:
            raise ValueError('site %s (%s) is not an operand followed by **%s' % (site, old, kind[-1]))
        func = 'mul2' if mode == 'pow2mul' else 'rec_' + kind
        return "_kcr.%s('%s', %s)" % (func, site, m.group(1))
    prefix = CALL_PREFIX[kind]
    if not old.startswith(prefix):
        raise ValueError('site %s (%s) does not start with %s' % (site, old, prefix))
    return "_kcr.rec_%s('%s', %s" % (kind, site, old[len(prefix):])


def append_import(path, lines):
    """Append `; import kc_record as _kcr` to the first plain import line (no new line, so the SITES line numbers stay valid)."""
    for k, ln in enumerate(lines):
        if ln.startswith('import ') and '#' not in ln and not ln.rstrip('\r\n').endswith('\\'):
            lines[k] = ln.rstrip('\r\n') + '; import kc_record as _kcr' + ln[len(ln.rstrip('\r\n')):]
            return
    raise VariantError(3, 'variants: no import line in %s' % path)


def patch_sites(klippy, mode):
    """Replace the SITES of `mode` ('record': all; 'pow2mul': the pow2 sites of POW2MUL_FILES). Returns the number of replaced sites."""
    by_file = {}
    for path, line, kind, old in SITES:
        if mode == 'pow2mul' and (kind != 'pow2' or path not in POW2MUL_FILES):
            continue
        by_file.setdefault(path, []).append((line, kind, old))
    n = 0
    for path in sorted(by_file):
        full = os.path.join(klippy, path)
        if not os.path.isfile(full):
            raise site_missing(path, by_file[path][0][0])
        lines = read_lines(full)
        for line, kind, old in by_file[path]:        # table order: the inner sum of bed_mesh 1493 follows the outer one
            if line > len(lines):
                raise site_missing(path, line)
            at = find_site(lines[line - 1], old)
            if at is None:
                raise site_missing(path, line)
            new = replacement(kind, site_label(path, line), old, mode)
            lines[line - 1] = lines[line - 1][:at] + new + lines[line - 1][at + len(old):]
            n += 1
        append_import(path, lines)
        write_lines(full, lines)
    return n


def patch_sumnaive(klippy):
    for path in SUM_FILES:
        full = os.path.join(klippy, path)
        if not os.path.isfile(full):
            raise VariantError(3, 'variants: %s not found' % path)
        lines = read_lines(full)
        first = next((k for k, ln in enumerate(lines) if ln.startswith('import ') or ln.startswith('from ')), None)
        gap = None if first is None else next((k for k in range(first, len(lines)) if not lines[k].strip()), None)
        if gap is None:
            raise VariantError(3, 'variants: no place for the sum in %s' % path)
        lines[gap + 1:gap + 1] = [SUM_BLOCK % os.path.basename(path)]
        write_lines(full, lines)


def patch_fma(klippy):
    path, line = FMA_SITE
    full = os.path.join(klippy, path)
    lines = read_lines(full)
    if line > len(lines) or FMA_FLAGS_OLD not in lines[line - 1]:
        raise site_missing(path, line)
    lines[line - 1] = lines[line - 1].replace(FMA_FLAGS_OLD, FMA_FLAGS_NEW)
    write_lines(full, lines)
    so = os.path.join(klippy, 'chelper', 'c_helper.so')
    if os.path.lexists(so):
        os.unlink(so)
    code = 'import sys; sys.path.insert(0, sys.argv[1]); import chelper; chelper.get_ffi()'
    r = subprocess.run([sys.executable, '-c', code, klippy], capture_output=True, text=True, timeout=600)
    if r.returncode != 0 or not os.path.isfile(so):
        raise VariantError(3, 'variants: the chelper build of the fma variant failed: %s' % (r.stderr[-800:].strip() or r.stdout[-800:].strip()))


def vfmadd_count(so_path):
    """Number of vfmadd instructions that objdump -d finds in a shared object."""
    r = subprocess.run(['objdump', '-d', so_path], capture_output=True, text=True)
    if r.returncode != 0:
        raise VariantError(3, 'variants: objdump failed on %s: %s' % (so_path, r.stderr.strip()[-400:]))
    return sum(1 for ln in r.stdout.split('\n') if re.search(r'\tvfmadd\w*\s', ln))


def klipper_tree_hash(inputs):
    path = os.path.join(inputs, 'inputs.sha256')
    try:
        with open(path, encoding='utf-8') as f:
            for ln in f:
                digest, _, key = ln.rstrip('\n').partition('  ')
                if key == KC_TREE_KEY:
                    return digest
    except OSError:
        pass
    return ''


def marker_for(variant, inputs):
    return {'variant': variant, 'variants_sha256': sha256_file(os.path.abspath(__file__)), 'klipper_tree': klipper_tree_hash(inputs)}


def build(variant, inputs, tmp):
    """Make the variant in the (new) directory `tmp`."""
    if variant not in VARIANTS:
        raise VariantError(2, 'variants: unknown variant %r' % variant)
    src = os.path.join(inputs, 'klipper', 'klippy')
    if not os.path.isfile(os.path.join(src, 'klippy.py')):
        raise VariantError(2, 'variants: %s is not a Klipper klippy directory' % src)
    klippy = os.path.join(tmp, 'klippy')
    os.makedirs(tmp)
    shutil.copytree(src, klippy, symlinks=True, ignore=shutil.ignore_patterns('__pycache__', '*.pyc', '*.kc_tmp'))
    if variant != 'base':
        with open(os.path.join(klippy, 'kc_record.py'), 'w', encoding='ascii') as f:
            f.write(RECORD_PY)
    if variant in ('pow2mul', 'all'):
        patch_sites(klippy, 'pow2mul')
    if variant == 'record':
        patch_sites(klippy, 'record')
    if variant in ('sumnaive', 'all'):
        patch_sumnaive(klippy)
    if variant in ('fma', 'all'):
        patch_fma(klippy)
    with open(os.path.join(tmp, MARKER), 'w', encoding='ascii') as f:
        json.dump(marker_for(variant, inputs), f, sort_keys=True)
        f.write('\n')


def make(variant, inputs, dest, replace=True):
    """Make `dest` (a private copy of the inputs' Klipper with the variant's patches) through a temporary sibling and one rename. With
    replace=False an existing dest is kept when it carries the same marker (a concurrent first use), else Stale is raised."""
    dest = os.path.abspath(dest)
    parent = os.path.dirname(dest)
    os.makedirs(parent, exist_ok=True)
    tmp = '%s.tmp.%d' % (dest, os.getpid())
    shutil.rmtree(tmp, ignore_errors=True)
    try:
        build(variant, inputs, tmp)
        if replace and os.path.lexists(dest):
            shutil.rmtree(dest)
        try:
            os.rename(tmp, dest)
        except OSError:
            if replace or not os.path.isdir(dest):
                raise
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    check_marker(variant, inputs, dest)
    return dest


def check_marker(variant, inputs, dest):
    try:
        with open(os.path.join(dest, MARKER), encoding='ascii') as f:
            got = json.load(f)
    except (OSError, ValueError):
        raise Stale('variant %s: %s has no readable %s' % (variant, dest, MARKER))
    want = marker_for(variant, inputs)
    if got != want:
        raise Stale('variant %s: %s was made by other code or inputs (%s)' % (
            variant, dest, ', '.join(k for k in sorted(want) if got.get(k) != want[k])))


def ensure(variant, inputs, dest):
    """The variant directory of a kc_ref run: made on first use, checked against its marker afterwards (Stale when it no longer matches)."""
    if os.path.isdir(dest):
        check_marker(variant, inputs, dest)
        return dest
    return make(variant, inputs, dest, replace=False)


class _Parser(argparse.ArgumentParser):
    def error(self, message):
        self.print_usage(sys.stderr)
        print('variants: %s' % message, file=sys.stderr)
        raise SystemExit(2)


def main(argv=None):
    p = _Parser(prog='variants.py', description=__doc__.split('\n')[0])
    sub = p.add_subparsers(dest='cmd')
    m = sub.add_parser('make')
    m.add_argument('--variant', required=True, choices=VARIANTS)
    m.add_argument('--inputs', required=True)
    m.add_argument('--dest', required=True)
    try:
        a = p.parse_args(argv)
    except SystemExit as e:
        return e.code if isinstance(e.code, int) else 2
    if a.cmd != 'make':
        p.print_usage(sys.stderr)
        return 2
    try:
        make(a.variant, a.inputs, a.dest)
    except VariantError as e:
        print(e.msg, file=sys.stderr)
        return e.code
    except (OSError, shutil.Error, subprocess.SubprocessError) as e:
        print('variants: %s' % e, file=sys.stderr)
        return 2
    except Stale as e:
        print('variants: STALE %s' % e, file=sys.stderr)
        return 3
    print('variants: made %s in %s' % (a.variant, a.dest))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
