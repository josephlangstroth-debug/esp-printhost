# SPDX-License-Identifier: GPL-3.0-only
# Self-test of kc_scn.py (scenario schema, generators, list). Stdlib only; runs natively on the cluster (contract 4.3, amendments 49 and 59):
#   JP --name s2-p0-scn -- python3 -I -m unittest discover -s host/tools/kc_ref -p 'test_kc_scn.py'
import contextlib
import io
import json
import os
import shutil
import tempfile
import unittest

import kc_scn

HERE = os.path.dirname(os.path.abspath(__file__))
SCN = os.path.normpath(os.path.join(HERE, '..', '..', 'test', 'kc', 'scenarios'))
W1 = os.path.join(SCN, 'w', 'w1.json')
W1GCODE = os.path.join(SCN, 'w', 'w1.gcode')
load = kc_scn.load
# probe_surface values (contract 5.4): canonical hex-float strings, the text float.hex prints
A15 = '0x1.8000000000000p+0'
B = '0x1.0000000000000p-10'
C = '-0x1.0000000000000p-11'
CXY = '0x1.9000000000000p+6'
GOOD = {'flat': {'family': 'flat', 'a': A15},
        'plane': {'family': 'plane', 'a': A15, 'b': B, 'c': C},
        'bowl': {'family': 'bowl', 'a': A15, 'b': B, 'cx': CXY, 'cy': CXY},
        'noise': {'family': 'noise', 'a': A15, 'b': B, 'c': C, 'amp': B, 'seed': 12345}}


def slurp(path):
    with open(path) as f:
        return f.read()


def jload(path):
    with open(path) as f:
        return json.load(f)


def run(argv):
    """main(argv) with stdout and stderr captured: (rc, out, err)."""
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        rc = kc_scn.main(argv)
    return rc, out.getvalue(), err.getvalue()


class ScnCase(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix='kc_scn_test_')
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.err = ''
        self.out = ''

    def scenario(self, **over):
        s = jload(W1)
        s['chunks'] = [{'at': 0.0, 'gcode': 'G90\n'}]
        s.update(over)
        return s

    def write(self, s, stem=None):
        path = os.path.join(self.tmp, (stem or s['id']) + '.json')
        with open(path, 'w') as f:
            json.dump(s, f)
        return path

    def validate(self, s, stem=None):
        rc, self.out, self.err = run(['validate', self.write(s, stem)])
        return rc

    def copy_scenarios(self):
        dst = os.path.join(self.tmp, 'scenarios')
        shutil.copytree(SCN, dst)
        return dst


