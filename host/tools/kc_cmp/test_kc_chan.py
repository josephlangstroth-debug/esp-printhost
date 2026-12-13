# SPDX-License-Identifier: GPL-3.0-only
# Self-test of kc_chan.py (class rule, canonical order, text, writer; contract 4.2, amendments 24 and 63). Stdlib only; runs natively:
#   JP --name s2-p0-chan -- python3 -I -m unittest discover -s host/tools/kc_cmp -p 'test_kc_chan.py'
import contextlib
import io
import json
import os
import shutil
import tempfile
import unittest

import kc_chan
from kc_chan import derive_class, hexfloat

# an invented six-command dictionary (the formats are those of the real one)
DICT = {'commands': {
    'allocate_oids count=%c': 8,
    'queue_step oid=%c interval=%u count=%hu add=%hi': 1,
    'trsync_start oid=%c report_clock=%u report_ticks=%u expire_reason=%c': 2,
    'queue_digital_out oid=%c clock=%u on_ticks=%u': 3,
    'tmcuart_send oid=%c write=%*s read=%c': 4,
    'config_spi oid=%c pin=%u cs_active_high=%c': 5,
}}


def rec(name, args, phase='R', **kw):
    """A raw M record as a producer writes it (a Python-sent one unless py=False is given)."""
    r = {'i': 0, 'q': 0, 'phase': phase, 'py': True, 'name': name, 'bytes': '00', 'args': [list(p) for p in args],
         'min_clock': 0, 'req_clock': 0, 'notify_id': 0}
    r.update(kw)
    return r


def alloc(count=19):
    return rec('allocate_oids', [('count', count)], 'C', bytes='0513')


def step(n=1):
    return rec('queue_step', [('oid', 8), ('interval', n), ('count', 4), ('add', 0)], py=False, q=None, min_clock=None, req_clock=None,
               notify_id=None)


def trsync(oid, **kw):
    return rec('trsync_start', [('oid', oid), ('report_clock', 100), ('report_ticks', 5), ('expire_reason', 1)], **kw)


def digital(oid, phase='R'):
    return rec('queue_digital_out', [('oid', oid), ('clock', 7), ('on_ticks', 0)], phase)


def tmcuart(oid, write='0a0b'):
    return rec('tmcuart_send', [('oid', oid), ('write', write), ('read', 1)])


def cls(name, args, phase='R', state=None):
    return derive_class(rec(name, args, phase), {} if state is None else state)


