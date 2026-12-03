# SPDX-License-Identifier: GPL-3.0-only
# Self-test of vtime.py (virtual reactor, virtual poll, feed) and of the pieces of hooks.py that act on the clock and on the G-code
# dispatcher. Runs inside the noble sandbox (it imports Klipper's reactor, gcode and chelper):
#   KN --name s2-p0-w1t -- 'python -m unittest discover -s host/tools/kc_ref -p "test_vtime.py"'
import math
import os
import select
import subprocess
import sys
import tempfile
import textwrap
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
KC_INPUTS = os.environ.get('KC_INPUTS', '/shared/home/hpc/ratos-esp/kc/inputs')
KLIPPY = os.path.join(KC_INPUTS, 'klipper', 'klippy')
sys.path.insert(0, KLIPPY)
import gcode  # noqa: E402
import reactor  # noqa: E402

import vtime  # noqa: E402
import hooks  # noqa: E402

RIN = select.POLLIN | select.POLLHUP


def VR(limit=None, feed=None, cost_ms=0.0, per1000=0.0, rounding='exact'):
    """The bare class with the launcher's attributes set (as G3 stage 6 constructs it, then sets the knobs)."""
    vr = vtime.VirtualReactor(gc_checking=False)
    vr.limit = limit
    vr.feed = feed
    vr.cost_ms = cost_ms
    vr.cost_per_1000_steps_ms = per1000
    vr.feed_rounding = rounding
    return vr


def feed_for(vr, ready_to_feed, chunks, eof_at=None, rounding=None, register=True):
    feed = vtime.Feed(ready_to_feed, chunks, eof_at, rounding)
    feed.ready_t0 = 0.0
    vr.feed = feed
    if register:
        vr._poll.register(feed.rfd, RIN)
    return feed


