# SPDX-License-Identifier: GPL-3.0-only
# Tests of variants.py and of kc_ref.py --variant (Task P0.10, contract 4.7 V3 and 5.1, SPEC 5.7 and 5.8.8): the SITES table against the pinned
# Klipper, the pow2mul copy, five real W1 runs (base and the variants) and the record variant. Runs inside the noble sandbox (the cwd is the
# copy root, $KC_WORK and $KC_INPUTS are set):
#   KN --name s2-p0-var --time 20 -- 'python -m unittest discover -s host/tools/kc_ref -p "test_variants.py"'
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import variants  # noqa: E402  (standard library only)

KC_INPUTS = os.environ.get('KC_INPUTS', '/shared/home/hpc/ratos-esp/kc/inputs')
KC_WORK = os.environ.get('KC_WORK', tempfile.gettempdir())
KLIPPY = os.path.join(KC_INPUTS, 'klipper', 'klippy')
SCENARIO = 'host/test/kc/scenarios/w/w1.json'
KC_REF = os.path.join('host', 'tools', 'kc_ref', 'kc_ref.py')
VARIANTS_PY = os.path.join('host', 'tools', 'kc_ref', 'variants.py')
KC_CMP = os.path.join('host', 'tools', 'kc_cmp', 'kc_cmp.py')
SKR2 = os.path.join(KC_INPUTS, 'dict', 'skr2.dict')
OTHERS = ('fma', 'pow2mul', 'sumnaive', 'all', 'record')
HEX = re.compile(r'^-?0x[01]\.[0-9a-f]{13}p[+-]\d+$')
KEYS = {'pow2': {'site', 'fn', 'x'}, 'pow3': {'site', 'fn', 'x'}, 'log': {'site', 'fn', 'x'}, 'exp': {'site', 'fn', 'x'},
        'mathpow': {'site', 'fn', 'x'}, 'sum': {'site', 'fn', 'xs'}, 'round': {'site', 'fn', 'x', 'n'}}
KEYS.update({k: {'site', 'fn', 'x'} for k in ('int', 'sqrt', 'tan', 'acos', 'degrees', 'radians')})
OLD_TEXT_TOKENS = ('**2', '**3', 'sum(', 'round(', 'math.log(', 'math.exp(', 'math.pow(', 'int(', 'math.sqrt(', 'math.tan(', 'math.acos(',
                   'math.degrees(', 'math.radians(')
# the numerics lint table (format v2, contract 9 T0.6); kc_noble.sh syncs host/tools/kc_num by default
SITES_TABLE = os.path.join(HERE, '..', 'kc_num', 'numerics_sites.txt')
# the files whose recordable table rows must be recorded or exempt, and the table kinds that make a row recordable (the trig kinds of
# the recorder are `mathfn` rows in the table: contract Changes 2)
TABLE_FILES = ('toolhead.py', 'kinematics/extruder.py', 'extras/homing.py', 'extras/probe.py', 'extras/bed_mesh.py',
               'extras/skew_correction.py', 'extras/force_move.py')
TABLE_RECORDABLE = ('pow2', 'pow3', 'sum', 'round', 'log', 'exp', 'mathpow', 'mathfn')
TRIG_KINDS = ('tan', 'acos', 'degrees', 'radians')


def run(*cmd):
    return subprocess.run([sys.executable] + list(cmd), capture_output=True, text=True)


def read_lines(path):
    with open(path, 'rb') as f:
        return f.read().decode('utf-8').splitlines()


def read_json(path):
    with open(path, encoding='utf-8') as f:
        return json.load(f)


def read_bytes(path):
    with open(path, 'rb') as f:
        return f.read()


def jsonl(path):
    return [json.loads(line) for line in read_bytes(path).decode('ascii').split('\n') if line]


