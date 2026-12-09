#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""surface.py: the probe seam S1, Python side (contract 5.4, D5, D27). Standard library only.

  surface.py --vectors      print the 200 fixed test vectors (the content of host/test/kc/vectors/surface.vec)

A scenario's `probe_surface` (kc_scn.PROBE_FAMILIES; parameters are canonical hex-float strings, `seed` an integer) names a closed-form
height z(x, y) at the nozzle position, evaluated left to right with + - * only (no **, no libm), so the C++ side (make_probe_model) can
compute every value bit for bit:

  flat   z = a
  plane  z = (a + b * x) + c * y
  bowl   dx = x - cx; dy = y - cy; z = a + b * (dx * dx + dy * dy)
  noise  z = ((a + b * x) + c * y) + amp * u,  u = (h >> 11) * 2**-52 - 1.0,  h = splitmix64(splitmix64(bits(x) ^ seed) ^ bits(y))

bits(v) is the IEEE-754 binary64 pattern of v as an unsigned 64-bit integer. install(printer, spec) replaces
extras.probe.ProbeSessionHelper.run_probe by a body that appends [x, y, evaluate(spec, x, y)] (x, y of the toolhead) to the session's
results and counts the call in CALLS; kc_ref.wire_surface calls it when the printer starts running (contract Changes 14).

--vectors: 50 points per family in the order flat, plane, bowl, noise; point k (0..49) is x = k*3.7 + 0.25, y = (49 - k)*3.9 + 0.5; a line
is the family, its parameters in the order of PROBE_FAMILIES (reals as canonical hex, seed decimal: k*7919 + 1), then x, y and z as hex.
Exit codes: 0 done; 2 usage.
"""
import importlib
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import kc_scn  # noqa: E402  (standard library only)

MASK = (1 << 64) - 1
CALLS = 0           # replaced run_probe calls since the module was loaded (read by the real-run tests and screen S5)

# the parameters of the vectors (the Families table of test_surface.py; noise amp 2**-20)
VEC_PARAMS = {'flat': {'a': '0x1.8000000000000p+0'},
              'plane': {'a': '0x1.8000000000000p+0', 'b': '0x1.0000000000000p-10', 'c': '-0x1.0000000000000p-11'},
              'bowl': {'a': '0x1.8000000000000p+0', 'b': '0x1.0000000000000p-14', 'cx': '0x1.9000000000000p+6',
                       'cy': '0x1.9000000000000p+6'},
              'noise': {'a': '0x1.8000000000000p+0', 'b': '0x1.0000000000000p-10', 'c': '-0x1.0000000000000p-11',
                        'amp': '0x1.0000000000000p-20'}}
VEC_POINTS = 50


def splitmix64(v):
    """splitmix64 of contract 5.4, all modulo 2**64."""
    v = (v + 0x9E3779B97F4A7C15) & MASK
    z = ((v ^ (v >> 30)) * 0xBF58476D1CE4E5B9) & MASK
    z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & MASK
    return z ^ (z >> 31)


def _bits(v):
    return struct.unpack('<Q', struct.pack('<d', v))[0]


def evaluate(spec, x, y):
    """The surface height at the nozzle position (x, y), a double (contract 5.4)."""
    fam = spec['family']
    a = float.fromhex(spec['a'])
    if fam == 'flat':
        return a
    b = float.fromhex(spec['b'])
    if fam == 'bowl':
        dx = x - float.fromhex(spec['cx'])
        dy = y - float.fromhex(spec['cy'])
        return a + b * (dx * dx + dy * dy)
    c = float.fromhex(spec['c'])
    z = (a + b * x) + c * y
    if fam == 'plane':
        return z
    if fam != 'noise':
        raise ValueError('unknown probe_surface family %r' % (fam,))
    h = splitmix64(splitmix64(_bits(float(x)) ^ spec['seed']) ^ _bits(float(y)))
    u = (h >> 11) * 2.0**-52 - 1.0
    return z + float.fromhex(spec['amp']) * u


def install(printer, spec):
    """Seam S1 of F4 8.2: the probe reports the surface instead of moving to a trigger."""
    probe = importlib.import_module('extras.probe')

    def run_probe(self, gcmd):
        global CALLS
        CALLS += 1
        x, y = printer.lookup_object('toolhead').get_position()[:2]
        self.results.append([x, y, evaluate(spec, x, y)])

    probe.ProbeSessionHelper.run_probe = run_probe


def vector_lines():
    out = []
    for fam in ('flat', 'plane', 'bowl', 'noise'):
        for k in range(VEC_POINTS):
            spec = dict(VEC_PARAMS[fam], family=fam)
            if fam == 'noise':
                spec['seed'] = k * 7919 + 1
            x, y = k * 3.7 + 0.25, (49 - k) * 3.9 + 0.5
            params = [str(spec[n]) if n == 'seed' else float.fromhex(spec[n]).hex() for n in kc_scn.PROBE_FAMILIES[fam]]
            out.append(' '.join([fam] + params + [x.hex(), y.hex(), evaluate(spec, x, y).hex()]))
    return out


def main(argv):
    if list(argv) != ['--vectors']:
        print('usage: surface.py --vectors', file=sys.stderr)
        return 2
    sys.stdout.write(''.join(line + '\n' for line in vector_lines()))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
