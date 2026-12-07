# SPDX-License-Identifier: GPL-3.0-only
# Test of the K, S and E channels, the GLINE-bound S records and roundtrip.py (contract 4.2, Task P0.8). Runs inside the noble sandbox (the cwd is
# the copy root, $KC_WORK and $KC_INPUTS are set):
#   KN --name s2-p0-ch -- 'python -m unittest discover -s host/tools/kc_ref -p "test_channels.py"'
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

KC_INPUTS = os.environ.get('KC_INPUTS', '/shared/home/hpc/ratos-esp/kc/inputs')
KC_WORK = os.environ.get('KC_WORK', tempfile.gettempdir())
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(KC_INPUTS, 'klipper', 'klippy'))
sys.path.insert(0, HERE)
import msgproto  # noqa: E402
import deframe  # noqa: E402
import hooks  # noqa: E402
import roundtrip  # noqa: E402
sys.path.insert(0, os.path.join(HERE, '..', 'kc_cmp'))
import kc_chan  # noqa: E402

KC_REF = os.path.join('host', 'tools', 'kc_ref', 'kc_ref.py')
ROUNDTRIP = os.path.join('host', 'tools', 'kc_ref', 'roundtrip.py')
M01 = 'host/test/kc/scenarios/m/m01.json'
W1 = 'host/test/kc/scenarios/w/w1.json'
BARE_CFG = 'host/test/kc/configs/bare1.kcfg'
SKR2 = os.path.join(KC_INPUTS, 'dict', 'skr2.dict')
LINUX = os.path.join(KC_INPUTS, 'dict', 'linux.dict')
ALL_SIX = 'm,m2,k,s,e,t'
E_KINDS = {'load_object', 'timer', 'event_handler', 'send_event', 'gcode_cmd', 'shutdown', 'load_hit', 'add_object', 'invoke', 'config_end'}
NOT_REPLAYABLE = ('stepcompress_extract_old', 'trapq_extract_old', 'serialqueue_get_stats')
PREAMBLE = 'G90\nSET_KINEMATIC_POSITION X=0 Y=0 Z=0\n'


def run_ref(scenario, out, *extra):
    return subprocess.run([sys.executable, KC_REF, '--scenario', scenario, '--out', out] + list(extra), capture_output=True, text=True)


def read_bytes(path):
    with open(path, 'rb') as f:
        return f.read()


def jsonl(path):
    return [json.loads(line) for line in read_bytes(path).decode('ascii').split('\n') if line]


def make_scenario(name, extra_cfg, gcode, channels=('m', 'k', 's', 'e', 't')):
    """A scenario of the bare config plus extra config text, written below $KC_WORK; returns the scenario file."""
    d = os.path.join(KC_WORK, 'out', 'chscn', name)
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    with open(BARE_CFG, encoding='ascii') as f:
        cfg = f.read()
    cfg_path = os.path.join(d, 'cfg.kcfg')
    with open(cfg_path, 'w', encoding='ascii') as f:
        f.write(cfg + '\n' + extra_cfg)
    scn = {'id': name, 'title': name, 'config': {'kind': 'file', 'path': cfg_path}, 'dict': 'skr2', 'ready_to_feed': 5.0,
           'chunks': [{'at': 0.0, 'gcode': gcode}], 'eof_at': 0.0, 'cost': {'per_command_ms': 0.0, 'per_1000_steps_ms': 0.0},
           'channels': list(channels), 'expect': {'end': 'eof_restart'}}
    path = os.path.join(d, name + '.json')
    with open(path, 'w', encoding='ascii') as f:
        json.dump(scn, f)
    return path


def canon_m(path):
    recs, _ = kc_chan.normalise_records(jsonl(path))
    return [{k: v for k, v in r.items() if k not in ('i', 'fo')} for r in recs]


def gline_is(d):
    return [r['i'] for r in jsonl(os.path.join(d, 't.tape.jsonl'))[1:] if r.get('ev') == 'GLINE']