def differing_keys(path_a, path_b):
    """The set of record keys in which two normalised M files differ (None when the record counts differ). `fo` is the producer's cross-queue
    arrival position: it is a property of one run, not of the variant. Measured on W1 (Task P0.10 fix round 1, 9 runs): of four plain base runs
    three differ from the first one in `fo` alone (82, 51 and 51 records), of three fma runs one does (72) and two do not, both record runs
    do not. So `fo` moves between runs of the very same code (the C serialqueue thread is on the real clock and the Python side feeds the
    queues from other threads), and nothing in a variant causes it (a cold or warm bytecode cache is not it either: the sandbox sets
    PYTHONDONTWRITEBYTECODE and neither the inputs tree nor a variant copy holds a __pycache__). The pass rule never reads `fo`: rules.check_m
    works class by class on `i` (see test_kc_cmp_pass_ignores_fo)."""
    a, b = jsonl(path_a), jsonl(path_b)
    if len(a) != len(b):
        return None
    keys = set()
    for x, y in zip(a, b):
        keys |= {k for k in set(x) | set(y) if x.get(k) != y.get(k)}
    return keys


def label(path, line):
    return '%s:%d' % (os.path.basename(path), line)


class Sites(unittest.TestCase):
    def test_sites_exist_in_pinned_klipper(self):
        self.assertTrue(variants.SITES)
        for path, line, kind, old in variants.SITES:
            self.assertIn(kind, variants.KINDS)
            lines = read_lines(os.path.join(KLIPPY, path))
            self.assertLessEqual(line, len(lines), '%s:%d' % (path, line))
            self.assertIn(old, lines[line - 1], '%s:%d' % (path, line))
            squeezed = old.replace(' ', '')              # a bed_mesh site is spelled `x ** 2`
            self.assertTrue(any(t in squeezed for t in OLD_TEXT_TOKENS), (path, line, old))
            self.assertIsNotNone(variants.find_site(lines[line - 1], old), '%s:%d is not a single token' % (path, line))

    def test_site_count_covers_spec(self):
        have = {(p, l, k) for p, l, k, _ in variants.SITES}
        self.assertGreaterEqual(sum(1 for p, l, k in have if k == 'pow2' and p in ('toolhead.py', 'kinematics/extruder.py')), 4)
        want = [('extras/bed_mesh.py', n, 'sum') for n in (721, 1315, 1493)]
        want += [('extras/bed_mesh.py', n, 'round') for n in (680, 1404, 1409, 1498)]
        want += [('extras/heaters.py', 144, 'round'), ('extras/probe.py', 21, 'sum'), ('extras/homing.py', 58, 'sum'),
                 ('extras/homing.py', 205, 'sum'), ('toolhead.py', 25, 'sum')]
        want += [('extras/thermistor.py', 26, 'pow3'), ('extras/thermistor.py', 54, 'pow3'), ('extras/thermistor.py', 64, 'pow3'),
                 ('extras/thermistor.py', 64, 'pow2')]
        want += [('extras/thermistor.py', n, 'log') for n in (23, 24, 25, 53)]
        want += [('extras/thermistor.py', 65, 'mathpow'), ('extras/thermistor.py', 68, 'exp')]
        want += [('toolhead.py', n, 'pow2') for n in (46, 52, 60, 616)] + [('kinematics/extruder.py', n, 'pow2') for n in (148, 149, 234)]
        for w in want:
            self.assertIn(w, have)
        self.assertEqual({k for _, _, k, _ in variants.SITES}, set(variants.KINDS))     # every kind: contract 4.7 V3 and 9 T0.6

    def test_new_kinds_have_helper_and_prefix(self):
        for kind in variants.KINDS:
            with self.subTest(kind=kind):
                self.assertIn('\ndef rec_%s(site, ' % kind, variants.RECORD_PY)
                if kind not in ('pow2', 'pow3'):                    # the `**` form has no call prefix
                    self.assertIn(kind, variants.CALL_PREFIX)
                    self.assertTrue(variants.CALL_PREFIX[kind].endswith('('), kind)

    def test_sites_follow_the_table(self):
        table = {}
        for line in read_lines(SITES_TABLE):
            if line and not line.startswith('#'):
                f = line.split('\t')
                self.assertEqual(len(f), 6, line)
                table[tuple(f[0].split(':'))] = f[5].split(',')
        # (i) every recorded site is a table row whose kinds hold the recorder kind (a trig kind is a `mathfn` row there)
        for path, line, kind, _ in variants.SITES:
            kinds = table.get((path, str(line)))
            self.assertIsNotNone(kinds, '%s:%d is not a row of numerics_sites.txt' % (path, line))
            self.assertIn('mathfn' if kind in TRIG_KINDS else kind, kinds, '%s:%d' % (path, line))
        # (ii) every recordable row of TABLE_FILES is recorded or exempt (each exemption with its reason)
        recorded = {(p, l) for p, l, _, _ in variants.SITES}
        exempt = {(p, l) for p, l, _ in variants.RECORDER_EXEMPT}
        for p, l, reason in variants.RECORDER_EXEMPT:
            self.assertTrue(reason, '%s:%d' % (p, l))
            self.assertNotIn((p, l), recorded, '%s:%d is recorded and exempt' % (p, l))
            self.assertIn((p, str(l)), table, '%s:%d is exempt but no row of numerics_sites.txt' % (p, l))
        missed = []
        for (path, line), kinds in sorted(table.items(), key=lambda kv: (kv[0][0], int(kv[0][1]))):
            if path in TABLE_FILES and any(k in TABLE_RECORDABLE for k in kinds):
                if (path, int(line)) not in recorded and (path, int(line)) not in exempt:
                    missed.append('%s:%s %s' % (path, line, ','.join(kinds)))
        self.assertEqual(missed, [], 'table rows neither recorded nor exempt:\n  ' + '\n  '.join(missed))

    def test_make_pow2mul_has_no_pow2(self):
        dest = os.path.join(KC_WORK, 'vt', 'pow2mul', 'klipper')
        r = run(VARIANTS_PY, 'make', '--variant', 'pow2mul', '--inputs', KC_INPUTS, '--dest', dest)
        self.assertEqual(r.returncode, 0, r.stderr)
        for path, line, kind, old in variants.SITES:
            text = read_lines(os.path.join(dest, 'klippy', path))[line - 1]       # pow2mul adds no line: the numbers stay those of the pin
            if kind == 'pow2' and path in variants.POW2MUL_FILES:
                self.assertNotIn('**2', text, '%s:%d' % (path, line))
                self.assertIn("_kcr.mul2('%s'" % label(path, line), text)
            else:
                self.assertIn(old, text, '%s:%d outside pow2mul stays as it is' % (path, line))
        for path in variants.POW2MUL_FILES:                                       # no `**2` of a listed site is left in the files themselves
            listed = {l for p, l, k, _ in variants.SITES if p == path and k == 'pow2'}
            for n, text in enumerate(read_lines(os.path.join(dest, 'klippy', path)), 1):
                if n in listed:
                    self.assertNotIn('**2', text)
        self.assertEqual(read_json(os.path.join(dest, variants.MARKER))['variant'], 'pow2mul')
        # a site that is not on its line is exit 3 with the contract's message, and nothing is made
        bad = os.path.join(KC_WORK, 'vt', 'bad')
        shutil.rmtree(bad, ignore_errors=True)
        shutil.copytree(KLIPPY, os.path.join(bad, 'klipper', 'klippy'), symlinks=True, ignore=shutil.ignore_patterns('__pycache__'))
        th = os.path.join(bad, 'klipper', 'klippy', 'toolhead.py')
        with open(th, 'rb') as f:
            data = f.read()
        self.assertEqual(data.count(b'self.max_cruise_v2 = velocity**2'), 1)
        with open(th, 'wb') as f:
            f.write(data.replace(b'self.max_cruise_v2 = velocity**2', b'self.max_cruise_v2 = velocity ** 2'))
        r = run(VARIANTS_PY, 'make', '--variant', 'pow2mul', '--inputs', bad, '--dest', os.path.join(bad, 'out', 'klipper'))
        self.assertEqual(r.returncode, 3, r.stderr)
        self.assertEqual(r.stderr.strip(), 'variants: site toolhead.py:46 not found')
        self.assertFalse(os.path.exists(os.path.join(bad, 'out', 'klipper')))
        self.assertEqual([n for n in os.listdir(os.path.join(bad, 'out'))], [])