class VirtualPollCase(unittest.TestCase):
    def tearDown(self):
        feed = getattr(self, 'feed', None)
        if feed is not None:
            feed.close()

    def test_idle_poll_advances_by_ms(self):
        for ms in (9, 13, 18):
            vr = VR()
            vr.now = 0.1
            self.assertEqual(vr._poll.poll(ms), [])
            self.assertEqual(vr.now.hex(), (0.1 + ms / 1000.0).hex(), ms)
        self.assertNotEqual((0.1 + 9 / 1000.0).hex(), (0.1 + 9 * 0.001).hex())  # 9 ms tells the division from the multiplication

    def test_feed_arrival_exact(self):
        vr = VR()
        self.feed = feed = feed_for(vr, 0.0123, [(0.0, b'G1\n')])
        ev = vr._poll.poll(1000)
        self.assertEqual(vr.now.hex(), (0.0123).hex())
        self.assertEqual([fd for fd, _ in ev], [feed.rfd])
        self.assertEqual(os.read(feed.rfd, 99), b'G1\n')

    def test_feed_arrival_is_t0_plus_at(self):
        vr = VR()
        vr.now = 1.0
        self.feed = feed = vtime.Feed(0.5, [(0.25, b'a'), (0.5, b'b')], 0.75)
        feed.ready_t0 = 1.0                                   # t0 = 1.0 + 0.5, chunks at 1.75 and 2.0, EOF at 2.25
        vr.feed = feed
        vr._poll.register(feed.rfd, RIN)
        vr._poll.poll(5000)
        self.assertEqual(vr.now.hex(), (1.5 + 0.25).hex())
        self.assertEqual(os.read(feed.rfd, 99), b'a')
        vr._poll.poll(5000)
        self.assertEqual(vr.now.hex(), (1.5 + 0.5).hex())
        self.assertEqual(os.read(feed.rfd, 99), b'b')
        vr._poll.poll(5000)
        self.assertEqual(vr.now.hex(), (1.5 + 0.75).hex())
        self.assertEqual(os.read(feed.rfd, 99), b'')

    def test_no_arrival_before_ready(self):
        vr = VR()
        self.feed = feed = vtime.Feed(0.0, [(0.0, b'x')], None)
        vr.feed = feed                                        # ready_t0 is still None: the feed is silent
        vr._poll.register(feed.rfd, RIN)
        self.assertEqual(vr._poll.poll(50), [])
        self.assertEqual(vr.now.hex(), (0.0 + 50 / 1000.0).hex())

    def test_feed_rounding_ms(self):
        vr = VR()
        self.feed = feed_for(vr, 0.0123, [(0.0, b'G1\n')], rounding='ms')
        vr._poll.poll(1000)
        self.assertEqual(vr.now, 0.013)

    def test_feed_rounding_ms_from_reactor_attribute(self):
        vr = VR(rounding='ms')
        self.feed = feed_for(vr, 0.0123, [(0.0, b'G1\n')])
        vr._poll.poll(1000)
        self.assertEqual(vr.now, 0.013)

    def test_due_chunk_injected_at_zero_timeout(self):
        vr = VR()
        vr.now = 1.0
        self.feed = feed = feed_for(vr, 0.5, [(0.0, b'G1\n')])      # due at 0.5, the clock is already at 1.0
        ev = vr._poll.poll(0)
        self.assertEqual(vr.now, 1.0)
        self.assertEqual([fd for fd, _ in ev], [feed.rfd])
        self.assertEqual(os.read(feed.rfd, 99), b'G1\n')

    def test_eof_closes_pipe(self):
        vr = VR()
        self.feed = feed = feed_for(vr, 0.0, [(0.0, b'ab')], eof_at=0.5)
        vr._poll.poll(1000)
        self.assertEqual(vr.now, 0.0)
        self.assertEqual(os.read(feed.rfd, 9), b'ab')
        vr._poll.poll(1000)
        self.assertEqual(vr.now, 0.5)
        self.assertEqual(os.read(feed.rfd, 9), b'')

    def test_zero_timeout_never_advances(self):
        vr = VR()
        self.assertEqual(vr._poll.poll(0), [])
        self.assertEqual(vr.now, 0.0)
        self.assertEqual(vr._poll.poll(-5), [])
        self.assertEqual(vr.now, 0.0)

    def test_limit(self):
        vr = VR(limit=1.0)
        self.assertRaises(vtime.LimitReached, vr._poll.poll, 2000)
        vr = VR(limit=1.0)
        vr._poll.poll(1000)                                   # exactly at the limit is allowed
        self.assertEqual(vr.now, 1.0)

    def test_unregistered_feed_not_reported_but_time_advances(self):
        vr = VR()
        self.feed = feed = feed_for(vr, 0.0123, [(0.0, b'G1\n')])
        vr._poll.unregister(feed.rfd)                         # as GCodeIO does at 20 pending commands (gcode.py:442,454)
        self.assertEqual(vr._poll.poll(1000), [])
        self.assertEqual(vr.now.hex(), (0.0123).hex())
        vr._poll.register(feed.rfd, RIN)
        t = vr.now
        ev = vr._poll.poll(1000)
        self.assertEqual(vr.now, t)                           # reported at once, no time passes
        self.assertEqual([fd for fd, _ in ev], [feed.rfd])

    def test_modify_without_in_does_not_report_data(self):
        vr = VR()
        self.feed = feed = feed_for(vr, 0.0, [(0.0, b"x")], eof_at=10.0)
        vr._poll.modify(feed.rfd, select.POLLHUP)
        self.assertEqual(vr._poll.poll(0), [])
        vr._poll.modify(feed.rfd, RIN)
        self.assertEqual([fd for fd, _ in vr._poll.poll(0)], [feed.rfd])

    def test_virtualreactor_shape(self):
        self.assertTrue(issubclass(vtime.VirtualReactor, reactor.PollReactor))
        vr = VR()
        self.assertEqual(vr.now, 0.0)
        self.assertIsNotNone(vr._poll)
        self.assertEqual(vr.monotonic(), 0.0)
        vr.now = 3.5
        self.assertEqual(vr.monotonic(), 3.5)
        bare = vtime.VirtualReactor(gc_checking=False)
        self.assertEqual((bare.limit, bare.feed, bare.cost_ms, bare.cost_per_1000_steps_ms, bare.feed_rounding),
                         (None, None, 0.0, 0.0, 'exact'))

    def test_import_does_not_call_get_ffi(self):
        with tempfile.TemporaryDirectory() as stub:
            with open(os.path.join(stub, 'chelper.py'), 'w') as f:
                f.write(textwrap.dedent('''
                    def get_ffi():
                        raise AssertionError('get_ffi called')
                '''))
            code = textwrap.dedent('''
                import sys, types
                sys.path[:0] = [%r, %r, %r]
                import chelper
                import vtime                      # imports reactor and so the stub chelper, and must not call get_ffi
                import reactor
                assert chelper.__file__.startswith(%r)
                ns = types.SimpleNamespace(get_monotonic=lambda: 0.0)
                chelper.get_ffi = lambda: (None, ns)
                vr = vtime.VirtualReactor(gc_checking=False)
                assert vr.now == 0.0 and vr._poll is not None
                assert issubclass(vtime.VirtualReactor, reactor.PollReactor)
                print('stub ok')
            ''') % (stub, HERE, KLIPPY, stub)
            r = subprocess.run([sys.executable, '-c', code], capture_output=True, text=True)
            self.assertEqual((r.returncode, r.stdout.strip()), (0, 'stub ok'), r.stderr)


