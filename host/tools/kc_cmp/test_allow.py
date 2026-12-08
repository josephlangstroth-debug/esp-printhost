# SPDX-License-Identifier: GPL-3.0-only
# Self-test of allow.py (allow.json checks, contract 4.4 and P4). Stdlib only; runs natively:
#   JP --name s2-p0-cmp -- python3 -I -m unittest discover -s host/tools/kc_cmp -p 'test_*.py'
import json
import os
import shutil
import tempfile
import unittest

import allow


def entry(**kw):
    e = {'channel': 'k', 'regex': r'wall [0-9]+', 'reason': 'a wall-clock number', 'removed_by': 'G4'}
    e.update(kw)
    return e


class AllowCase(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix='kc_allow-')
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.path = os.path.join(self.tmp, 'allow.json')

    def put(self, entries, version=1):
        with open(self.path, 'w') as f:
            json.dump({'version': version, 'entries': entries}, f)

    def test_allow_rules(self):
        self.put([])
        self.assertEqual(allow.validate(self.path), [])                                    # the committed file: zero entries
        self.assertEqual(allow.validate(self.path, 'G12'), [])
        self.put([entry()])
        self.assertEqual(allow.validate(self.path), [])
        self.assertEqual(allow.validate(self.path, 'G3'), [])
        self.put([entry(channel='m')])                                                      # P4: nothing on m
        self.assertIn("channel 'm' is not \"k\"", ' '.join(allow.validate(self.path)))
        for ch in ('m2', 't', 'e', 's', None):
            self.put([entry(channel=ch)])
            self.assertEqual(len(allow.validate(self.path)), 1, ch)
        self.put([entry() for _ in range(5)])
        self.assertEqual(allow.validate(self.path), [])                                    # five are allowed
        self.put([entry() for _ in range(6)])
        self.assertIn('6 entries', ' '.join(allow.validate(self.path)))
        bad = entry()
        del bad['reason']
        self.put([bad])
        self.assertIn('reason is missing', ' '.join(allow.validate(self.path)))
        self.put([entry(reason='   ')])
        self.assertIn('reason is missing', ' '.join(allow.validate(self.path)))
        self.put([entry(removed_by='G13')])
        self.assertIn("removed_by 'G13' is not in G0..G12", ' '.join(allow.validate(self.path)))
        self.put([entry(removed_by=None)])
        self.assertEqual(len(allow.validate(self.path)), 1)

    def test_removed_by_at_or_before_the_gate_is_rejected(self):
        for rb in ('G3', 'G4'):
            self.put([entry(removed_by=rb)])
            errs = allow.validate(self.path, 'G4')
            self.assertEqual(len(errs), 1, rb)
            self.assertIn('removed_by %s' % rb, errs[0])
        self.put([entry(removed_by='G5')])
        self.assertEqual(allow.validate(self.path, 'G4'), [])
        self.put([entry(removed_by='G10')])
        self.assertEqual(len(allow.validate(self.path, 'G9')), 0)                          # G10 comes after G9, not before ("G1" < "G10" as text)
        self.assertEqual(len(allow.validate(self.path, 'G10')), 1)
        self.assertEqual(len(allow.validate(self.path, 'G12')), 1)
        self.put([entry(removed_by='G0')])
        self.assertEqual(len(allow.validate(self.path, 'G0')), 1)
        with self.assertRaises(ValueError):
            allow.validate(self.path, 'G13')

    def test_shape_errors_and_unreadable_file(self):
        self.put([], version=2)
        self.assertEqual(allow.validate(self.path), ['version is not 1'])
        self.put([entry(regex='(')])
        self.assertIn('does not compile', ' '.join(allow.validate(self.path)))
        self.put([entry(regex='')])
        self.assertIn('regex is missing', ' '.join(allow.validate(self.path)))
        with open(self.path, 'w') as f:
            json.dump({'version': 1, 'entries': 'none'}, f)
        self.assertEqual(allow.validate(self.path), ['entries is not a list'])
        self.put(['text'])
        self.assertIn('is not an object', ' '.join(allow.validate(self.path)))
        with open(self.path, 'w') as f:
            f.write('{nope')
        self.assertIn('is not JSON', allow.validate(self.path)[0])
        with self.assertRaises(allow.AllowError):
            allow.load(self.path)
        with open(self.path, 'w') as f:
            f.write('[]')
        with self.assertRaises(allow.AllowError):
            allow.load(self.path)

    def test_k_patterns(self):
        self.put([entry(regex=r'wall [0-9]+'), entry(regex='x')])
        rx = allow.k_patterns(self.path)
        self.assertTrue(rx[0].fullmatch('wall 12'))
        self.assertFalse(rx[0].fullmatch('wall 12 more'))                                  # fullmatch, not search
        self.assertEqual(len(rx), 2)


if __name__ == '__main__':
    unittest.main()