class ValidateTests(ScnCase):
    def test_w1_valid(self):
        self.assertEqual(run(['validate', W1])[0], 0)

    def test_c00_valid(self):
        self.assertEqual(run(['validate', os.path.join(SCN, 'c', 'c00.json')])[0], 0)

    def test_c01_to_c04_valid(self):
        for sid in ('c01', 'c02', 'c03', 'c04'):
            self.assertEqual(run(['validate', os.path.join(SCN, 'c', sid + '.json')])[0], 0, sid)

    def test_oversize_chunk(self):
        s = self.scenario(id='big', chunks=[{'at': 0.0, 'gcode': 'G' * 4096 + '\n'}])
        self.assertEqual(len(s['chunks'][0]['gcode'].encode()), 4097)
        self.assertEqual(self.validate(s), 2)
        self.assertIn('chunk 0 is 4097 bytes', self.err)
        self.assertIn('kc_scn: big: ', self.err)

    def test_oversize_chunk_allowed_by_split_test(self):
        s = self.scenario(id='big', split_test=True, chunks=[{'at': 0.0, 'gcode': 'G' * 4096 + '\n'}])
        self.assertEqual(self.validate(s), 0, self.err)

    def test_oversize_file_chunk(self):
        with open(os.path.join(self.tmp, 'big.gcode'), 'w') as f:
            f.write('G' * 5000 + '\n')
        s = self.scenario(id='big', chunks=[{'at': 0.0, 'file': 'big.gcode'}])
        self.assertEqual(self.validate(s), 2)
        self.assertIn('chunk 0 is 5001 bytes', self.err)

    def test_id_must_match_file_stem(self):
        self.assertEqual(self.validate(self.scenario(id='other'), stem='wrongstem'), 2)
        self.assertIn('kc_scn: other: ', self.err)
        self.assertIn('wrongstem', self.err)

    def test_unknown_channel(self):
        self.assertEqual(self.validate(self.scenario(id='x1', channels=['m', 'q'])), 2)
        self.assertIn('kc_scn: x1: ', self.err)
        self.assertIn("channel 'q'", self.err)

    def test_per_1000_steps_must_be_zero(self):
        self.assertEqual(self.validate(self.scenario(id='p1', cost={'per_command_ms': 0.0, 'per_1000_steps_ms': 0.5})), 2)
        self.assertIn('cost.per_1000_steps_ms must be 0: the knob is inert (amendment 90)', self.err)
        self.assertIn('kc_scn: p1: ', self.err)
        self.assertEqual(self.validate(self.scenario(id='p2', cost={'per_command_ms': 2.0, 'per_1000_steps_ms': 0})), 0)

    def test_cfg_and_obj_are_channels(self):
        self.assertEqual(kc_scn.CHANNELS, ('m', 'm2', 'k', 's', 'e', 't', 'cfg', 'obj'))
        self.assertEqual(self.validate(self.scenario(id='x3', channels=['m', 'e', 'cfg', 'obj'])), 0)

    def test_eof_before_last_chunk(self):
        s = self.scenario(id='x2', chunks=[{'at': 0.0, 'gcode': 'G90\n'}, {'at': 1.0, 'gcode': 'G91\n'}], eof_at=0.5)
        self.assertEqual(self.validate(s), 2)
        self.assertIn('kc_scn: x2: ', self.err)
        self.assertIn('eof_at', self.err)

    def test_eof_null_and_equal_to_last_chunk_are_valid(self):
        two = [{'at': 0.0, 'gcode': 'G90\n'}, {'at': 1.0, 'gcode': 'G91\n'}]
        self.assertEqual(self.validate(self.scenario(id='x3', chunks=two, eof_at=None)), 0, self.err)
        self.assertEqual(self.validate(self.scenario(id='x4', chunks=two, eof_at=1.0)), 0, self.err)

    def test_chunks_must_be_sorted(self):
        s = self.scenario(id='x5', chunks=[{'at': 1.0, 'gcode': 'G90\n'}, {'at': 0.5, 'gcode': 'G91\n'}], eof_at=1.0)
        self.assertEqual(self.validate(s), 2)
        self.assertIn('sorted', self.err)

    def test_chunk_needs_exactly_one_of_file_and_gcode(self):
        both = self.scenario(id='x6', chunks=[{'at': 0.0, 'gcode': 'G90\n', 'file': 'w1.gcode'}])
        none = self.scenario(id='x7', chunks=[{'at': 0.0}])
        self.assertEqual(self.validate(both), 2)
        self.assertIn('exactly one of', self.err)
        self.assertEqual(self.validate(none), 2)
        self.assertIn('exactly one of', self.err)

    def test_missing_file_chunk(self):
        s = self.scenario(id='x8', chunks=[{'at': 0.0, 'file': 'nope.gcode'}])
        self.assertEqual(self.validate(s), 2)
        self.assertIn('nope.gcode', self.err)

    def test_missing_required_key(self):
        s = self.scenario(id='x9')
        del s['ready_to_feed']
        self.assertEqual(self.validate(s), 2)
        self.assertIn('missing key ready_to_feed', self.err)

    def test_config_kind(self):
        self.assertEqual(self.validate(self.scenario(id='k1', config={'kind': 'url'})), 2)
        self.assertIn('config.kind', self.err)
        self.assertEqual(self.validate(self.scenario(id='k2', config={'kind': 'file'})), 2)
        self.assertIn('path', self.err)
        self.assertEqual(self.validate(self.scenario(id='k3', config={'kind': 'file', 'path': 'host/test/kc/configs/absent.kcfg'})), 2)
        self.assertIn('absent.kcfg', self.err)
        ok = {'kind': 'file', 'path': 'host/test/kc/scenarios/w/w1.gcode'}   # any existing repo file: kind file only needs the path to exist
        self.assertEqual(self.validate(self.scenario(id='k4', config=ok)), 0, self.err)

    def test_expect_end(self):
        self.assertEqual(self.validate(self.scenario(id='e1', expect={'end': 'crash'})), 2)
        self.assertIn('expect.end', self.err)
        for end in ('eof_restart', 'error_exit', 'limit'):
            self.assertEqual(self.validate(self.scenario(id='e2', expect={'end': end})), 0, self.err)

    def test_not_json_and_missing_file(self):
        path = os.path.join(self.tmp, 'junk.json')
        with open(path, 'w') as f:
            f.write('{nope')
        rc, _, err = run(['validate', path])
        self.assertEqual(rc, 2)
        self.assertIn('kc_scn: junk: ', err)
        rc, _, err = run(['validate', os.path.join(self.tmp, 'absent.json')])
        self.assertEqual(rc, 2)
        self.assertIn('kc_scn: absent: ', err)

    def test_every_file_is_checked(self):
        bad = self.write(self.scenario(id='bad', channels=['zz']))
        rc, _, err = run(['validate', W1, bad])
        self.assertEqual(rc, 2)
        self.assertIn('kc_scn: bad: ', err)
        self.assertEqual(run(['validate'])[0], 2)

    def test_unknown_top_level_key(self):
        self.assertEqual(self.validate(self.scenario(probe_surfce=GOOD['flat'])), 2)
        self.assertIn('kc_scn: w1: unknown key probe_surfce', self.err)

    def test_probe_surface_families_valid(self):
        for fam, spec in GOOD.items():
            self.assertEqual(self.validate(self.scenario(probe_surface=spec)), 0, (fam, self.err))
        for seed in (0, 2**63 - 1):
            spec = dict(GOOD['noise'], seed=seed)
            self.assertEqual(self.validate(self.scenario(probe_surface=spec)), 0, (seed, self.err))

    def rejected(self, spec, start):
        """probe_surface `spec` is invalid and stderr starts with `start`."""
        self.assertEqual(self.validate(self.scenario(probe_surface=spec)), 2, (spec, self.out))
        self.assertTrue(self.err.startswith(start), (spec, self.err))

    def test_probe_surface_rejects(self):
        for fam, good in GOOD.items():
            for name in kc_scn.PROBE_FAMILIES[fam]:
                spec = dict(good)
                del spec[name]
                self.rejected(spec, 'kc_scn: w1: probe_surface.%s ' % name)
            self.rejected(dict(good, zz=A15), 'kc_scn: w1: probe_surface.zz ')
            spec = dict(good)
            del spec['family']
            self.rejected(spec, 'kc_scn: w1: probe_surface.family ')
            self.rejected(dict(good, family='cube'), 'kc_scn: w1: probe_surface.family ')
            for bad in ('1.5', '0x1.8', '0X1.8000000000000P+0', 'inf'):
                self.rejected(dict(good, a=bad), 'kc_scn: w1: probe_surface.a ')
                self.assertEqual(self.err, 'kc_scn: w1: probe_surface.a is not a canonical hex float\n', bad)
        self.rejected('flat', 'kc_scn: w1: probe_surface ')
        for bad in (True, -1, 2**63, 1.0, '7'):
            self.rejected(dict(GOOD['noise'], seed=bad), 'kc_scn: w1: probe_surface.seed ')

    def test_existing_scenarios_have_no_unknown_keys(self):
        files = sorted(os.path.join(dp, f) for dp, _, fs in os.walk(SCN) for f in fs if f.endswith('.json'))
        self.assertGreaterEqual(len(files), 32)
        rc, out, err = run(['validate'] + files)
        self.assertEqual((rc, err), (0, ''))