class Runs(unittest.TestCase):
    """base (twice) and the five variants on W1, one real kc_ref run each (the private /home/pi of a job is shared, so the runs are sequential)."""

    @classmethod
    def setUpClass(cls):
        cls.out = os.path.join(KC_WORK, 'out')
        cls.proc = {}
        for v in ('base', 'base2') + OTHERS:                  # base2 is a second run of the unpatched Klipper (the control of the `fo` tests)
            out = os.path.join(cls.out, v)
            shutil.rmtree(out, ignore_errors=True)
            r = run(KC_REF, '--scenario', SCENARIO, '--out', out, '--variant', 'base' if v == 'base2' else v)
            cls.proc[v] = r
            if r.returncode == 0:
                n = run(KC_CMP, 'normalise', '--dir', os.path.join(out, 'w1'), '--dict', SKR2)
                assert n.returncode == 0, n.stderr

    def d(self, v):
        self.assertEqual(self.proc[v].returncode, 0, '%s: %s' % (v, self.proc[v].stderr[-2000:]))
        return os.path.join(self.out, v, 'w1')

    def assertOnlyFo(self, path_a, path_b):
        keys = differing_keys(path_a, path_b)
        self.assertIsNotNone(keys, 'record counts differ: %s %s' % (path_a, path_b))
        self.assertLessEqual(keys, {'fo'}, 'keys other than fo differ: %s %s' % (path_a, path_b))

    def test_second_base_run_differs_at_most_in_fo(self):
        """The control of the record test above: two runs of the same unpatched Klipper may differ in `fo` (the cause is the run, not the patch)
        and in nothing else; kc_cmp passes them."""
        for f in ('m.jsonl', 'm2.jsonl'):
            self.assertOnlyFo(os.path.join(self.d('base'), f), os.path.join(self.d('base2'), f))
        r = run(KC_CMP, 'compare', '--ref', self.d('base'), '--got', self.d('base2'), '--channels', 'm,m2')
        self.assertEqual(r.returncode, 0, r.stdout[-2000:])
        self.assertIn('kc_cmp: PASS channels=m,m2', r.stdout)

    def test_kc_cmp_pass_ignores_fo(self):
        """kc_cmp reads `fo` only for the [info] timed-order line and the failure context, never for pass or fail: base against base with the
        cross-queue arrival positions of every record reversed still passes."""
        got = os.path.join(KC_WORK, 'fo', 'got')
        shutil.rmtree(got, ignore_errors=True)
        os.makedirs(got)
        for f in ('m.jsonl', 'm2.jsonl'):
            recs = jsonl(os.path.join(self.d('base'), f))
            last = max((r['fo'] for r in recs), default=0)
            for r in recs:
                r['fo'] = last - r['fo']
            with open(os.path.join(got, f), 'w', encoding='ascii') as out:
                for r in recs:
                    out.write(json.dumps(r, sort_keys=True, separators=(',', ':')) + '\n')
        self.assertNotEqual(jsonl(os.path.join(got, 'm.jsonl')), jsonl(os.path.join(self.d('base'), 'm.jsonl')))
        self.assertOnlyFo(os.path.join(self.d('base'), 'm.jsonl'), os.path.join(got, 'm.jsonl'))
        r = run(KC_CMP, 'compare', '--ref', self.d('base'), '--got', got, '--channels', 'm,m2')
        self.assertEqual(r.returncode, 0, r.stdout[-2000:])
        self.assertIn('kc_cmp: PASS channels=m,m2', r.stdout)

    def test_variant_w1_equals_base_under_pass_rule(self):
        base = self.d('base')
        for v in ('sumnaive',) + tuple(x for x in OTHERS if x != 'sumnaive'):
            with self.subTest(variant=v):
                r = run(KC_CMP, 'compare', '--ref', base, '--got', self.d(v), '--channels', 'm,m2')
                self.assertEqual(r.returncode, 0, r.stdout[-2000:])
                self.assertIn('kc_cmp: PASS channels=m,m2', r.stdout)

    def test_record_variant_writes_inputs(self):
        d = self.d('record')
        rec = jsonl(os.path.join(d, 'recorded.jsonl'))
        self.assertTrue(rec)
        sites = {label(p, l) for p, l, _, _ in variants.SITES}
        for r in rec:
            self.assertIn(r['fn'], variants.KINDS)
            self.assertEqual(set(r), KEYS[r['fn']], r)
            self.assertIn(r['site'], sites)
            for v in (r['xs'] if 'xs' in r else [r['x']]):
                self.assertTrue(isinstance(v, int) or HEX.match(v) or v in ('0x0.0p+0', '-0x0.0p+0'), r)
        got = {r['fn'] for r in rec}
        print('record kinds reached by W1: %s' % ' '.join(k for k in variants.KINDS if k in got), file=sys.stderr)
        # W1 reaches the first nine kinds; tan acos degrees radians sit behind SET_SKEW, CALC_MEASURED_SKEW and a module constant
        self.assertTrue(set(variants.KINDS[:9]) <= got <= set(variants.KINDS), got)
        counts = {}
        for r in rec:
            counts[r['site']] = counts.get(r['site'], 0) + 1
        self.assertEqual(counts, read_json(os.path.join(d, 'meta.json'))['variant_hits'])     # one line per call through a site
        for f in ('m.jsonl', 'm2.jsonl'):                       # the record variant changes nothing the printer sends: `fo` is the only key allowed to differ
            self.assertOnlyFo(os.path.join(self.d('base'), f), os.path.join(d, f))
        self.assertFalse(os.path.exists(os.path.join(self.d('base'), 'recorded.jsonl')))

    def test_variants_really_change_execution(self):
        self.assertNotIn('variant_hits', read_json(os.path.join(self.d('base'), 'meta.json')))
        base_so = os.path.join(KLIPPY, 'chelper', 'c_helper.so')
        self.assertEqual(variants.vfmadd_count(base_so), 0)
        for v in ('fma', 'pow2mul', 'sumnaive', 'all'):
            with self.subTest(variant=v):
                meta = read_json(os.path.join(self.d(v), 'meta.json'))
                self.assertEqual(meta['variant'], v)
                hits = meta['variant_hits']
                if v in ('fma', 'all'):
                    self.assertGreater(meta['vfmadd'], 0)
                    so = os.path.join(KC_WORK, 'variants', v, 'klipper', 'klippy', 'chelper', 'c_helper.so')
                    self.assertEqual(variants.vfmadd_count(so), meta['vfmadd'])
                else:
                    self.assertNotIn('vfmadd', meta)
                if v == 'fma':
                    self.assertEqual(hits, {})                    # no Python patch: only the .so differs
                if v in ('pow2mul', 'all'):
                    pow2 = {label(p, l) for p, l, k, _ in variants.SITES if k == 'pow2' and p in variants.POW2MUL_FILES}
                    got = {k for k in hits if not k.endswith(':sum')}
                    self.assertTrue(got and got <= pow2, got)
                    for s in ('toolhead.py:46', 'toolhead.py:616', 'extruder.py:148', 'extruder.py:149'):
                        self.assertGreater(hits.get(s, 0), 0, s)
                if v in ('sumnaive', 'all'):
                    got = {k for k in hits if k.endswith(':sum')}
                    self.assertTrue(got and got <= {os.path.basename(p) + ':sum' for p in variants.SUM_FILES}, got)
                    self.assertGreater(hits.get('toolhead.py:sum', 0), 0)
                if v == 'sumnaive':
                    self.assertEqual(hits, {k: n for k, n in hits.items() if k.endswith(':sum')})
                if v == 'pow2mul':
                    self.assertFalse([k for k in hits if k.endswith(':sum')])
                for n in hits.values():
                    self.assertGreater(n, 0)


if __name__ == '__main__':
    unittest.main()