class ChanCase(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix='kc_chan-')
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.dict = os.path.join(self.tmp, 'test.dict')
        with open(self.dict, 'w') as f:
            json.dump(DICT, f)
        self.d = os.path.join(self.tmp, 'run')
        os.mkdir(self.d)

    def write_m(self, recs, name='m.jsonl'):
        kc_chan.write_channel(os.path.join(self.d, name), recs)

    def read_bytes(self, name):
        with open(os.path.join(self.d, name), 'rb') as f:
            return f.read()

    def lines(self, name='m.jsonl'):
        return self.read_bytes(name).decode('ascii').split('\n')[:-1]

    def cli(self):
        err = io.StringIO()
        with contextlib.redirect_stderr(err), contextlib.redirect_stdout(io.StringIO()):
            rc = kc_chan.main(['normalise', '--dir', self.d, '--dict', self.dict])
        return rc, err.getvalue()

    def test_hexfloat(self):
        self.assertEqual([hexfloat(x) for x in (0.5, -0.0, float('inf'), float('nan'), 6.0)],
                         ['0x1.0000000000000p-1', '-0x0.0p+0', 'inf', 'nan', '0x1.8000000000000p+2'])

    def test_classes(self):
        self.assertEqual(cls('queue_digital_out', [('oid', 22)], 'C'), 'C')          # phase C is C whatever the name
        self.assertEqual(cls('queue_step', [('oid', 8)], 'C'), 'C')
        for name in ('queue_step', 'set_next_step_dir', 'reset_step_clock'):
            self.assertEqual(cls(name, [('oid', 8)]), 'S')
        self.assertEqual(cls('trsync_start', [('oid', 7)]), 'T7')
        self.assertEqual(cls('trsync_set_timeout', [('oid', 7)]), 'T7')
        self.assertEqual(cls('trsync_trigger', [('oid', 7)]), 'T7')
        self.assertEqual(cls('stepper_stop_on_trigger', [('oid', 14), ('trsync_oid', 7)]), 'T7')
        state = {}
        self.assertEqual(cls('endstop_home', [('oid', 6), ('trsync_oid', 7)], state=state), 'T7')
        self.assertEqual(cls('endstop_home', [('oid', 6), ('trsync_oid', 0)], state=state), 'T7')
        self.assertEqual(cls('queue_digital_out', [('oid', 22)]), 'D22')
        self.assertEqual(cls('tmcuart_send', [('oid', 3)]), 'X3')

    def test_stop_before_start_is_unclassifiable(self):
        with self.assertRaisesRegex(ValueError, 'unclassifiable'):
            cls('endstop_home', [('oid', 6), ('trsync_oid', 0)])
        with self.assertRaisesRegex(ValueError, 'unclassifiable'):                  # another endstop's start does not teach oid 6
            state = {}
            cls('endstop_home', [('oid', 9), ('trsync_oid', 10)], state=state)
            cls('endstop_home', [('oid', 6), ('trsync_oid', 0)], state=state)

    def test_canonical_order(self):
        self.write_m([digital(22), step(1), alloc(), trsync(7), step(2), trsync(10), digital(20)])
        rc, err = self.cli()
        self.assertEqual(rc, 0, err)
        out = kc_chan.read_channel(os.path.join(self.d, 'm.jsonl'))
        self.assertEqual([r['cls'] for r in out], ['C', 'S', 'S', 'T7', 'T10', 'D20', 'D22'])
        self.assertEqual([r['i'] for r in out], list(range(7)))
        self.assertEqual([r['fo'] for r in out], [2, 1, 4, 3, 5, 6, 0])           # fo keeps the producer index
        self.assertEqual([r['args'][1][1] for r in out if r['cls'] == 'S'], [1, 2])    # arrival order inside S
        self.assertTrue(all(list(r) == list(kc_chan.KEYS[:-1]) for r in out))

    def test_idempotent(self):
        self.write_m([digital(22), step(1), alloc(), trsync(7), step(2), trsync(10), digital(20)])
        self.assertEqual(self.cli()[0], 0)
        first, meta = self.read_bytes('m.jsonl'), self.read_bytes('meta.json')
        self.assertEqual(self.cli()[0], 0)
        self.assertEqual((self.read_bytes('m.jsonl'), self.read_bytes('meta.json')), (first, meta))

    def test_unknown_name_or_arg_names_rejected(self):
        bad_name = rec('no_such_command', [('oid', 1)])
        swapped = rec('queue_step', [('oid', 8), ('count', 4), ('interval', 1), ('add', 0)])
        short = rec('queue_step', [('oid', 8), ('interval', 1), ('count', 4)])
        for bad in (bad_name, swapped, short):
            self.write_m([alloc(), bad])
            before = self.read_bytes('m.jsonl')
            rc, err = self.cli()
            self.assertEqual(rc, 4, err)
            self.assertIn('kc_chan:', err)
            self.assertEqual(self.read_bytes('m.jsonl'), before)                    # nothing is rewritten
            self.assertFalse(os.path.exists(os.path.join(self.d, 'meta.json')))

    def test_recorded_class_mismatch_rejected(self):
        self.write_m([alloc(), digital(5, 'R')])
        recs = kc_chan.read_channel(os.path.join(self.d, 'm.jsonl'))
        recs[1]['cls'] = 'S'                                                          # derives D5
        self.write_m(recs)
        rc, err = self.cli()
        self.assertEqual(rc, 4)
        self.assertIn("recorded class 'S' but it derives 'D5'", err)

    def test_first_record_exact_line(self):
        self.write_m([alloc(), digital(22), step(1), trsync(7)])
        self.assertEqual(self.cli()[0], 0)
        self.assertEqual(self.lines()[0], '{"i":0,"q":0,"phase":"C","py":true,"name":"allocate_oids","bytes":"0513","args":[["count",19]],'
                                          '"min_clock":0,"req_clock":0,"notify_id":0,"fo":0,"cls":"C","text":"allocate_oids count=19"}')

    def test_meta_class_sizes_written(self):
        self.write_m([alloc(), rec('allocate_oids', [('count', 2)], 'C'), digital(22), step(1), step(2), trsync(7)])
        with open(os.path.join(self.d, 'meta.json'), 'w') as f:
            json.dump({'scenario': 'x', 'cost_ms': 0.0, 'class_sizes': None, 'blocks': 3}, f)
        self.assertEqual(self.cli()[0], 0)
        with open(os.path.join(self.d, 'meta.json')) as f:
            meta = json.load(f)
        self.assertEqual(meta['class_sizes'], {'C': 2, 'S': 2, 'T7': 1, 'D22': 1})
        self.assertEqual(list(meta), ['scenario', 'cost_ms', 'class_sizes', 'blocks'])      # the other keys stay, in place
        self.assertEqual(list(meta['class_sizes']), ['C', 'S', 'T7', 'D22'])

    def test_normalise_dir_with_only_m_jsonl(self):
        self.write_m([digital(22), alloc()])
        self.assertEqual(sorted(os.listdir(self.d)), ['m.jsonl'])
        self.assertEqual(self.cli()[0], 0)
        self.assertEqual(sorted(os.listdir(self.d)), ['m.jsonl', 'meta.json'])        # no m2.jsonl, no leftover temporary file
        with open(os.path.join(self.d, 'meta.json')) as f:
            self.assertEqual(json.load(f), {'class_sizes': {'C': 1, 'D22': 1}})
        self.assertEqual(kc_chan.normalise_dir(self.d, self.dict), {'C': 1, 'D22': 1})

    def test_m2_is_normalised_and_does_not_set_the_sizes(self):
        self.write_m([digital(22), alloc()])
        self.write_m([alloc(0)], 'm2.jsonl')
        self.assertEqual(self.cli()[0], 0)
        self.assertEqual(kc_chan.read_channel(os.path.join(self.d, 'm2.jsonl'))[0]['text'], 'allocate_oids count=0')
        with open(os.path.join(self.d, 'meta.json')) as f:
            self.assertEqual(json.load(f)['class_sizes'], {'C': 1, 'D22': 1})

    def test_big_integers_survive_normalise(self):
        big = trsync(7, req_clock=9007199254740993, min_clock=18446744073709551615)
        big['args'][1][1] = 4294967296005
        self.write_m([alloc(), big])
        self.assertEqual(self.cli()[0], 0)
        want = ('{"i":1,"q":0,"phase":"R","py":true,"name":"trsync_start","bytes":"00","args":[["oid",7],["report_clock",4294967296005],'
                '["report_ticks",5],["expire_reason",1]],"min_clock":18446744073709551615,"req_clock":9007199254740993,"notify_id":0,'
                '"fo":1,"cls":"T7","text":"trsync_start oid=7 report_clock=4294967296005 report_ticks=5 expire_reason=1"}')
        self.assertEqual(self.lines()[1], want)

    def test_bytes_argument_text(self):
        # XC-05: a %*s argument is a hex string in args and in text, never a Python repr
        self.write_m([alloc(), tmcuart(3), tmcuart(3, '')])
        self.assertEqual(self.cli()[0], 0)
        out = kc_chan.read_channel(os.path.join(self.d, 'm.jsonl'))
        self.assertEqual([r['text'] for r in out[1:]], ['tmcuart_send oid=3 write=0a0b read=1', 'tmcuart_send oid=3 write= read=1'])
        self.assertEqual([r['args'] for r in out[1:]], [[['oid', 3], ['write', '0a0b'], ['read', 1]], [['oid', 3], ['write', ''], ['read', 1]]])
        self.assertEqual([r['cls'] for r in out[1:]], ['X3', 'X3'])
        for bad in ('0A0B', 'abc', 'zz', 7):                                         # a buffer must be lowercase hex of whole bytes
            self.write_m([alloc(), tmcuart(3, bad)])
            self.assertEqual(self.cli()[0], 4, bad)

    def test_enumeration_arguments_print_as_their_key(self):
        # a W1-shaped Python-sent record (W1 m.jsonl line 1): enumerated parameters carry the key string, printed verbatim, unquoted
        w1 = rec('config_spi', [('oid', 0), ('pin', 'PB12'), ('cs_active_high', 0)], 'C', bytes='26001c00')
        self.write_m([alloc(), w1])
        self.assertEqual(self.cli()[0], 0)
        out = kc_chan.read_channel(os.path.join(self.d, 'm.jsonl'))
        self.assertEqual(out[1]['text'], 'config_spi oid=0 pin=PB12 cs_active_high=0')
        self.assertEqual(out[1]['args'], [['oid', 0], ['pin', 'PB12'], ['cs_active_high', 0]])      # args unchanged
        self.assertEqual(out[1]['bytes'], '26001c00')

    def test_cases_are_grouped_and_learn_separately(self):
        a = [rec('endstop_home', [('oid', 6), ('trsync_oid', 7)], case=0), rec('endstop_home', [('oid', 6), ('trsync_oid', 0)], case=0)]
        b = [rec('endstop_home', [('oid', 6), ('trsync_oid', 9)], case=1), rec('endstop_home', [('oid', 6), ('trsync_oid', 0)], case=1)]
        out, sizes = kc_chan.normalise_records([b[0], a[0], b[1], a[1]])          # no dictionary: endstop_home is not in the invented one
        self.assertEqual([(r['case'], r['cls']) for r in out], [(0, 'T7'), (0, 'T7'), (1, 'T9'), (1, 'T9')])
        self.assertEqual(sizes, {'T7': 2, 'T9': 2})

    def test_exit_codes_for_missing_and_malformed_input(self):
        self.assertEqual(self.cli()[0], 2)                                            # no m.jsonl
        with open(os.path.join(self.d, 'm.jsonl'), 'w') as f:
            f.write('{"i":0}\n')
        self.assertEqual(self.cli()[0], 4)                                            # a record without its keys
        with open(os.path.join(self.d, 'm.jsonl'), 'w') as f:
            f.write('not json\n')
        self.assertEqual(self.cli()[0], 4)


if __name__ == '__main__':
    unittest.main()
