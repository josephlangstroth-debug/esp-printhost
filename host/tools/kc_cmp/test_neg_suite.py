# SPDX-License-Identifier: GPL-3.0-only
# Self-test of neg_suite.py and `kc_cmp.py neg-suite` (contract 5.2 and 5.5: 45 mutations of an invented stream). Stdlib only; runs natively:
#   JP --name s2-p0-neg -- python3 -I -m unittest discover -s host/tools/kc_cmp -p 'test_neg_suite.py'
import contextlib
import io
import json
import os
import shutil
import tempfile
import unittest
from unittest import mock

import kc_chan
import kc_cmp
import manifest
import neg_suite
import rules


def run(args):
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        rc = kc_cmp.main(args)
    return rc, out.getvalue()


def expected_of(mid):
    return next(m[3] for m in neg_suite.MUTATIONS if m[0] == mid)


def tree(d):
    """{relative path: bytes} of every file below d."""
    out = {}
    for dp, _, fns in os.walk(d):
        for n in fns:
            with open(os.path.join(dp, n), 'rb') as f:
                out[os.path.relpath(os.path.join(dp, n), d)] = f.read()
    return out


def rows(d, fname):
    """The parsed lines of a JSON-lines file of the invented stream."""
    with open(os.path.join(d, fname), encoding='ascii') as f:
        return [json.loads(ln) for ln in f.read().split('\n')[:-1]]