class FakeWriter:
    def __init__(self):
        self.events = []

    def event(self, ev, t, **kw):
        self.events.append((ev, t, kw))


class FakePrinter:
    def __init__(self, vr):
        self.vr = vr
        self.handlers = {}

    def get_start_args(self):
        return {}

    def get_reactor(self):
        return self.vr

    def register_event_handler(self, event, cb):
        self.handlers.setdefault(event, []).append(cb)

    def send_event(self, event, *params):
        return []

    def get_state_message(self):
        return 'ready', 'ready'

    config_error = Exception


class DispatchCase(unittest.TestCase):
    """The dispatch-site wrapper of hooks.py on a real GCodeDispatch."""

    def setUp(self):
        self.vr = VR(cost_ms=2.0)
        self.writer = FakeWriter()
        self.h = hooks.Hooks(self.writer)
        self.h.reactor = self.vr
        self.h.install_gcode()
        self.addCleanup(self.h.uninstall)
        self.gd = gcode.GCodeDispatch(FakePrinter(self.vr))
        self.gd.is_printer_ready = True
        self.gd.gcode_handlers = self.gd.ready_gcode_handlers
        self.calls = []

    def handler(self, name):
        def f(gcmd):
            self.calls.append(name)
        return f

    def run_lines(self, lines):
        self.gd._process_commands(lines)

    def test_cost_charge_per_dispatch(self):
        self.gd.register_command('G1', self.handler('G1'))
        self.gd.register_command('FOO', self.handler('FOO'))
        self.run_lines(['G1 X1', 'FOO', ''])                  # two handlers and one blank line (cmd_default)
        self.assertEqual(self.h.gline, 3)
        expect = 0.0
        for _ in range(3):
            expect = expect + 2.0 / 1000.0
        self.assertEqual(self.vr.now.hex(), expect.hex())
        self.assertAlmostEqual(self.vr.now, 0.006, places=12)
        self.assertEqual([e[2]['i'] for e in self.writer.events], [0, 1, 2])
        self.assertEqual({e[0] for e in self.writer.events}, {'GLINE'})

    def test_gline_time_is_after_the_charge(self):
        self.gd.register_command('G1', self.handler('G1'))
        self.run_lines(['G1'])
        self.assertEqual(self.writer.events[0][1].hex(), (2.0 / 1000.0).hex())

    def test_create_gcode_command_inside_a_handler_charges_nothing_more(self):
        def f(gcmd):
            self.gd.create_gcode_command('X', 'X', {})
            self.gd.create_gcode_command('Y', 'Y', {})
        self.gd.register_command('FOO', f)
        self.run_lines(['FOO'])
        self.assertEqual(self.h.gline, 1)
        self.assertEqual(self.vr.now.hex(), (2.0 / 1000.0).hex())

    def test_zero_cost_does_not_move_the_clock(self):
        self.vr.cost_ms = 0.0
        self.gd.register_command('FOO', self.handler('FOO'))
        self.run_lines(['FOO', 'FOO'])
        self.assertEqual((self.vr.now, self.h.gline), (0.0, 2))

    def test_traditional_handler_reregistered_is_not_wrapped_twice(self):
        self.gd.register_command('G1', self.handler('G1'))
        prev = self.gd.register_command('G1', None)           # what gcode_macro's rename_existing takes out
        self.assertTrue(getattr(prev, 'kc_wrapped', False))
        self.gd.register_command('G1.1', prev)
        self.run_lines(['G1.1'])
        self.assertEqual((self.calls, self.h.gline), (['G1'], 1))
        self.assertEqual(self.vr.now.hex(), (2.0 / 1000.0).hex())

    def test_extended_handler_reregistered_is_not_wrapped_twice(self):
        self.gd.register_command('MYCMD', self.handler('MYCMD'))
        prev = self.gd.register_command('MYCMD', None)        # the stored object is the lambda of register_command
        self.assertTrue(getattr(prev, 'kc_wrapped', False))
        self.gd.register_command('MYCMD_OLD', prev)
        self.run_lines(['MYCMD_OLD'])
        self.assertEqual((self.calls, self.h.gline), (['MYCMD'], 1))
        self.assertEqual(self.vr.now.hex(), (2.0 / 1000.0).hex())

    def test_cmd_default_counts_and_comment_lines_count(self):
        self.run_lines(['; just a comment', '', 'M105'])
        self.assertEqual(self.h.gline, 3)

    def test_uninstall_restores_the_dispatcher(self):
        self.h.uninstall()
        self.assertFalse(getattr(gcode.GCodeDispatch.register_command, 'kc_wrapped', False))
        self.assertFalse(getattr(gcode.GCodeDispatch.cmd_default, 'kc_wrapped', False))