class Channels(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.base = os.path.join(KC_WORK, 'out', 'ch')
        shutil.rmtree(cls.base, ignore_errors=True)
        cls.runs = {}
        for name, extra in (('full', ()), ('full2', ()), ('mt', ('--channels', 'm,t'))):
            out = os.path.join(cls.base, name)
            cls.runs[name] = (run_ref(M01, out, *extra), os.path.join(out, 'm01'))
        cls.d = cls.runs['full'][1]
        for name, (r, d) in cls.runs.items():
            assert r.returncode == 0, '%s: %s' % (name, r.stderr[-2000:])
        cls.k = jsonl(os.path.join(cls.d, 'k.jsonl'))
        cls.s = jsonl(os.path.join(cls.d, 's.jsonl'))
        cls.e = jsonl(os.path.join(cls.d, 'e.jsonl'))

    def test_k_channel(self):
        k = self.k
        self.assertTrue(k)
        self.assertTrue(all(set(r) == {'i', 'g', 'text'} for r in k))
        self.assertEqual([r['i'] for r in k], list(range(len(k))))
        n_lines = len(gline_is(self.d))
        self.assertTrue(all(isinstance(r['g'], int) and -1 <= r['g'] < n_lines for r in k))
        self.assertTrue(all(isinstance(r['text'], str) for r in k))
        self.assertEqual(k[0], {'i': 0, 'g': -1, 'text': '// Klipper state: Ready'})        # produced before the first G-code line
        self.assertEqual([r['g'] for r in k], sorted(r['g'] for r in k))                    # the counter never goes back
        self.assertEqual([r for r in k if r['text'].startswith('!!')], [])

    def test_s_channel_after_each_command(self):
        s = self.s
        s_is = [r['i'] for r in s]
        gl = gline_is(self.d)
        self.assertEqual(sorted(s_is), sorted(gl))
        self.assertEqual(len(set(s_is)), len(s_is))
        self.assertEqual(sorted(gl), list(range(len(gl))))
        self.assertEqual(list(s[0]), ['i', 'cmd', 'status', 'pt', 'cpos', 'cfg'])
        self.assertEqual(set(s[0]), {'i', 'cmd', 'status', 'pt', 'cpos', 'cfg'})
        self.assertEqual(len(s[0]['cpos']), 4)
        self.assertEqual([r['cmd'] for r in s], ['G90', 'SET_KINEMATIC_POSITION', 'G1', ''])          # the empty last line of the file goes to cmd_default and counts
        for r in s:
            self.assertEqual(len(r['cfg']), 64)
            self.assertEqual(set(r['pt']), {'f'})
            self.assertEqual(len(r['cpos']), 4)
            self.assertIn('toolhead', r['status'])
            self.assertIn('gcode_move', r['status'])
            self.assertNotIn('configfile', r['status'])                # configfile and fastconfig are the cfg hash only
        self.assertEqual(len({r['cfg'] for r in s}), 1)                # nothing here saves or changes the configuration
        self.assertEqual(s[2]['cpos'][0], {'f': float(50).hex()})      # G1 X50 moved the commanded position
        self.assertEqual(s[0]['cpos'][0], {'f': float(0).hex()})

    def test_float_encoding(self):
        def walk(v, where, count):
            if isinstance(v, float):
                self.fail('a bare float at %s' % where)
            if isinstance(v, dict):
                if set(v) == {'f'}:
                    self.assertIsInstance(v['f'], str, where)
                    float.fromhex(v['f'])                        # parses
                    self.assertEqual(float(float.fromhex(v['f'])).hex(), v['f'], where)       # the canonical text
                    count[0] += 1
                else:
                    for k, e in v.items():
                        walk(e, where + '.' + k, count)
            elif isinstance(v, list):
                for k, e in enumerate(v):
                    walk(e, '%s[%d]' % (where, k), count)
        count = [0]
        for r in self.s:
            walk(r['status'], 'status', count)
            walk(r['pt'], 'pt', count)
            walk(r['cpos'], 'cpos', count)
        self.assertGreater(count[0], 20)

    def test_encode_status_value_types(self):
        enc = hooks.encode_status
        self.assertEqual(enc({'a': 1.5, 'b': [1, True, None, 'x', (2.0,)], 'c': {'d': -0.0}}),
                         {'a': {'f': '0x1.8000000000000p+0'}, 'b': [1, True, None, 'x', [{'f': '0x1.0000000000000p+1'}]],
                          'c': {'d': {'f': '-0x0.0p+0'}}})
        import collections
        self.assertEqual(enc(collections.namedtuple('P', 'x y')(1, 2.0)), [1, {'f': '0x1.0000000000000p+1'}])
        self.assertEqual(enc(float('inf')), {'f': 'inf'})
        for bad in ({1, 2}, b'x', object(), {1: 2}, [1, [2, {3}]]):
            with self.assertRaises(hooks.HarnessError) as cm:
                enc(bad, 'obj')
            self.assertIn('unsupported status value type', str(cm.exception))
        with self.assertRaises(hooks.HarnessError) as cm:
            enc({'a': [0, {'b': {3}}]}, 'obj')
        self.assertIn('unsupported status value type set at obj.a[1].b', str(cm.exception))

    def test_unsupported_status_value_exits_3(self):
        wrapper = os.path.join(KC_WORK, 'out', 'wrap_unsupported.py')
        with open(wrapper, 'w') as f:
            f.write('import os, sys\n'
                    'sys.path.insert(0, os.path.join(os.environ["KC_INPUTS"], "klipper", "klippy"))\n'
                    'sys.path.insert(0, %r)\n'
                    'import gcode\n'
                    'gcode.GCodeDispatch.get_status = lambda self, eventtime: {"bad": {1, 2}}\n'
                    'import kc_ref\n'
                    'sys.exit(kc_ref.main(sys.argv[1:]))\n' % HERE)
        out = os.path.join(KC_WORK, 'out', 'ch-unsupported')
        shutil.rmtree(out, ignore_errors=True)
        env = dict(os.environ, KC_INPUTS=KC_INPUTS)
        r = subprocess.run([sys.executable, wrapper, '--scenario', M01, '--out', out], capture_output=True, text=True, env=env)
        self.assertEqual(r.returncode, 3, r.stderr[-2000:])
        self.assertIn('unsupported status value type set at gcode.bad', r.stderr)
        d = os.path.join(out, 'm01')
        for f in ('k.jsonl', 's.jsonl', 'e.jsonl', 'settings.jsonl', 'objects.jsonl', 'm.jsonl', 'k.jsonl.tmp', 's.jsonl.tmp', 'e.jsonl.tmp', 'settings.jsonl.tmp',
                  'objects.jsonl.tmp'):
            self.assertFalse(os.path.exists(os.path.join(d, f)), f)          # a failed run leaves no channel file

    def test_e_channel_kinds(self):
        e = self.e
        self.assertTrue(e)
        self.assertEqual([r['i'] for r in e], list(range(len(e))))
        self.assertLessEqual({r['ev'] for r in e}, E_KINDS)
        first_load = next(k for k, r in enumerate(e) if r['ev'] == 'load_object')
        # Printer and GCodeDispatch build first; the early objects are added through add_object, and a load_hit is a call for a section that
        # is already there
        self.assertLessEqual({r['ev'] for r in e[:first_load]}, {'timer', 'event_handler', 'gcode_cmd', 'add_object', 'load_hit'})
        self.assertEqual((e[first_load]['name'], e[first_load]['by']), ('error_mcu', 'MCU.__init__'))
        shapes = {'load_object': ['i', 'ev', 'name', 'module', 'by'], 'timer': ['i', 'ev', 'op', 'owner', 'wake'],
                  'event_handler': ['i', 'ev', 'event', 'owner'], 'send_event': ['i', 'ev', 'event', 'handlers'],
                  'gcode_cmd': ['i', 'ev', 'op', 'cmd', 'owner'], 'shutdown': ['i', 'ev', 'msg'],
                  'load_hit': ['i', 'ev', 'name', 'by'], 'add_object': ['i', 'ev', 'name', 'by'], 'invoke': ['i', 'ev', 'event', 'owner'],
                  'config_end': ['i', 'ev', 'k']}
        for r in e:
            self.assertEqual(list(r), shapes[r['ev']], r)
        self.assertNotIn(b'kc_harness', read_bytes(os.path.join(self.d, 'e.jsonl')))
        loads = [r['name'] for r in e if r['ev'] == 'load_object']
        self.assertEqual(len(loads), len(set(loads)))                         # only the first load of a section
        self.assertIn('gcode_move', loads)
        self.assertIn('thermistor EPCOS 100K B57560G104F', loads)
        self.assertTrue(all(r['module'] == r['name'].split()[0] for r in e if r['ev'] == 'load_object'))
        regs = [r for r in e if r['ev'] == 'gcode_cmd' and r['op'] == 'register']
        self.assertIn(('G1', 'GCodeMove.cmd_G1'), [(r['cmd'], r['owner']) for r in regs])
        self.assertIn(('M110', 'GCodeDispatch.cmd_M110'), [(r['cmd'], r['owner']) for r in regs])
        self.assertTrue(any(r['ev'] == 'timer' and r['op'] == 'register' for r in e))
        self.assertTrue(any(r['ev'] == 'send_event' and r['event'] == 'klippy:disconnect' and 'MCU._disconnect' in r['handlers'] for r in e))
        for r in e:
            if r['ev'] == 'timer':
                self.assertIn(r['op'], ('register', 'unregister', 'update'))
                self.assertEqual(set(r['wake']), {'f'})

    def test_channels_do_not_change_m_or_t(self):
        full, full2, mt = (self.runs[n][1] for n in ('full', 'full2', 'mt'))
        self.assertEqual(sorted(os.listdir(mt)), ['m.jsonl', 'meta.json', 'raw.serial', 't.tape.jsonl'])
        self.assertEqual(sorted(os.listdir(full)), ['e.jsonl', 'k.jsonl', 'm.jsonl', 'meta.json', 'objects.jsonl', 'raw.serial', 's.jsonl', 'settings.jsonl',
                                                    't.tape.jsonl'])
        for f in ('t.tape.jsonl',):
            self.assertEqual(read_bytes(os.path.join(full, f)), read_bytes(os.path.join(mt, f)), f)
            self.assertEqual(read_bytes(os.path.join(full, f)), read_bytes(os.path.join(full2, f)), f)
        # m.jsonl: the position of a record of one queue among those of another is thread timing and differs between any two runs (P0.3), so
        # the files are compared as kc_cmp does, class by class in arrival order; the C classes and S are the same record for record
        for other in (mt, full2):
            self.assertEqual(canon_m(os.path.join(full, 'm.jsonl')), canon_m(os.path.join(other, 'm.jsonl')))
        for f in ('k.jsonl', 's.jsonl', 'e.jsonl', 'settings.jsonl', 'objects.jsonl'):      # and the channels repeat byte for byte
            self.assertEqual(read_bytes(os.path.join(full, f)), read_bytes(os.path.join(full2, f)), f)

    def test_tape_has_no_nonreplayable_rows(self):
        full, mt = self.runs['full'][1], self.runs['mt'][1]
        for d in (full, mt):
            fns = {r.get('fn') for r in jsonl(os.path.join(d, 't.tape.jsonl'))[1:]}
            self.assertEqual(fns & set(NOT_REPLAYABLE), set())
        self.assertEqual(read_bytes(os.path.join(full, 't.tape.jsonl')), read_bytes(os.path.join(mt, 't.tape.jsonl')))

    def test_vlq_matches_msgproto(self):
        for v in (0, 95, 96, -33, 2 ** 27, 2 ** 31, 2 ** 32 + 5, -2 ** 31, 0xc000000, 0xbffffff, -0x4000000, -0x4000001, 2 ** 40 + 12345):
            out = []
            msgproto.PT_uint32().encode(out, v)
            self.assertEqual(roundtrip.vlq(v), bytes(out), v)

    def roundtrip(self, d, *args):
        return subprocess.run([sys.executable, ROUNDTRIP, '--ref', d, '--dict', SKR2] + list(args), capture_output=True, text=True)

    def test_roundtrip_w1_style(self):
        r = self.roundtrip(self.d)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertRegex(r.stdout, r'^roundtrip m01: \d+ python messages, MessageFormat\.encode ok, PyVlq ok \[ok\]\n$')

    def test_roundtrip_detects_corruption(self):
        d = os.path.join(KC_WORK, 'out', 'ch-corrupt')
        shutil.rmtree(d, ignore_errors=True)
        os.makedirs(d)
        lines = read_bytes(os.path.join(self.d, 'm.jsonl')).decode('ascii').split('\n')
        for k, line in enumerate(lines):
            if line and json.loads(line)['py']:
                rec = json.loads(line)
                b = rec['bytes']
                rec['bytes'] = b[:-1] + ('0' if b[-1] != '0' else '1')           # one hex digit
                lines[k] = json.dumps(rec, separators=(',', ':'))
                break
        else:
            self.fail('no python record')
        with open(os.path.join(d, 'm.jsonl'), 'w') as f:
            f.write('\n'.join(lines))
        r = self.roundtrip(d)
        self.assertEqual(r.returncode, 1, r.stdout)
        self.assertIn('[FAIL: ', r.stdout)
        self.assertIn('MessageFormat.encode FAIL, PyVlq FAIL', r.stdout)

    def test_roundtrip_enumerated_pin_argument(self):
        mp = msgproto.MessageParser()
        mp.process_identify(read_bytes(SKR2), decompress=False)

        def enc(name, **kw):
            return bytes(bytearray(mp.messages_by_name[name].encode_by_name(**kw))).hex()

        recs = [('config_stepper', [['oid', 1], ['step_pin', 'PB12'], ['dir_pin', 'PB11'], ['invert_step', 0], ['step_pulse_ticks', 2]]),
                ('config_digital_out', [['oid', 3], ['pin', 'PE2'], ['value', 1], ['default_value', 0], ['max_duration', 4294967295]]),
                ('spi_send', [['oid', 2], ['data', '0a0b0c']]),
                ('i2c_read', [['oid', 1], ['reg', 'ff'], ['read_len', 70000]]),
                ('config_spi_shutdown', [['oid', 4], ['spi_oid', 2], ['shutdown_msg', '']])]

        def write(d, records):
            shutil.rmtree(d, ignore_errors=True)
            os.makedirs(d)
            out = []
            for i, (name, args) in enumerate(records):
                kw = {k: (bytes.fromhex(v) if k in ('data', 'reg', 'shutdown_msg') else v) for k, v in args}
                out.append(deframe.m_record(i, 0, 'C', True, name, enc(name, **kw), args, 0, 0, 0))
            deframe.write_jsonl(os.path.join(d, 'm.jsonl'), out)
        d = os.path.join(KC_WORK, 'out', 'ch-enum')
        write(d, recs)
        r = self.roundtrip(d)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(r.stdout, 'roundtrip ch-enum: 5 python messages, MessageFormat.encode ok, PyVlq ok [ok]\n')
        # a different pin key with the same bytes is a mismatch (the key is what Klipper maps through the enumeration)
        recs[0] = ('config_stepper', [['oid', 1], ['step_pin', 'PB13'], ['dir_pin', 'PB11'], ['invert_step', 0], ['step_pulse_ticks', 2]])
        d2 = os.path.join(KC_WORK, 'out', 'ch-enum2')
        write(d2, recs[:1])
        with open(os.path.join(d2, 'm.jsonl'), 'wb') as f:
            rec = deframe.m_record(0, 0, 'C', True, 'config_stepper', enc('config_stepper', oid=1, step_pin='PB12', dir_pin='PB11', invert_step=0,
                                                                         step_pulse_ticks=2), recs[0][1], 0, 0, 0)
            f.write((json.dumps(rec, separators=(',', ':')) + '\n').encode('ascii'))
        r = self.roundtrip(d2)
        self.assertEqual(r.returncode, 1, r.stdout)
        self.assertIn('[FAIL: config_stepper ', r.stdout)

    def test_roundtrip_unsupported_type_and_bad_input(self):
        d = os.path.join(KC_WORK, 'out', 'ch-nodict')
        shutil.rmtree(d, ignore_errors=True)
        os.makedirs(d)
        r = self.roundtrip(d)                                  # no m.jsonl
        self.assertEqual(r.returncode, 2)
        r = subprocess.run([sys.executable, ROUNDTRIP, '--ref', d], capture_output=True, text=True)
        self.assertEqual(r.returncode, 2)


class WithMacros(unittest.TestCase):
    def read(self, name, extra_cfg, gcode):
        out = os.path.join(KC_WORK, 'out', 'ch-' + name)
        shutil.rmtree(out, ignore_errors=True)
        r = run_ref(make_scenario(name, extra_cfg, gcode), out)
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        d = os.path.join(out, name)
        return d, jsonl(os.path.join(d, 's.jsonl')), jsonl(os.path.join(d, 'e.jsonl'))

    def test_rename_existing_counts_once(self):
        cfg = ('[display_status]\n\n[gcode_macro M117]\nrename_existing: M117.1\ngcode:\n    M117.1 {rawparams}\n')
        d, s, e = self.read('rename', cfg, PREAMBLE + 'M117 hi\nM117 there\n')
        gl = gline_is(d)
        # the macro handler M117 and the renamed display_status handler M117.1 it runs: two invocations per M117 line, four in all
        by_i = {r['i']: r for r in s}
        self.assertEqual(len(by_i), len(s))                                  # no duplicated i
        self.assertEqual(gl, list(range(len(gl))))                           # i consecutive without gaps
        self.assertEqual(sorted(by_i), gl)                                   # one S record per GLINE
        lines = [by_i[i]['cmd'] for i in gl if by_i[i]['cmd']]               # in counter order; the empty command lines are blank lines
        self.assertEqual(lines, ['G90', 'SET_KINEMATIC_POSITION', 'M117', 'M117.1', 'M117', 'M117.1'])
        self.assertEqual([r['cmd'] for r in s if r['cmd'] == 'M117.1'], ['M117.1', 'M117.1'])
        self.assertEqual([r['status']['display_status']['message'] for r in sorted(s, key=lambda r: r['i']) if r['cmd'] == 'M117.1'],
                         ['hi', 'there'])
        # the E channel shows both registrations and the unregistration that renamed the command
        gc = [(r['op'], r['cmd'], r['owner']) for r in e if r['ev'] == 'gcode_cmd' and r['cmd'] in ('M117', 'M117.1')]
        self.assertEqual(gc, [('register', 'M117', 'DisplayStatus.cmd_M117'), ('unregister', 'M117', 'DisplayStatus.cmd_M117'),
                              ('register', 'M117.1', 'DisplayStatus.cmd_M117'), ('register', 'M117', 'GCodeMacro.cmd')])

    def test_default_handoff_counts_one_line_once(self):
        # 'M117 1 hi' parses as the command "M117 1": no handler has that name, so cmd_default runs and calls the M117 handler itself.
        # One source line is one GLINE and one S record (cmd_default owns them; the handler it calls is not counted again).
        text = PREAMBLE + 'M117 1 hi\nM117 hello\n; just a comment\n\n'
        d, s, e = self.read('handoff', '[display_status]\n', text)
        gl = gline_is(d)
        lines = text.split('\n')
        self.assertEqual(len(gl), len(lines))                                # 7 source lines, 7 GLINE rows
        self.assertEqual(gl, list(range(len(lines))))
        self.assertEqual(sorted(r['i'] for r in s), list(range(len(lines))))
        self.assertEqual([r['cmd'] for r in s], ['G90', 'SET_KINEMATIC_POSITION', 'M117', 'M117', '', '', ''])
        self.assertEqual(s[2]['status']['display_status']['message'], '1 hi')       # the handler did run, inside the one counted line
        self.assertEqual(s[3]['status']['display_status']['message'], 'hello')


class Rerun(unittest.TestCase):
    def test_rerun_clears_stale_channels(self):
        out = os.path.join(KC_WORK, 'out', 'rs')
        shutil.rmtree(out, ignore_errors=True)
        r = run_ref(W1, out, '--channels', ALL_SIX)
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        d = os.path.join(out, 'w1')
        self.assertEqual(sorted(f for f in os.listdir(d) if f.endswith('.jsonl')),
                         ['e.jsonl', 'k.jsonl', 'm.jsonl', 'm2.jsonl', 'objects.jsonl', 's.jsonl', 'settings.jsonl', 't.tape.jsonl'])
        tape = jsonl(os.path.join(d, 't.tape.jsonl'))[1:]
        self.assertEqual({r.get('fn') for r in tape} & set(NOT_REPLAYABLE), set())          # motion_report.get_status ran with the tape muted
        self.assertEqual(sum(1 for r in tape if r.get('ev') == 'GLINE'), 2452)
        self.assertEqual(len(jsonl(os.path.join(d, 's.jsonl'))), 2452)
        r = run_ref(W1, out, '--channels', 'm,t')
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        files = sorted(os.listdir(d))
        for gone in ('k.jsonl', 's.jsonl', 'e.jsonl', 'settings.jsonl', 'objects.jsonl', 'm2.jsonl'):
            self.assertNotIn(gone, files)
        self.assertIn('m.jsonl', files)
        self.assertIn('t.tape.jsonl', files)
        self.assertEqual([f for f in files if f.endswith('.tmp')], [])


if __name__ == '__main__':
    unittest.main()
