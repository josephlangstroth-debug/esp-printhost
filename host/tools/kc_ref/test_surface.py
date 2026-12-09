# SPDX-License-Identifier: GPL-3.0-only
# Test of surface.py, the probe seam S1 (contract 5.4, D5, D27): the closed-form families, splitmix64, the --vectors output and the committed
# host/test/kc/vectors/surface.vec, install() on a fake extras.probe, kc_ref.wire_surface, and one real kc_ref run over bare_mesh.kcfg (RealRun,
# T0.8: the only case that runs Klipper, in-process). Runs inside the noble sandbox
# (the cwd is the copy root, $KC_INPUTS and $KC_WORK are set):
#   KN --name s2-p4-base-t04-surface --cpus 2 --time 25 -- 'python -m unittest discover -s host/tools/kc_ref -p "test_surface.py"'
import contextlib
import gc
import hashlib
import io
import json
import os
import shutil
import struct
import sys
import tempfile
import types
import unittest
import warnings
from fractions import Fraction
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kc_ref  # noqa: E402
import kc_scn  # noqa: E402
import surface  # noqa: E402

VEC = os.path.normpath(os.path.join(HERE, '..', '..', 'test', 'kc', 'vectors', 'surface.vec'))
VEC_SHA256 = 'd0b92c27cedb99064273d7e764106636621f34854ba7af81cb1d64533b71260e'     # sha256 of the --vectors output (measured on the cluster, T0.4 Part C Step 4)
A15 = '0x1.8000000000000p+0'
A125 = '0x1.4000000000000p+0'
B = '0x1.0000000000000p-10'
B14 = '0x1.0000000000000p-14'
C = '-0x1.0000000000000p-11'
CXY = '0x1.9000000000000p+6'
AMP20 = '0x1.0000000000000p-20'
ZERO = '0x0.0p+0'
FLAT = {'family': 'flat', 'a': A15}
PLANE = {'family': 'plane', 'a': A15, 'b': B, 'c': C}
BOWL = {'family': 'bowl', 'a': A15, 'b': B14, 'cx': CXY, 'cy': CXY}
NOISE = {'family': 'noise', 'a': A15, 'b': B, 'c': C, 'amp': AMP20, 'seed': 12345}
POINTS = ((0.25, 0.5), (8.0, 4.0), (100.0, 100.0), (199.75, 0.0), (0.0, 190.5))
M64 = (1 << 64) - 1


def frac(p):
    return Fraction.from_float(float.fromhex(p))


def exact(spec, x, y):
    """The family formula of contract 5.4 in exact rational arithmetic, rounded once to a double."""
    x, y = Fraction.from_float(x), Fraction.from_float(y)
    fam = spec['family']
    if fam == 'flat':
        z = frac(spec['a'])
    elif fam == 'plane':
        z = frac(spec['a']) + frac(spec['b']) * x + frac(spec['c']) * y
    else:
        dx, dy = x - frac(spec['cx']), y - frac(spec['cy'])
        z = frac(spec['a']) + frac(spec['b']) * (dx * dx + dy * dy)
    return float(z)


def sm(v):
    """splitmix64, written out again from contract 5.4."""
    v = (v + 0x9E3779B97F4A7C15) & M64
    z = ((v ^ (v >> 30)) * 0xBF58476D1CE4E5B9) & M64
    z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & M64
    return z ^ (z >> 31)


def bits(v):
    return struct.unpack('<Q', struct.pack('<d', v))[0]


def noise_formula(spec, x, y):
    a, b, c, amp = (float.fromhex(spec[k]) for k in ('a', 'b', 'c', 'amp'))
    h = sm(sm(bits(x) ^ spec['seed']) ^ bits(y))
    u = (h >> 11) * 2.0**-52 - 1.0
    return ((a + b * x) + c * y) + amp * u


def vec_point(k):
    return k * 3.7 + 0.25, (49 - k) * 3.9 + 0.5


def vectors_text():
    out = io.StringIO()
    with contextlib.redirect_stdout(out):
        rc = surface.main(['--vectors'])
    return rc, out.getvalue()


class Families(unittest.TestCase):
    def test_flat_plane_bowl_are_exact(self):
        for spec in (FLAT, PLANE, BOWL):
            for x, y in POINTS:
                self.assertEqual(surface.evaluate(spec, x, y).hex(), exact(spec, x, y).hex(), (spec['family'], x, y))

    def test_plane_at_100_100(self):
        spec = dict(PLANE, a=A125)
        self.assertEqual(surface.evaluate(spec, 100.0, 100.0), 1.298828125)       # 1.25 + 0.09765625 - 0.048828125

    def test_the_families_are_those_of_kc_scn(self):
        for spec in (FLAT, PLANE, BOWL, NOISE):
            self.assertEqual(tuple(k for k in spec if k != 'family'), kc_scn.PROBE_FAMILIES[spec['family']])
            self.assertIsNone(kc_scn._check_surface(spec))