class FakeLib:
    def __init__(self, n):
        self.n = n
        self.calls = 0

    def itersolve_generate_steps(self, sk, flush_time):
        self.calls += 1
        return self.n

    def other(self):
        return 'other'

    def free(self, x):
        return 'free'


class StepCostCase(unittest.TestCase):
    def make(self, n, per1000):
        self.vr = VR(per1000=per1000)
        self.h = hooks.Hooks(FakeWriter())
        self.h.reactor = self.vr
        return hooks.HookedLib(self.h, FakeLib(n))

    def test_cost_per_1000_steps_charges_the_clock(self):
        lib = self.make(2500, 2.0)
        self.assertEqual(lib.itersolve_generate_steps('sk', 1.0), 2500)
        self.assertEqual(self.vr.now.hex(), (math.fabs(2500) * (2.0 / 1000.0) / 1000.0).hex())
        self.assertAlmostEqual(self.vr.now, 0.005, places=12)

    def test_negative_count_uses_fabs(self):
        lib = self.make(-1000, 3.0)
        self.assertEqual(lib.itersolve_generate_steps('sk', 1.0), -1000)
        self.assertEqual(self.vr.now.hex(), (1000.0 * (3.0 / 1000.0) / 1000.0).hex())

    def test_default_zero_advances_nothing(self):
        lib = self.make(2500, 0.0)
        lib.itersolve_generate_steps('sk', 1.0)
        self.assertEqual(self.vr.now, 0.0)

    def test_zero_steps_advance_nothing(self):
        lib = self.make(0, 2.0)
        lib.itersolve_generate_steps('sk', 1.0)
        self.assertEqual(self.vr.now, 0.0)

    def test_other_functions_pass_through(self):
        lib = self.make(10, 2.0)
        self.assertEqual(lib.other(), 'other')
        self.assertEqual(lib.free(None), 'free')
        self.assertEqual(self.vr.now, 0.0)