class Case(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix='kc_neg_test-')
        self.addCleanup(shutil.rmtree, self.tmp, True)

    def stream(self):
        return neg_suite.build_stream(os.path.join(self.tmp, 'ref', neg_suite.REF_ID))

    def mutated(self, mid):
        ref = self.stream()
        got = os.path.join(self.tmp, 'got', mid)
        shutil.copytree(ref, got)
        dict(((m[0], m[2]) for m in neg_suite.MUTATIONS))[mid](got)
        return ref, got

    # ---- the table ---------------------------------------------------------------------------------------------------------------

    def test_ids_and_names_follow_contract(self):
        self.assertEqual([m[0] for m in neg_suite.MUTATIONS], ['N%02d' % i for i in range(1, 46)])
        self.assertEqual(neg_suite.MUTATIONS[19][1], 'a 64-bit clock re-encoded with a 32-bit VLQ')
        self.assertEqual(neg_suite.MUTATIONS[29][1], 'stale manifest item')
        self.assertEqual(neg_suite.MUTATIONS[0][1], 'changed value in S')
        self.assertEqual(len(set(m[1] for m in neg_suite.MUTATIONS)), 45)
        self.assertTrue(all(callable(m[2]) for m in neg_suite.MUTATIONS))

    def test_expected_tags(self):
        want = {'N12': 'P3 clock', 'N13': 'P3 clock', 'N20': 'P1 payload', 'N23': 'P5 derived', 'N24': 'P5 derived', 'N25': 'P6 rpi',
                'N26': 'P6 rpi', 'N27': 'P4 allow', 'N28': 'P4 allow', 'N29': 'P4 allow', 'N30': 'STALE', 'N31': 'T tape',
                'N32': 'T tape', 'N33': 'E events', 'N34': 'S status', 'N35': 'K text', 'N37': 'CFG settings', 'N38': 'CFG settings',
                'N39': 'CFG settings', 'N40': 'CFG settings', 'N41': 'OBJ objects', 'N42': 'OBJ objects', 'N43': 'S status',
                'N44': 'S status', 'N45': 'S status'}
        for mid, tag in want.items():
            self.assertEqual(expected_of(mid), tag, mid)

    # ---- the suite ---------------------------------------------------------------------------------------------------------------

    def test_suite_passes_and_prints_line(self):
        rc, out = run(['neg-suite'])
        self.assertEqual((rc, out.strip()), (0, 'neg-suite: ok (45 mutations rejected, self-compare pass)'))

    def test_out_dir_keeps_the_reference_and_every_mutation(self):
        out_dir = os.path.join(self.tmp, 'keep')
        rc, out = run(['neg-suite', '--out', out_dir])
        self.assertEqual((rc, out.strip()), (0, neg_suite.SUMMARY))
        self.assertTrue(os.path.isfile(os.path.join(out_dir, 'ref', 'neg', 'm.jsonl')))
        for mid, _, _, _ in neg_suite.MUTATIONS:
            self.assertTrue(os.path.isfile(os.path.join(out_dir, 'got', mid, 'm.jsonl')), mid)
        self.assertEqual(run(['neg-suite', '--out', out_dir])[0], 0)          # a rerun into the same directory starts clean

    def test_out_accepts_an_existing_empty_directory(self):
        out_dir = os.path.join(self.tmp, 'empty')
        os.mkdir(out_dir)
        self.assertEqual(run(['neg-suite', '--out', out_dir])[0], 0)
        self.assertTrue(os.path.isfile(os.path.join(out_dir, neg_suite.OUT_MARKER)))

    def test_out_refuses_a_non_empty_directory_it_did_not_create(self):
        # a stand-in for host/test/kc: committed references, a real manifest, and a directory named like ours
        victim = os.path.join(self.tmp, 'kc')
        os.makedirs(os.path.join(victim, 'ref', 'w1'))
        os.makedirs(os.path.join(victim, 'got'))
        files = {'ref/w1/m.jsonl': b'real reference\n', 'got/keep.txt': b'keep\n', 'refs.sha256': b'real manifest\n', 'notes.txt': b'x\n'}
        for rel, data in files.items():
            with open(os.path.join(victim, rel), 'wb') as f:
                f.write(data)
        before = tree(victim)
        err, out_io = io.StringIO(), io.StringIO()
        with contextlib.redirect_stderr(err), contextlib.redirect_stdout(out_io):
            rc = kc_cmp.main(['neg-suite', '--out', victim])
        self.assertEqual(rc, 2)
        self.assertEqual(out_io.getvalue(), '')
        self.assertIn('not created by neg-suite', err.getvalue())
        self.assertEqual(tree(victim), before)                                # nothing deleted, nothing overwritten, no marker added

    def test_out_refuses_a_file_or_a_symlink(self):
        path = os.path.join(self.tmp, 'afile')
        with open(path, 'w') as f:
            f.write('x')
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(run(['neg-suite', '--out', path])[0], 2)
            link = os.path.join(self.tmp, 'alink')
            os.symlink(self.tmp, link)
            self.assertEqual(run(['neg-suite', '--out', link])[0], 2)

    def test_run_itself_refuses_an_unmarked_directory(self):
        victim = os.path.join(self.tmp, 'direct')
        os.makedirs(os.path.join(victim, 'ref'))
        with open(os.path.join(victim, 'refs.sha256'), 'w') as f:
            f.write('real\n')
        with self.assertRaises(neg_suite.OutDirError):
            neg_suite.run(victim)
        with open(os.path.join(victim, 'refs.sha256')) as f:
            self.assertEqual(f.read(), 'real\n')

    def test_a_broken_rule_is_reported(self):
        with mock.patch.object(rules, 'check_m', return_value=[]):
            rc, out = run(['neg-suite'])
        self.assertEqual(rc, 1, out)
        self.assertIn('NOT REJECTED: N01 changed value in S', out)
        self.assertNotIn('neg-suite: ok', out)

    def test_a_mutation_that_changes_nothing_is_reported(self):
        table = [('N04', 'dropped message', lambda d: d, None), ('N12', 'req_clock + 1 on a Python message', lambda d: d, 'P3 clock')]
        with mock.patch.object(neg_suite, 'MUTATIONS', table):
            rc, out = run(['neg-suite'])
        self.assertEqual(rc, 1)
        self.assertEqual(out.splitlines(), ['NOT REJECTED: N04 dropped message', 'NOT REJECTED: N12 req_clock + 1 on a Python message'])

    def test_a_rejection_for_the_wrong_reason_is_reported(self):
        table = [('N04', 'dropped message', neg_suite.MUTATIONS[3][2], 'P3 clock')]       # it fails, but not on P3
        with mock.patch.object(neg_suite, 'MUTATIONS', table):
            rc, out = run(['neg-suite'])
        self.assertEqual((rc, out.strip()), (1, 'NOT REJECTED: N04 dropped message'))

    def test_a_failing_self_compare_is_reported(self):
        with mock.patch.object(kc_cmp, 'compare', return_value=(['kc_cmp: FAIL (1 failing rules)'], 1)):
            rc, out = run(['neg-suite'])
        self.assertEqual(rc, 1)
        self.assertIn('SELF-COMPARE FAILED', out)
        self.assertNotIn('neg-suite: ok', out)

    def test_renumbered_oids_still_fail(self):
        ref, got = self.mutated('N22')
        rc, out = run(['compare', '--ref', ref, '--got', got, '--allow', os.path.join(ref, 'allow.json')])
        self.assertEqual(rc, 1, out)
        self.assertIn('kc_cmp m T8  FAIL at class index 0:', out)             # a class that exists on the got side only
        self.assertIn('ref `<none>`', out)
        self.assertIn('[FAIL: P2 count]', out)

    def test_every_mutation_changes_the_stream_and_is_rejected_as_declared(self):
        ref = self.stream()
        base = tree(ref)
        for mid, name, mutate, expected in neg_suite.MUTATIONS:
            got = os.path.join(self.tmp, 'got', mid)
            shutil.copytree(ref, got)
            self.assertEqual(mutate(got), got, mid)
            self.assertNotEqual(tree(got), base, '%s %s changes nothing' % (mid, name))
            rc, out, _ = neg_suite.compare_dirs(ref, got)
            self.assertEqual(rc, 3 if mid == 'N30' else 1, '%s %s: %s' % (mid, name, out))
            if expected:
                self.assertIn('[FAIL: %s]' % expected if expected != 'STALE' else 'STALE ref/neg/m.jsonl', out, mid)

    def test_stale_manifest_names_its_key_and_exits_3(self):
        ref, got = self.mutated('N30')
        rc, out = run(['compare', '--ref', ref, '--got', got, '--manifest', os.path.join(got, 'refs.sha256')])
        self.assertEqual((rc, out.strip()), (3, 'STALE ref/neg/m.jsonl'))

    # ---- the invented stream -----------------------------------------------------------------------------------------------------

    def test_stream_holds_every_class_and_the_guard_values(self):
        ref = self.stream()
        recs = kc_chan.read_channel(os.path.join(ref, 'm.jsonl'))
        self.assertEqual(kc_chan.class_sizes(recs), {'C': 11, 'S': 8, 'T7': 6, 'T10': 3, 'D20': 3, 'D22': 2, 'X3': 2})
        derived = [(r['name'], dict((k, v) for k, v in r['args'])) for r in recs if r['name'] in ('allocate_oids', 'finalize_config')]
        self.assertEqual(derived, [('allocate_oids', {'count': 29}), ('finalize_config', {'crc': 942140474})])
        m2 = kc_chan.read_channel(os.path.join(ref, 'm2.jsonl'))
        self.assertEqual([(r['name'], r['args']) for r in m2], [('allocate_oids', [['count', 0]]), ('finalize_config', [['crc', 3912464276]])])
        self.assertEqual(sum(1 for r in recs if r['name'] == 'queue_digital_out' and r['phase'] == 'C'), 2)
        for ch in ('t.tape.jsonl', 'e.jsonl', 'k.jsonl', 's.jsonl', 'settings.jsonl', 'objects.jsonl', 'allow.json', 'meta.json'):
            self.assertTrue(os.path.isfile(os.path.join(ref, ch)), ch)
        self.assertEqual(run(['self', '--ref', ref])[0], 0)                   # canonical: i, cls and the class order are right

    def test_stream_is_deterministic(self):
        a = tree(neg_suite.build_stream(os.path.join(self.tmp, 'a')))
        b = tree(neg_suite.build_stream(os.path.join(self.tmp, 'b')))
        self.assertEqual(a, b)

    def test_dictionary_has_twenty_commands_and_describes_the_stream(self):
        text = neg_suite.dict_text()
        self.assertEqual(sum(1 for ln in text.splitlines() if ln.startswith('  "')), 20)
        ref = self.stream()
        cmds = kc_chan.load_dict(os.path.join(ref, 'invented.dict'))
        self.assertEqual(len(cmds), 20)
        for r in kc_chan.read_channel(os.path.join(ref, 'm.jsonl')):
            self.assertEqual([a for a, _ in r['args']], [a for a, _ in cmds[r['name']]], r['name'])

    def test_vlq_encoder(self):
        self.assertEqual(neg_suite.vlq(0).hex(), '00')
        self.assertEqual(neg_suite.vlq(95).hex(), '5f')
        self.assertEqual(neg_suite.vlq(96).hex(), '8060')
        self.assertEqual(neg_suite.vlq(-1).hex(), '7f')
        self.assertEqual(neg_suite.vlq(7085679999)[0], 0x9a)                  # bits 28-34 in the first byte
        for v in (0, 1, 95, 96, 0x2fff, 0x3000, 0x17ffff, 0x180000, 0xbffffff, 0xc000000, 0xffffffff, 7085679999, 2 ** 35 - 1):
            got = 0
            for b in neg_suite.vlq(v):
                got = (got << 7) | (b & 0x7f)
            self.assertEqual(got, v, hex(v))

    def test_n20_loses_the_high_bits_of_the_first_byte(self):
        ref, got = self.mutated('N20')
        r = [x for x in kc_chan.read_channel(os.path.join(ref, 'm.jsonl')) if x['cls'] == 'T7'][0]
        g = [x for x in kc_chan.read_channel(os.path.join(got, 'm.jsonl')) if x['cls'] == 'T7'][0]
        self.assertEqual(r['args'][1], ['report_clock', 7085679999])
        self.assertEqual(g['args'], r['args'])                                # the Python integer is unchanged, only the bytes are not
        rb, gb = bytes.fromhex(r['bytes']), bytes.fromhex(g['bytes'])
        self.assertEqual((rb[2], gb[2]), (0x9a, 0x8a))
        self.assertEqual(rb[:2], gb[:2])
        self.assertEqual(rb[3:], gb[3:])
        self.assertEqual(neg_suite.vlq(7085679999), rb[2:7])                  # re-encoding with the five-byte VLQ would be a no-op

    def test_n34_is_exactly_one_ulp(self):
        ref, got = self.mutated('N34')
        r = kc_chan.read_channel(os.path.join(ref, 's.jsonl'))[0]['pt']['f']
        g = kc_chan.read_channel(os.path.join(got, 's.jsonl'))[0]['pt']['f']
        import struct
        bits = lambda h: struct.unpack('<q', struct.pack('<d', float.fromhex(h)))[0]
        self.assertEqual(bits(g) - bits(r), 1)

    def test_stream_settings_and_objects_files(self):
        ref = self.stream()
        self.assertEqual(rows(ref, 'settings.jsonl'), [
            {'i': 0, 'sec': 'mcu', 'opt': 'serial', 'ty': 'str', 'val': '/dev/example', 'acc': 0, 'file': True},
            {'i': 1, 'sec': 'mcu', 'opt': 'baud', 'ty': 'int', 'val': 250000, 'acc': 1, 'file': False},
            {'i': 2, 'sec': 'stepper_x', 'opt': 'rotation_distance', 'ty': 'float', 'val': {'f': '0x1.4000000000000p+5'}, 'acc': 2, 'file': True}])
        self.assertEqual(rows(ref, 'objects.jsonl'), [{'i': 0, 'name': 'gcode', 'cls': 'GCodeDispatch'}, {'i': 1, 'name': 'pins', 'cls': 'PrinterPins'},
                                                      {'i': 2, 'name': 'mcu', 'cls': 'MCU'}])

    def test_config_artifact_mutations_change_one_thing(self):
        ref = self.stream()
        want = {'N37': ('settings.jsonl', 'val', 1), 'N39': ('settings.jsonl', 'acc', 2), 'N40': ('settings.jsonl', 'file', 0),
                'N42': ('objects.jsonl', 'cls', 2)}
        for mid, (fname, key, line) in want.items():
            _, got = self.mutated(mid)
            a, b = rows(ref, fname), rows(got, fname)
            self.assertEqual(len(a), len(b), mid)
            self.assertEqual([k for k in range(len(a)) if a[k] != b[k]], [line], mid)
            self.assertEqual([k for k in a[line] if a[line][k] != b[line][k]], [key], mid)
        _, got = self.mutated('N38')
        self.assertEqual(rows(got, 'settings.jsonl'), [r for r in rows(ref, 'settings.jsonl') if r['i'] != 1])
        _, got = self.mutated('N41')
        o = rows(ref, 'objects.jsonl')
        self.assertEqual(rows(got, 'objects.jsonl'), [o[0], o[2], o[1]])
        self.assertEqual(rows(got, 'settings.jsonl'), rows(ref, 'settings.jsonl'))            # the other file is untouched
        self.assertEqual(rows(got, 'objects.jsonl')[1]['name'], 'mcu')

    def test_the_manifest_keys_the_two_artifact_files_and_hashes_m_without_fo(self):
        ref = self.stream()
        keys = {ln.split('  ', 1)[1]: ln.split('  ', 1)[0] for ln in neg_suite.manifest_text(ref)[1:]}
        self.assertEqual(sorted(keys), ['ref/neg/e.jsonl', 'ref/neg/k.jsonl', 'ref/neg/m.jsonl', 'ref/neg/m2.jsonl', 'ref/neg/meta.json',
                                        'ref/neg/objects.jsonl', 'ref/neg/s.jsonl', 'ref/neg/settings.jsonl', 'tape/neg.tape.jsonl'])
        self.assertEqual(keys['ref/neg/m.jsonl'], manifest.mjsonl_hash(os.path.join(ref, 'm.jsonl')))
        self.assertEqual(keys['ref/neg/m2.jsonl'], manifest.mjsonl_hash(os.path.join(ref, 'm2.jsonl')))
        self.assertEqual(keys['ref/neg/settings.jsonl'], manifest.file_hash(os.path.join(ref, 'settings.jsonl')))
        self.assertEqual(keys['ref/neg/objects.jsonl'], manifest.file_hash(os.path.join(ref, 'objects.jsonl')))


if __name__ == '__main__':
    unittest.main()