class Noise(unittest.TestCase):
    def test_splitmix64_seed_zero(self):
        self.assertEqual(surface.splitmix64(0), 0xE220A8397B1DCDAF)      # the published first output of state 0
        self.assertEqual(surface.splitmix64(0), surface.splitmix64(0))   # a pure function of the state

    def test_noise_amp_zero_equals_plane(self):
        quiet = dict(NOISE, amp=ZERO)
        for k in range(50):
            x, y = vec_point(k)
            self.assertEqual(surface.evaluate(quiet, x, y).hex(), surface.evaluate(PLANE, x, y).hex(), (x, y))

    def test_noise_matches_independent_formula(self):
        for k in range(50):
            x, y = vec_point(k)
            spec = dict(NOISE, seed=k * 7919 + 1)
            self.assertEqual(surface.evaluate(spec, x, y).hex(), noise_formula(spec, x, y).hex(), (x, y))

    def test_u_in_range_over_1000_points(self):
        unit = {'family': 'noise', 'a': ZERO, 'b': ZERO, 'c': ZERO, 'amp': '0x1.0000000000000p+0', 'seed': 0}
        seen = set()
        for k in range(1000):
            spec = dict(unit, seed=k * 104729)
            u = surface.evaluate(spec, k * 0.37 + 0.125, (999 - k) * 0.19 + 0.5)     # 0 + 0*x + 0*y + 1.0*u is u
            self.assertTrue(-1.0 <= u < 1.0, (k, u))
            seen.add(u)
        self.assertGreater(len(seen), 990)


class Vectors(unittest.TestCase):
    def test_vectors_are_200_lines_in_family_order(self):
        rc, text = vectors_text()
        self.assertEqual(rc, 0)
        self.assertTrue(text.endswith('\n'))
        lines = text.split('\n')[:-1]
        self.assertEqual(len(lines), 200)
        self.assertEqual([ln.split(' ')[0] for ln in lines], ['flat'] * 50 + ['plane'] * 50 + ['bowl'] * 50 + ['noise'] * 50)
        params = {'flat': [A15], 'plane': [A15, B, C], 'bowl': [A15, B14, CXY, CXY], 'noise': [A15, B, C, AMP20]}
        for i, ln in enumerate(lines):
            f = ln.split(' ')
            fam, k = f[0], i % 50
            names = kc_scn.PROBE_FAMILIES[fam]
            self.assertEqual(len(f), 1 + len(names) + 3, ln)
            want = params[fam] + ([str(k * 7919 + 1)] if fam == 'noise' else [])
            self.assertEqual(f[1:1 + len(names)], want, ln)
            x, y = vec_point(k)
            self.assertEqual(f[-3:-1], [x.hex(), y.hex()], ln)
            spec = {'family': fam}
            spec.update((n, int(v) if n == 'seed' else v) for n, v in zip(names, f[1:1 + len(names)]))
            self.assertEqual(f[-1], surface.evaluate(spec, x, y).hex(), ln)

    def test_vectors_sha256_is_pinned(self):
        rc, text = vectors_text()
        self.assertEqual(hashlib.sha256(text.encode('ascii')).hexdigest(), VEC_SHA256)

    def test_committed_file_equals_the_output(self):
        rc, text = vectors_text()
        with open(VEC, 'rb') as f:
            self.assertEqual(f.read(), text.encode('ascii'))

    def test_usage(self):
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            self.assertEqual(surface.main([]), 2)
            self.assertEqual(surface.main(['--nope']), 2)


def fake_probe():
    """A module standing in for extras.probe, whose ProbeSessionHelper.run_probe must not run."""
    mod = types.ModuleType('extras.probe')

    class ProbeSessionHelper:
        def __init__(self):
            self.results = []

        def run_probe(self, gcmd):
            raise AssertionError('the original run_probe ran')

    mod.ProbeSessionHelper = ProbeSessionHelper
    return mod


class FakeToolhead:
    def get_position(self):
        return [12.5, 7.25, 3.0, 0.0]


class FakePrinter:
    def lookup_object(self, name):
        if name != 'toolhead':
            raise KeyError(name)
        return FakeToolhead()