def pairs(**kw):
    return [[k, v] for k, v in kw.items()]


def send_row(n, sq, cq, hexbytes, minc=0, reqc=0, nid=0):
    return {'n': n, 'fn': 'serialqueue_send', 'a': [sq, cq, list(bytes.fromhex(hexbytes)), len(hexbytes) // 2, minc, reqc, nid]}


def cmd(hexbytes, name, **params):
    return {'raw': hexbytes, 'name': name, 'params': params}


def build(cmds, sends, enc, streams, ready=10):
    """build_m_records over the send rows plus the READY event row (tape row number `ready`)."""
    return hooks.build_m_records(cmds, list(sends) + [{'n': ready, 'ev': 'READY'}], enc, streams)


class BuildMCase(unittest.TestCase):
    streams = {'serialqueue:0': 'm', 'serialqueue:1': 'm2'}

    def test_no_ready_row_is_a_harness_error(self):
        with self.assertRaises(hooks.HarnessError) as cm:
            hooks.build_m_records({'m': []}, [], [], {'serialqueue:0': 'm'})
        self.assertIn('READY', str(cm.exception))

    def test_python_send_matched_by_bytes_with_clocks_and_args(self):
        cmds = {'m': [cmd('0a05', 'allocate_oids', count=29), cmd('0b01', 'queue_step', oid=1)], 'm2': []}
        sends = [send_row(3, 'serialqueue:0', 'command_queue:7', '0a05', 5, 6, 7)]
        enc = [('allocate_oids', [['count', 29]], '0a05')]
        out = build(cmds, sends, enc, self.streams, ready=10)
        self.assertEqual(out['m'][0], {'i': 0, 'q': 7, 'phase': 'C', 'py': True, 'name': 'allocate_oids', 'bytes': '0a05',
                                       'args': [['count', 29]], 'min_clock': 5, 'req_clock': 6, 'notify_id': 7})
        self.assertEqual(list(out['m'][0]), ['i', 'q', 'phase', 'py', 'name', 'bytes', 'args', 'min_clock', 'req_clock', 'notify_id'])
        self.assertEqual(out['m'][1], {'i': 1, 'q': None, 'phase': 'R', 'py': False, 'name': 'queue_step', 'bytes': '0b01',
                                       'args': [['oid', 1]], 'min_clock': None, 'req_clock': None, 'notify_id': None})
        self.assertEqual(out['m2'], [])

    def test_streams_are_kept_apart(self):
        cmds = {'m': [cmd('0a05', 'allocate_oids', count=29)], 'm2': [cmd('0a05', 'allocate_oids', count=29)]}
        sends = [send_row(1, 'serialqueue:1', 'command_queue:3', '0a05', 0, 0, 0)]
        enc = [('allocate_oids', [['count', 29]], '0a05')]
        out = build(cmds, sends, enc, self.streams, ready=10)
        self.assertEqual((out['m'][0]['py'], out['m2'][0]['py'], out['m2'][0]['q']), (False, True, 3))

    def test_equal_bytes_take_the_first_unmatched_row(self):
        cmds = {'m': [cmd('0a05', 'x', a=1), cmd('0a05', 'x', a=1)]}
        sends = [send_row(1, 'serialqueue:0', 'command_queue:1', '0a05', 1, 1, 0), send_row(2, 'serialqueue:0', 'command_queue:2', '0a05', 2, 2, 0)]
        enc = [('x', [['a', 1]], '0a05'), ('x', [['a', 1]], '0a05')]
        out = build(cmds, sends, enc, {'serialqueue:0': 'm'}, ready=10)
        self.assertEqual([(r['q'], r['min_clock']) for r in out['m']], [(1, 1), (2, 2)])

    def test_phase_follows_the_ready_row_and_the_last_c_command(self):
        cmds = {'m': [cmd('01', 'a'), cmd('02', 'c_py_false'), cmd('03', 'b'), cmd('04', 'late')]}
        sends = [send_row(1, 'serialqueue:0', 'command_queue:0', '01'), send_row(2, 'serialqueue:0', 'command_queue:0', '03'),
                 send_row(30, 'serialqueue:0', 'command_queue:1', '04')]
        enc = [('a', [], '01'), ('b', [], '03'), ('late', [], '04')]
        out = build(cmds, sends, enc, {'serialqueue:0': 'm'}, ready=20)
        self.assertEqual([r['phase'] for r in out['m']], ['C', 'C', 'C', 'R'])

    def test_python_send_without_file_command_is_a_harness_error(self):
        cmds = {'m': [cmd('0a05', 'allocate_oids', count=29)]}
        sends = [send_row(1, 'serialqueue:0', 'command_queue:0', '0a05'), send_row(2, 'serialqueue:0', 'command_queue:0', 'ff')]
        enc = [('allocate_oids', [['count', 29]], '0a05'), ('zz', [], 'ff')]
        with self.assertRaises(hooks.HarnessError) as cm:
            build(cmds, sends, enc, {'serialqueue:0': 'm'}, ready=10)
        self.assertIn('no command', str(cm.exception))

    def test_python_send_without_encode_capture_is_a_harness_error(self):
        cmds = {'m': [cmd('0a05', 'allocate_oids', count=29)]}
        sends = [send_row(1, 'serialqueue:0', 'command_queue:0', '0a05')]
        with self.assertRaises(hooks.HarnessError) as cm:
            build(cmds, sends, [], {'serialqueue:0': 'm'}, ready=10)
        self.assertIn('encode', str(cm.exception))

    def test_send_on_an_unknown_serialqueue_is_a_harness_error(self):
        sends = [send_row(1, 'serialqueue:9', 'command_queue:0', '0a05')]
        with self.assertRaises(hooks.HarnessError):
            build({'m': []}, sends, [('x', [], '0a05')], {'serialqueue:0': 'm'}, ready=10)

    def test_buffers_and_enumerations_in_args(self):
        enc = [('config_x', [['pin', 'PB5'], ['data', b'\x01\xab'], ['n', 2 ** 40]], '0c')]
        cmds = {'m': [cmd('0c', 'config_x', pin='PB5', data=b'\x01\xab', n=1)]}
        sends = [send_row(1, 'serialqueue:0', 'command_queue:0', '0c')]
        out = build(cmds, sends, enc, {'serialqueue:0': 'm'}, ready=10)
        self.assertEqual(out['m'][0]['args'], [['pin', 'PB5'], ['data', '01ab'], ['n', 2 ** 40]])
        out = build(cmds, [], [], {'serialqueue:0': 'm'}, ready=10)       # decoded from the bytes instead
        self.assertEqual(out['m'][0]['args'], [['pin', 'PB5'], ['data', '01ab'], ['n', 1]])

    def test_encode_hook_keeps_python_ints_and_pairs_names(self):
        import msgproto
        mp = msgproto.MessageParser()
        with open(os.path.join(KC_INPUTS, 'dict', 'skr2.dict'), 'rb') as f:
            mp.process_identify(f.read(), decompress=False)
        h = hooks.Hooks(FakeWriter())
        h.install_encode()
        self.addCleanup(h.uninstall)
        mf = mp.messages_by_name['trsync_start']
        out = mf.encode([7, 7085679999, 12600000, 4])
        out2 = mf.encode_by_name(oid=7, report_clock=7085679999, report_ticks=12600000, expire_reason=4)
        self.assertEqual(out, out2)
        self.assertEqual(h.enc[0], ('trsync_start', [['oid', 7], ['report_clock', 7085679999], ['report_ticks', 12600000], ['expire_reason', 4]],
                                    bytes(bytearray(out)).hex()))
        self.assertEqual(h.enc[1], h.enc[0])


if __name__ == '__main__':
    unittest.main()