class LoadAndGenerateTests(ScnCase):
    def test_load_keeps_one_chunk(self):   # P0-LOAD: W1 stays a single chunk everywhere except in gen_gap
        w1 = load(W1)
        self.assertEqual(len(w1['chunks']), 1)
        self.assertEqual(w1['chunks'][0]['at'], 0.0)
        self.assertEqual(w1['chunks'][0]['gcode'], slurp(W1GCODE))
        self.assertNotIn('file', w1['chunks'][0])
        self.assertEqual(len(kc_scn.gen_gap(w1, 0.02)['chunks']), 13)
        self.assertEqual(kc_scn.gen_r2f(w1, 0.5)['chunks'], w1['chunks'])
        self.assertEqual(kc_scn.gen_cost(w1, 2)['chunks'], w1['chunks'])

    def test_load_keeps_inline_chunks_and_at(self):
        s = self.scenario(id='l1', chunks=[{'at': 0.0, 'gcode': 'G90\n'}, {'at': 2.5, 'gcode': 'G91\n'}], eof_at=3.0)
        got = load(self.write(s))
        self.assertEqual(got, s)

    def test_gen_gap(self):
        s = kc_scn.gen_gap(load(W1), 0.02)
        self.assertEqual((s['id'], len(s['chunks'])), ('w1_gap0.02', 13))
        self.assertAlmostEqual(s['chunks'][12]['at'], 0.24)
        self.assertAlmostEqual(s['eof_at'], 0.26)
        self.assertTrue(all(c['gcode'].endswith('\n') for c in s['chunks']))
        self.assertEqual(''.join(c['gcode'] for c in s['chunks']), slurp(W1GCODE))
        self.assertIn('0.02', s['title'])
        self.assertEqual([c['at'] for c in s['chunks']], sorted(c['at'] for c in s['chunks']))

    def test_gen_gap_changes_only_chunks_eof_id_title(self):
        base = load(W1)
        s = kc_scn.gen_gap(base, 0.5)
        for k in base:
            if k not in ('id', 'title', 'chunks', 'eof_at', 'expect'):
                self.assertEqual(s[k], base[k], k)
        self.assertEqual(s['expect'], {'end': base['expect']['end']})   # class sizes are W1's own, see test_generators_drop_class_sizes
        self.assertEqual(load(W1)['chunks'], base['chunks'])    # the base is not modified

    def test_gen_gap_offsets_each_chunk_by_its_own_at(self):
        s = self.scenario(id='g1', chunks=[{'at': 0.0, 'gcode': 'G90\nG91\n'}, {'at': 10.0, 'gcode': 'M400'}], eof_at=10.0)
        g = kc_scn.gen_gap(s, 1.0)
        self.assertEqual([(c['at'], c['gcode']) for c in g['chunks']], [(0.0, 'G90\n'), (1.0, 'G91\n'), (10.0, 'M400\n')])
        self.assertEqual(g['eof_at'], 11.0)

    def test_gen_gap_tag(self):
        self.assertEqual(kc_scn.gen_gap(load(W1), 2.0, tag='2.0')['id'], 'w1_gap2.0')
        self.assertEqual(kc_scn.gen_gap(load(W1), 2.0)['id'], 'w1_gap2.0')    # default: str(value)

    def test_gen_r2f_and_cost(self):
        w1 = load(W1)
        r = kc_scn.gen_r2f(w1, 0.5)
        self.assertEqual(r['ready_to_feed'], 0.5)
        self.assertEqual(r['id'], 'w1_r2f0.5')
        c = kc_scn.gen_cost(w1, 2)
        self.assertEqual(c['cost']['per_command_ms'], 2)
        self.assertEqual(c['cost']['per_1000_steps_ms'], 0.0)
        self.assertEqual(c['id'], 'w1_cost2')
        self.assertEqual(w1['ready_to_feed'], 5.0)
        self.assertEqual(w1['cost']['per_command_ms'], 0.0)

    def test_generators_drop_class_sizes(self):
        # A generated variant has its own class sizes (D22 is 3 instead of 2 under cost 0.5), so it must not inherit W1's: kc_ref would exit 3.
        w1 = load(W1)
        self.assertIn('class_sizes', w1['expect'])
        for s in (kc_scn.gen_gap(w1, 0.5), kc_scn.gen_r2f(w1, 2.5), kc_scn.gen_cost(w1, 2)):
            self.assertEqual(s['expect'], {'end': 'eof_restart'}, s['id'])
        self.assertIn('class_sizes', load(W1)['expect'])        # the base keeps its own
        base = self.scenario(id='e1')                           # a base without class_sizes still generates
        del base['expect']['class_sizes']
        self.assertEqual(kc_scn.gen_cost(base, 1)['expect'], {'end': 'eof_restart'})

    def test_committed_variants_carry_no_class_sizes(self):
        for n in ('w1_gap0.02', 'w1_gap0.5', 'w1_gap2.0', 'w1_r2f0.5', 'w1_r2f2.5', 'w1_cost2'):
            s = jload(os.path.join(SCN, 'w', n + '.json'))
            self.assertEqual(s['expect'], {'end': 'eof_restart'}, n)

    def test_generated_scenarios_validate(self):
        scn = self.copy_scenarios()
        base = os.path.join(scn, 'w', 'w1.json')
        for argv in (['gen-gap', '--base', base, '--gap', '0.02'], ['gen-r2f', '--base', base, '--r2f', '0.5'],
                     ['gen-cost', '--base', base, '--ms', '2']):
            rc, out, err = run(argv)
            self.assertEqual(rc, 0, err)
            self.assertEqual(run(['validate', out.strip()])[0], 0)

    def test_list_ids(self):
        scn = os.path.join(self.tmp, 'scenarios')
        os.makedirs(os.path.join(scn, 'w'))
        os.makedirs(os.path.join(scn, 'c'))
        shutil.copy(W1, os.path.join(scn, 'w'))
        shutil.copy(os.path.join(SCN, 'c', 'c00.json'), os.path.join(scn, 'c'))
        rc, out, err = run(['list', scn])
        self.assertEqual((rc, out, err), (0, 'c00\nw1\n', ''))
        # bytewise order: a prefix sorts first, and upper case before lower case
        for name in ('w1_gap0.02', 'W2', 'w10'):
            shutil.copy(W1, os.path.join(scn, 'w', name + '.json'))
        rc, out, err = run(['list', scn])
        self.assertEqual((rc, out.split()), (0, ['W2', 'c00', 'w1', 'w10', 'w1_gap0.02']))

    def test_list_real_directory(self):
        rc, out, err = run(['list', SCN])
        ids = out.split('\n')[:-1]
        self.assertEqual(rc, 0, err)
        self.assertEqual(ids, sorted(ids))
        self.assertTrue(set(ids) >= {'c00', 'w1'})
        found = sorted(os.path.splitext(f)[0] for _, _, fs in os.walk(SCN) for f in fs if f.endswith('.json'))
        self.assertEqual(ids, found)

    def test_list_missing_directory(self):
        rc, out, err = run(['list', os.path.join(self.tmp, 'nodir')])
        self.assertEqual((rc, out), (2, ''))
        self.assertIn('kc_scn: ', err)

    def test_cli_suffix_is_the_typed_text(self):
        scn = self.copy_scenarios()
        base = os.path.join(scn, 'w', 'w1.json')
        for argv, name in ((['gen-gap', '--base', base, '--gap', '2.0'], 'w1_gap2.0.json'),
                           (['gen-cost', '--base', base, '--ms', '2'], 'w1_cost2.json'),
                           (['gen-r2f', '--base', base, '--r2f', '2.5'], 'w1_r2f2.5.json'),
                           (['gen-gap', '--base', base, '--gap', '0.02'], 'w1_gap0.02.json')):
            rc, out, err = run(argv)
            self.assertEqual(rc, 0, err)
            self.assertEqual(out.strip(), os.path.join(scn, 'w', name))
            self.assertTrue(os.path.isfile(os.path.join(scn, 'w', name)), name)
        self.assertFalse(os.path.exists(os.path.join(scn, 'w', 'w1_gap2.json')))
        self.assertFalse(os.path.exists(os.path.join(scn, 'w', 'w1_cost2.0.json')))
        written = jload(os.path.join(scn, 'w', 'w1_cost2.json'))
        self.assertEqual((written['id'], written['cost']['per_command_ms'], len(written['chunks'])), ('w1_cost2', 2, 1))
        self.assertEqual(written['chunks'][0]['gcode'], slurp(W1GCODE))
        self.assertEqual(len(jload(os.path.join(scn, 'w', 'w1_gap2.0.json'))['chunks']), 13)

    def test_cli_bad_numbers(self):
        scn = self.copy_scenarios()
        base = os.path.join(scn, 'w', 'w1.json')
        for argv in (['gen-gap', '--base', base, '--gap', 'abc'], ['gen-gap', '--base', base, '--gap', '0'],
                     ['gen-gap', '--base', base, '--gap', '-1'], ['gen-r2f', '--base', base, '--r2f', 'x'],
                     ['gen-cost', '--base', base, '--ms', '-2'], ['gen-gap', '--base', base]):
            self.assertEqual(run(argv)[0], 2, argv)


if __name__ == '__main__':
    unittest.main()