class Install(unittest.TestCase):
    def test_install_replaces_run_probe(self):
        mod = fake_probe()
        with mock.patch.dict(sys.modules, {'extras': types.ModuleType('extras'), 'extras.probe': mod}):
            surface.CALLS = 0
            surface.install(FakePrinter(), PLANE)
            helper = mod.ProbeSessionHelper()
            helper.run_probe(None)
            self.assertEqual(helper.results, [[12.5, 7.25, surface.evaluate(PLANE, 12.5, 7.25)]])
            self.assertEqual(surface.CALLS, 1)
            helper.run_probe(None)
            self.assertEqual(len(helper.results), 2)
            self.assertEqual(surface.CALLS, 2)


class Wire(unittest.TestCase):
    def fake_klippy(self, log, mod):
        class Printer:
            def run(self):
                log.append(mod.ProbeSessionHelper.run_probe)       # what run_probe is when the original run starts
                return 'exit'
        return types.SimpleNamespace(Printer=Printer)

    def test_no_key_leaves_run_alone(self):
        log, mod = [], fake_probe()
        klippy = self.fake_klippy(log, mod)
        orig = klippy.Printer.run
        self.assertFalse(kc_ref.wire_surface(klippy, {'id': 'x'}))
        self.assertIs(klippy.Printer.run, orig)

    def test_key_installs_before_the_original_run(self):
        log, mod = [], fake_probe()
        klippy = self.fake_klippy(log, mod)
        orig_probe = mod.ProbeSessionHelper.run_probe
        with mock.patch.dict(sys.modules, {'extras': types.ModuleType('extras'), 'extras.probe': mod}):
            surface.CALLS = 0
            self.assertTrue(kc_ref.wire_surface(klippy, {'id': 'x', 'probe_surface': PLANE}))
            self.assertIs(mod.ProbeSessionHelper.run_probe, orig_probe)     # nothing is installed before the printer runs
            self.assertEqual(klippy.Printer.run(FakePrinter()), 'exit')
            self.assertEqual(len(log), 1)
            self.assertIsNot(log[0], orig_probe)                            # installed before the original run started
            self.assertEqual(surface.CALLS, 0)
            helper = mod.ProbeSessionHelper()
            helper.run_probe(None)
            self.assertEqual(helper.results, [[12.5, 7.25, surface.evaluate(PLANE, 12.5, 7.25)]])


class RealRun(unittest.TestCase):
    """kc_ref.main in-process on a scratch scenario over bare_mesh.kcfg (T0.8): one PROBE reaches the replaced run_probe exactly once and
    reports the flat surface's height, so the seam takes effect on a real run ([probe] loads extras.probe lazily)."""

    def test_probe_reports_the_surface(self):
        root = os.path.normpath(os.path.join(HERE, '..', '..', '..'))
        with open(os.path.join(root, 'host', 'test', 'kc', 'scenarios', 'm', 'm01.json'), encoding='utf-8') as f:
            scn = json.load(f)
        scn.update(id='kcsurf', title='surface seam, one PROBE', config={'kind': 'file', 'path': 'host/test/kc/configs/bare_mesh.kcfg'},
                   chunks=[{'at': 0.0, 'gcode': 'G90\nSET_KINEMATIC_POSITION X=100 Y=100 Z=10\nPROBE\n'}], expect={'end': 'eof_restart'},
                   probe_surface={'family': 'flat', 'a': A15})
        tmp = tempfile.mkdtemp(prefix='surface-real-', dir=os.environ.get('KC_WORK'))
        try:
            path = os.path.join(tmp, 'kcsurf.json')
            with open(path, 'w', encoding='utf-8') as f:
                json.dump(scn, f)
            out = os.path.join(tmp, 'out')
            surface.CALLS = 0
            said = io.StringIO()
            with contextlib.redirect_stdout(said), warnings.catch_warnings():
                warnings.simplefilter('ignore', ResourceWarning)     # klippy leaves its -i input file to the garbage collector
                rc = kc_ref.main(['--scenario', path, '--out', out, '--inputs', os.environ['KC_INPUTS']])
                gc.collect()
            self.assertEqual(rc, 0, said.getvalue())
            self.assertEqual(surface.CALLS, 1)
            with open(os.path.join(out, 'kcsurf', 'k.jsonl'), 'rb') as f:
                texts = [json.loads(ln).get('text') for ln in f.read().decode('ascii').split('\n') if ln]
            self.assertIn('// Result is z=1.500000', texts)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)


if __name__ == '__main__':
    unittest.main()
