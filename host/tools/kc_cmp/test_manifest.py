# SPDX-License-Identifier: GPL-3.0-only
# Self-test of manifest.py through `kc_cmp.py manifest` (refs.sha256, contract 4.5 and amendments 49, 61, 65). Stdlib only plus bash for the
# agreement test with setup_inputs.sh; runs natively:
#   JP --name s2-p0-cmp -- python3 -I -m unittest discover -s host/tools/kc_cmp -p 'test_*.py'
import contextlib
import hashlib
import io
import json
import os
import re
import shutil
import subprocess
import tempfile
import unittest

import kc_cmp
import manifest

HERE = os.path.dirname(os.path.abspath(__file__))
HEADER = '# python 3.12.3\n'


def sha(data):
    return hashlib.sha256(data).hexdigest()


class ManifestCase(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix='kc_manifest-')
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.host = os.path.join(self.tmp, 'host')
        self.kc = os.path.join(self.host, 'test', 'kc')            # the manifest lives here; third_party and tools resolve against host
        os.makedirs(self.kc)
        self.man = os.path.join(self.kc, 'refs.sha256')
        self.err = ''

    def put(self, rel, data, base=None):
        p = os.path.join(base or self.kc, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, 'wb') as f:
            f.write(data if isinstance(data, bytes) else data.encode())
        return p

    def mf(self, *args):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            rc = kc_cmp.main(['manifest', '--manifest', self.man] + list(args))
        self.err = err.getvalue()
        return rc, out.getvalue()

    def text(self):
        with open(self.man) as f:
            return f.read()

    def set_manifest(self, body, header=HEADER):
        with open(self.man, 'w') as f:
            f.write(header + body)

    # ---- operations ---------------------------------------------------------------------------------------------------------------

    def test_manifest_ops(self):
        self.put('ref/x/k.jsonl', 'one\n')
        self.put('scenarios/w/a.json', '{}\n')
        rc, out = self.mf('--add', 'scenarios/w/a.json', 'ref/x/k.jsonl')                  # reverse order in, sorted out; creates the file
        self.assertEqual(rc, 0, out)
        self.assertEqual(self.text(), HEADER + '%s  ref/x/k.jsonl\n%s  scenarios/w/a.json\n' % (sha(b'one\n'), sha(b'{}\n')))
        rc, out = self.mf('--check')
        self.assertEqual(rc, 0, out)
        self.assertEqual(out.splitlines()[-1], 'manifest: ok (2 keys checked, 0 unchecked)')
        self.put('ref/x/k.jsonl', 'two\n')
        rc, out = self.mf('--check')
        self.assertEqual(rc, 3)
        self.assertIn('STALE ref/x/k.jsonl', out.splitlines())
        self.assertEqual(out.splitlines()[-1], 'manifest: FAIL (1 problems)')
        rc, out = self.mf('--add', 'ref/x/k.jsonl')                                        # --add updates an existing key
        self.assertEqual(rc, 0)
        self.assertIn('%s  ref/x/k.jsonl\n' % sha(b'two\n'), self.text())
        self.assertEqual(self.mf('--check')[0], 0)
        # an input: key without --inputs is UNCHECKED and does not fail
        before = self.text()
        self.set_manifest('%s  input:owner/printer.cfg\n' % ('a' * 64) + self.text()[len(HEADER):])
        rc, out = self.mf('--check')
        self.assertEqual(rc, 0, out)
        self.assertIn('UNCHECKED input:owner/printer.cfg', out.splitlines())
        self.assertEqual(out.splitlines()[-1], 'manifest: ok (2 keys checked, 1 unchecked)')
        rc, out = self.mf('--add', 'input:owner/printer.cfg')                              # cannot be hashed here: reported, not added
        self.assertEqual(rc, 0)
        self.assertIn('UNCHECKED input:owner/printer.cfg', out)
        self.assertNotEqual(before, self.text())
        self.assertIn('a' * 64 + '  input:owner/printer.cfg', self.text())               # the old line is kept as it was
        # a first line other than '# python 3.12.3' fails
        with open(self.man, 'w') as f:
            f.write('# python 3.11.0\n')
        for args in (['--check'], ['--update'], ['--add', 'ref/x/k.jsonl']):
            rc, out = self.mf(*args)
            self.assertEqual(rc, 4, args)
            self.assertIn("first line is not '# python 3.12.3'", out)
        with open(self.man, 'w') as f:
            f.write('')
        self.assertEqual(self.mf('--check')[0], 4)
        # --update on a consistent manifest leaves it byte-identical, and rewrites a changed entry
        self.set_manifest('%s  ref/x/k.jsonl\n%s  scenarios/w/a.json\n' % (sha(b'two\n'), sha(b'{}\n')))
        same = self.text()
        rc, out = self.mf('--update')
        self.assertEqual((rc, self.text()), (0, same), out)
        self.put('scenarios/w/a.json', '{"a":1}\n')
        rc, out = self.mf('--update')
        self.assertEqual(rc, 0)
        self.assertIn('%s  scenarios/w/a.json\n' % sha(b'{"a":1}\n'), self.text())
        self.assertEqual(self.mf('--check')[0], 0)

    def test_bad_calls(self):
        self.assertEqual(self.mf()[0], 2)                                                    # one of --check/--update/--add is required
        self.assertEqual(self.mf('--check', '--update')[0], 2)
        self.assertEqual(self.mf('--check')[0], 2)                                           # no manifest file: unreadable
        self.assertEqual(self.mf('--add', '../escape')[0], 2)
        self.assertEqual(self.mf('--add', '/abs')[0], 2)
        self.assertFalse(os.path.exists(self.man))
        self.set_manifest('not a line\n')
        self.assertEqual(self.mf('--check')[0], 4)
        self.set_manifest('%s  ref/a\n%s  ref/a\n' % ('a' * 64, 'b' * 64))
        rc, out = self.mf('--check')
        self.assertEqual(rc, 4)
        self.assertIn('duplicate key ref/a', out)
        self.set_manifest('%s  input:nothing/known\n' % ('a' * 64))
        rc, out = self.mf('--check')
        self.assertEqual(rc, 3)
        self.assertIn('UNKNOWN input:nothing/known', out)

    def test_manifest_meta_volatile_fields(self):
        meta = {'scenario': 'x', 'cost_ms': 0.0, 'class_sizes': {'C': 2}, 'wall_s': 0.77, 'blocks': 1946, 'drain_waited_ms': 0, 'rss_kb': 56664}
        self.put('ref/x/meta.json', json.dumps(meta))
        self.assertEqual(self.mf('--add', 'ref/x/meta.json')[0], 0)
        other = dict(meta, wall_s=9.9, blocks=1, drain_waited_ms=15, rss_kb=1)
        self.put('ref/x/meta.json', json.dumps(other, indent=1))                            # also another layout and key order
        rc, out = self.mf('--check')
        self.assertEqual(rc, 0, out)
        reordered = dict(reversed(list(other.items())))
        self.put('ref/x/meta.json', json.dumps(reordered))
        self.assertEqual(self.mf('--check')[0], 0)
        for k, v in (('scenario', 'y'), ('cost_ms', 1.0), ('class_sizes', {'C': 3})):
            self.put('ref/x/meta.json', json.dumps(dict(meta, **{k: v})))
            rc, out = self.mf('--check')
            self.assertEqual(rc, 3, k)
            self.assertIn('STALE ref/x/meta.json', out)
        extra = dict(meta, new_field=1)
        self.put('ref/x/meta.json', json.dumps(extra))
        self.assertEqual(self.mf('--check')[0], 3)
        self.put('ref/x/meta.json', 'not json')
        self.assertEqual(self.mf('--check')[0], 3)

    def test_manifest_unkeyed(self):
        self.put('ref/x/m.jsonl', '{"i":0}\n')
        self.put('ref/x/m2.jsonl', '{"i":0}\n')
        self.put('ref/x/k.jsonl', 'a')
        self.put('ref/x/meta.json', '{}')
        self.put('ref/x/settings.jsonl', 'a')
        self.put('ref/x/objects.jsonl', 'a')
        self.put('ref/x/t.tape.jsonl', 'a')                                                  # the tape copy is keyed as tape/<id>.tape.jsonl
        self.put('ref/x/random.txt', 'a')
        self.put('tape/x.tape.jsonl', 'a')
        self.put('scenarios/w/x.json', '{}')
        self.put('scenarios/w/x.gcode', 'G28\n')                                             # PH13: the G-code of a scenario is keyed too
        self.put('scenarios/w/x.txt', 'a')
        self.set_manifest('')
        rc, out = self.mf('--check')
        self.assertEqual(rc, 3)
        lines = out.splitlines()
        self.assertEqual([ln for ln in lines if ln.startswith('UNKEYED')],
                         ['UNKEYED ref/x/k.jsonl', 'UNKEYED ref/x/m.jsonl', 'UNKEYED ref/x/m2.jsonl', 'UNKEYED ref/x/meta.json',
                          'UNKEYED ref/x/objects.jsonl', 'UNKEYED ref/x/settings.jsonl', 'UNKEYED scenarios/w/x.gcode',
                          'UNKEYED scenarios/w/x.json', 'UNKEYED tape/x.tape.jsonl'])
        self.assertEqual(self.mf('--add', 'ref/x/k.jsonl', 'ref/x/m.jsonl', 'ref/x/m2.jsonl', 'ref/x/meta.json', 'ref/x/objects.jsonl',
                                 'ref/x/settings.jsonl', 'scenarios/w/x.gcode', 'tape/x.tape.jsonl', 'scenarios/w/x.json')[0], 0)
        self.assertEqual(self.mf('--check')[0], 0)
        self.assertEqual(self.mf('--update')[0], 0)                                         # --update never adds a key
        self.assertEqual(len(self.text().splitlines()), 10)

    def test_manifest_configs_kcfg_class(self):
        data = b'[printer]\nkinematics: cartesian\n'
        self.put('configs/bare1.kcfg', data)
        self.put('configs/notes.txt', 'x\n')                                                  # only *.kcfg is a key
        lay = manifest.Layout(self.man)
        self.assertEqual([k for k in manifest.scan_keys(lay) if k.startswith('configs/')], ['configs/bare1.kcfg'])
        self.assertEqual(manifest.compute('configs/bare1.kcfg', lay), sha(data))
        self.set_manifest('')
        rc, out = self.mf('--check')
        self.assertEqual(rc, 3)
        self.assertEqual([ln for ln in out.splitlines() if ln.startswith('UNKEYED')], ['UNKEYED configs/bare1.kcfg'])
        self.assertEqual(self.mf('--add', 'configs/bare1.kcfg')[0], 0)
        self.assertEqual(self.mf('--check')[0], 0)
        self.put('configs/bare1.kcfg', data + b'max_velocity: 300\n')
        rc, out = self.mf('--check')
        self.assertEqual(rc, 3)
        self.assertIn('STALE configs/bare1.kcfg', out.splitlines())

    def test_mjsonl_hash_ignores_fo_and_formatting(self):
        a = self.put('ref/a/m.jsonl', '{"i":0,"fo":5,"name":"a"}\n{"i":1,"fo":9,"name":"b"}\n')
        b = self.put('ref/b/m.jsonl', '{"i":0,"fo":50,"name":"a"}\n{"i":1,"fo":0,"name":"b"}\n')
        c = self.put('ref/c/m.jsonl', '{ "i": 0, "name": "a" }\n{"i":1,"name":"b"}\n')                  # no fo at all, another layout
        want = sha(b'{"i":0,"name":"a"}\n{"i":1,"name":"b"}\n')
        for p in (a, b, c):
            self.assertEqual(manifest.mjsonl_hash(p), want, p)
        d = self.put('ref/d/m.jsonl', '{"i":0,"fo":5,"name":"a"}\n{"i":1,"fo":9,"name":"c"}\n')
        self.assertNotEqual(manifest.mjsonl_hash(d), want)
        e = self.put('ref/e/m.jsonl', '{"i":1,"fo":9,"name":"b"}\n{"i":0,"fo":5,"name":"a"}\n')          # the line order matters
        self.assertNotEqual(manifest.mjsonl_hash(e), want)
        f = self.put('ref/f/m.jsonl', '')
        self.assertEqual(manifest.mjsonl_hash(f), sha(b''))
        self.put('ref/g/m.jsonl', 'not json\n')
        with self.assertRaises(ValueError):
            manifest.mjsonl_hash(os.path.join(self.kc, 'ref/g/m.jsonl'))
        with self.assertRaises(manifest.Missing):
            manifest.mjsonl_hash(os.path.join(self.kc, 'ref/none/m.jsonl'))

    def test_m_and_m2_keys_use_the_fo_free_hash(self):
        for name in ('m.jsonl', 'm2.jsonl'):
            self.put('ref/x/' + name, '{"i":0,"fo":5,"name":"a"}\n{"i":1,"fo":9,"name":"b"}\n')
        rc, out = self.mf('--add', 'ref/x/m.jsonl', 'ref/x/m2.jsonl')
        self.assertEqual(rc, 0, out)
        want = sha(b'{"i":0,"name":"a"}\n{"i":1,"name":"b"}\n')
        self.assertIn('%s  ref/x/m.jsonl\n' % want, self.text())
        self.assertIn('%s  ref/x/m2.jsonl\n' % want, self.text())
        for name in ('m.jsonl', 'm2.jsonl'):                                                 # other fo values: still the same hash
            self.put('ref/x/' + name, '{"i":0,"fo":8,"name":"a"}\n{"i":1,"fo":1,"name":"b"}\n')
        self.assertEqual(self.mf('--check')[0], 0)
        self.assertEqual(self.mf('--update')[0], 0)
        self.assertIn('%s  ref/x/m.jsonl\n' % want, self.text())

    def test_check_ref_flags_a_changed_m_or_m2(self):
        lines = '{"i":0,"fo":5,"bytes":"01","name":"a"}\n{"i":1,"fo":9,"bytes":"02","name":"b"}\n'
        d = os.path.join(self.tmp, 'run', 'x')
        for name in ('m.jsonl', 'm2.jsonl'):
            self.put(name, lines, d)
        self.set_manifest(''.join('%s  ref/x/%s\n' % (manifest.mjsonl_hash(os.path.join(d, n)), n) for n in ('m.jsonl', 'm2.jsonl')))
        self.assertEqual(manifest.check_ref(self.man, d, {'m.jsonl'}, True), [])
        for name in ('m.jsonl', 'm2.jsonl'):
            self.put(name, lines.replace('"fo":5', '"fo":6'), d)                             # fo only: still equal
        self.assertEqual(manifest.check_ref(self.man, d, {'m.jsonl'}, True), [])
        for name in ('m.jsonl', 'm2.jsonl'):
            self.put(name, lines.replace('"bytes":"02"', '"bytes":"03"'), d)                 # a changed value is stale
            self.assertEqual(manifest.check_ref(self.man, d, {'m.jsonl'}, True), ['STALE ref/x/%s' % name], name)
            self.put(name, lines, d)

    def test_manifest_unkeyed_harness_and_vendored(self):
        self.put('tools/kc_ref/kc_ref.py', 'x = 1\n', self.host)
        self.put('tools/kc_ref/notes.txt', 'x\n', self.host)
        self.put('third_party/klipper_libm/fma.c', 'int f;\n', self.host)
        self.put('third_party/klipper_libm/extra.c', 'int g;\n', self.host)
        self.put('third_party/klipper_libm/VENDORED.md', 'licence\n', self.host)
        self.put('third_party/klipper_libm/MANIFEST.sha256', '%s  fma.c\n' % sha(b'int f;\n'), self.host)
        self.set_manifest('')
        rc, out = self.mf('--check')
        self.assertEqual(rc, 3)
        self.assertEqual([ln for ln in out.splitlines() if ln.startswith('UNKEYED')],
                         ['UNKEYED input:harness/kc_ref.py', 'UNKEYED third_party/klipper_libm/MANIFEST.sha256',
                          'UNKEYED third_party/klipper_libm/fma.c'])                         # only what MANIFEST.sha256 lists, and itself
        self.assertEqual(self.mf('--add', 'input:harness/kc_ref.py', 'third_party/klipper_libm/MANIFEST.sha256',
                                 'third_party/klipper_libm/fma.c')[0], 0)
        self.assertEqual(self.mf('--check')[0], 0)
        self.put('tools/kc_ref/kc_ref.py', 'x = 2\n', self.host)
        rc, out = self.mf('--check')
        self.assertEqual(rc, 3)
        self.assertIn('STALE input:harness/kc_ref.py', out)

    def test_manifest_missing_repo_key(self):
        self.set_manifest('%s  ref/x/m.jsonl\n%s  third_party/klipper_chelper/trapq.c\n' % ('a' * 64, 'b' * 64))
        rc, out = self.mf('--check')
        self.assertEqual(rc, 3)
        self.assertIn('MISSING ref/x/m.jsonl', out.splitlines())
        self.assertIn('MISSING third_party/klipper_chelper/trapq.c', out.splitlines())
        self.assertNotIn('UNCHECKED', out)
        before = self.text()
        rc, out = self.mf('--update')                                                        # nothing is written when a key is missing
        self.assertEqual((rc, self.text()), (3, before))
        rc, out = self.mf('--add', 'ref/x/m.jsonl')
        self.assertEqual((rc, self.text()), (3, before))
        self.assertIn('MISSING ref/x/m.jsonl', out)
        self.set_manifest('%s  input:owner/printer.cfg\n' % ('a' * 64))                     # an input: key stays UNCHECKED without --inputs
        rc, out = self.mf('--check')
        self.assertEqual(rc, 0)
        self.assertIn('UNCHECKED input:owner/printer.cfg', out)
        inputs = os.path.join(self.tmp, 'inputs')
        os.makedirs(inputs)
        rc, out = self.mf('--check', '--inputs', inputs)                                     # reachable now, and the file is not there
        self.assertEqual(rc, 3)
        self.assertIn('STALE input:owner/printer.cfg', out.splitlines())

    def test_manifest_vendored_and_tree_keys(self):
        self.put('third_party/klipper_libm/fma.c', 'int fma;\n', self.host)
        self.put('third_party/klipper_chelper/trapq.c', 'int trapq;\n', self.host)
        rc, out = self.mf('--add', 'third_party/klipper_libm/fma.c', 'third_party/klipper_chelper/trapq.c')
        self.assertEqual(rc, 0, out)
        self.assertIn('%s  third_party/klipper_libm/fma.c\n' % sha(b'int fma;\n'), self.text())        # resolved against host/
        self.assertIn('%s  third_party/klipper_chelper/trapq.c\n' % sha(b'int trapq;\n'), self.text())
        inputs = os.path.join(self.tmp, 'inputs')
        files = {'mcu.py': b'mcu\n', 'extras/ratos.py': b'link target\n', 'chelper/c_helper.so': b'\x7fELF\x00', 'a-b': b'1', 'a.b': b'2',
                 'a/b': b'3', 'A': b'4'}
        for rel, data in files.items():
            self.put('klipper/klippy/' + rel, data, inputs)
        want = ''.join('%s  %s\n' % (sha(files[r]), r) for r in sorted(files, key=lambda s: s.encode()))
        rc, out = self.mf('--add', 'input:klipper-tree', '--inputs', inputs)
        self.assertEqual(rc, 0, out)
        self.assertIn('%s  input:klipper-tree\n' % sha(want.encode()), self.text())
        self.assertEqual(self.mf('--check', '--inputs', inputs)[0], 0)
        self.put('klipper/klippy/new.py', 'x', inputs)
        rc, out = self.mf('--check', '--inputs', inputs)
        self.assertEqual(rc, 3)
        self.assertIn('STALE input:klipper-tree', out)

    def test_tree_hash_agrees_with_setup_inputs(self):
        """input:ratos-tree and input:klipper-tree equal what the treehash function of setup_inputs.sh computes (its inputs.sha256 keys)."""
        with open(os.path.join(HERE, '..', 'kc_ref', 'setup_inputs.sh')) as f:
            fn = re.search(r'^treehash\(\) \{.*\}$', f.read(), re.M)
        self.assertIsNotNone(fn, 'treehash() not found in setup_inputs.sh')
        inputs = os.path.join(self.tmp, 'inputs')
        # a small fixture: nested directories, names that sort differently by locale, a space, a file symlink, an empty file
        names = ['b/x.cfg', 'a-b', 'a.b', 'A', 'a b', 'z/y/w.py', 'empty', 'a/b', 'a_b']
        for root in ('ratos-configuration', os.path.join('klipper', 'klippy')):
            for n in names:
                self.put(os.path.join(root, n), b'' if n == 'empty' else ('%s in %s\n' % (n, root)).encode(), inputs)
            os.symlink(os.path.join(inputs, 'ratos-configuration', 'a.b'), os.path.join(inputs, root, 'link.py'))
        for key, top in (('input:ratos-tree', 'ratos-configuration'), ('input:klipper-tree', os.path.join('klipper', 'klippy'))):
            p = subprocess.run(['bash', '-c', fn.group(0) + '\ntreehash "$1"', 'bash', os.path.join(inputs, top)], stdout=subprocess.PIPE,
                               stderr=subprocess.PIPE, universal_newlines=True, env=dict(os.environ, LC_ALL='C'))
            self.assertEqual(p.returncode, 0, p.stderr)
            shell = p.stdout.strip()
            self.assertRegex(shell, r'^[0-9a-f]{64}$')
            rc, out = self.mf('--add', key, '--inputs', inputs)
            self.assertEqual(rc, 0, out)
            self.assertIn('%s  %s\n' % (shell, key), self.text(), key)
        # and a check of a manifest line written from the shell value passes
        self.assertEqual(self.mf('--check', '--inputs', inputs)[0], 0)

    def test_dict_cmds_key(self):
        d = {'version': 'v0.12-build-2026 host-x', 'build_versions': 'gcc', 'commands': {'a oid=%c': 1, 'b x=%u': 2},
             'responses': {'r y=%u': 3}, 'config': {'MCU': 'linux', 'CLOCK_FREQ': 50000000}, 'enumerations': {'pin': {'PB1': 1}},
             'static_strings': {}}
        inputs = os.path.join(self.tmp, 'inputs')
        self.put('dict/linux.dict', json.dumps(d), inputs)
        key = 'input:dict/linux.dict#cmds'
        want = sha(json.dumps({'commands': d['commands'], 'responses': d['responses'], 'config': d['config'], 'enumerations': d['enumerations']},
                              sort_keys=True, separators=(',', ':')).encode())
        rc, out = self.mf('--add', key, 'input:dict/linux.dict', '--inputs', inputs)
        self.assertEqual(rc, 0, out)
        self.assertIn('%s  %s\n' % (want, key), self.text())
        self.assertIn('%s  input:dict/linux.dict\n' % sha(json.dumps(d).encode()), self.text())
        d2 = dict(d, version='another build time and host', build_versions='x')            # the version and build data are not in the key
        d2 = dict(reversed(list(d2.items())))
        self.put('dict/linux.dict', json.dumps(d2, indent=2), inputs)
        rc, out = self.mf('--check', '--inputs', inputs)
        self.assertEqual(rc, 3)
        self.assertEqual([ln for ln in out.splitlines() if ln.startswith('STALE')], ['STALE input:dict/linux.dict'])   # the file hash only
        d3 = dict(d, commands={'a oid=%c': 1})
        self.put('dict/linux.dict', json.dumps(d3), inputs)
        rc, out = self.mf('--check', '--inputs', inputs)
        self.assertIn('STALE %s' % key, out.splitlines())
        self.put('dict/linux.dict', json.dumps({'commands': {}}), inputs)                   # a dictionary without the other parts
        self.assertIn('STALE %s' % key, self.mf('--check', '--inputs', inputs)[1].splitlines())

    def test_manifest_baseline_key(self):
        inputs = os.path.join(self.tmp, 'inputs')
        self.put('baseline/t4.serial', b'\x00\x01raw', inputs)
        key = 'input:baseline/t4.serial'
        rc, out = self.mf('--add', key, '--inputs', inputs)
        self.assertEqual(rc, 0, out)
        self.assertIn('%s  %s\n' % (sha(b'\x00\x01raw'), key), self.text())
        self.assertEqual(self.mf('--check', '--inputs', inputs)[0], 0)
        self.put('baseline/t4.serial', b'\x00\x01rAw', inputs)
        rc, out = self.mf('--check', '--inputs', inputs)
        self.assertEqual(rc, 3)
        self.assertIn('STALE input:baseline/t4.serial', out.splitlines())
        rc, out = self.mf('--check')                                                         # no --inputs
        self.assertEqual(rc, 0)
        self.assertIn('UNCHECKED input:baseline/t4.serial', out.splitlines())

    def test_manifest_update_keeps_header_lines(self):
        self.put('scenarios/w/a.json', '{}\n')
        header = HEADER + ('# klipper: 2817b348e23c779b68ae5f27f2b9b9af8cfcf0da\n# configurator: 9a820c035a4f112a5c78087ab343b5523be62831\n'
                           '# generator: 1234567890abcdef1234567890abcdef12345678\n'
                           '# venv: cffi==1.17.1 greenlet==3.0.3 pyserial==3.4 Jinja2==2.11.3 markupsafe==1.1.1 numpy==1.26.4\n')
        self.set_manifest('%s  scenarios/w/a.json\n' % sha(b'{}\n'), header)
        before = self.text()
        rc, out = self.mf('--update')                                                        # the harness commit moved on: still byte-identical
        self.assertEqual((rc, self.text()), (0, before), out)
        self.put('scenarios/w/a.json', '{"x":1}\n')
        rc, out = self.mf('--update')
        self.assertEqual(rc, 0)
        self.assertEqual(self.text(), header + '%s  scenarios/w/a.json\n' % sha(b'{"x":1}\n'))
        self.put('scenarios/w/b.json', '{}\n')
        self.assertEqual(self.mf('--add', 'scenarios/w/b.json')[0], 0)
        self.assertTrue(self.text().startswith(header))                                      # --add keeps them too


if __name__ == '__main__':
    unittest.main()
