#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Tests of the G3 Python harness (g3_trace.py, g3_gen.py, run_all.sh py) over Klipper's real reactor.py.
# Runs inside the noble sandbox (greenlet, Klipper 2817b348):
#   host/tools/kc_ref/kc_noble.sh --name s2-p2-g3py --time 10 -- 'python -m unittest discover -s host/tools/kc_g3 -p test_g3.py'
# The Klipper directory is $KC_INPUTS/klipper/klippy. The run_all.sh fixtures build their own temporary copy of it (patched there) and point
# KC_KLIPPY at the copy; nothing in the Klipper tree is touched.
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
KC_TEST = os.path.join(HERE, '..', '..', 'test', 'kc')
TRACES = os.path.join(KC_TEST, 'reactor', 'traces')
G3_TRACE = os.path.join(HERE, 'g3_trace.py')
G3_GEN = os.path.join(HERE, 'g3_gen.py')
RUN_ALL = os.path.join(HERE, 'run_all.sh')
KLIPPY = os.path.join(os.environ.get('KC_INPUTS', ''), 'klipper', 'klippy')

# F4 section 4.4: name -> (first 16 hex digits of the sha256 of the output, line count)
EXPECT = {'t01_order_equal_wake': ('1564231d8e5229a3', 42), 't02_register_during_pass': ('f8c583aeb52b9753', 25), 't03_update_timer_now': ('234a59928f6750b4', 25),
 't04_unregister_in_pass': ('409033d4343441fe', 20), 't05_pause_from_timer_handoff': ('3c4f307d4347da27', 63), 't06_second_pause_keeps_slot': ('8047c7f017c26a0a', 32),
 't07_nested_pause_free_list': ('6c1db38501170d8e', 61), 't08_mutex_three_waiters': ('163c92a2d92d0972', 64), 't09_completion_timeouts': ('dc2a0854354015d5', 48),
 't10_poll_rounding': ('7516935dd9adb82f', 32), 't11_async': ('d0d2403e2b8bb3d9', 61), 't12_end_from_nested_fiber': ('9d7aa978fb70ffd8', 19),
 't13_exception_and_rerun': ('1fb8ecc3dc35547f', 28), 't14_sys_pause_before_run': ('bbbdc58ef28ec163', 14), 't15_yield_interleave': ('3e0f31752e51e028', 53),
 't16_mutex_with_pause_and_callback': ('dcd035e799128cb6', 48), 't17_pause_now_yield': ('3d81f2cf4ee0d21c', 28), 't18_locked_mutex_timer_unlock': ('d63965e18d3f3bfc', 34),
 't19_fd_read_callback_pauses': ('e3ce51a6840d2818', 86), 't20_fd_unregister_during_read': ('37e3df6b70e7778c', 30)}

LAST_LINE = re.compile(r'^g3 python (\d+) traces, (\d+) seeds, (\d+) failures, (\d+) events$')


# two stub reactor classes for --reactor-class: neither overrides _setup_async_callbacks; the second overrides _sys_pause
STUB_PLAIN = '''import reactor


class PlainReactor(reactor.PollReactor):
    def __init__(self, gc_checking=False):
        reactor.PollReactor.__init__(self, gc_checking=gc_checking)
        self.now = 0.
        self.monotonic = self.read_now

    def read_now(self):
        return self.now
'''
STUB_OWN = STUB_PLAIN.replace('PlainReactor', 'OwnPauseReactor') + '''
    def _sys_pause(self, waketime):
        import sys
        sys.stderr.write('own _sys_pause\\n')
        self.now = max(self.now, waketime)
        return self.now
'''


def trace_cmd(trace, klippy=None, fakepipe=None, reactor_class=None):
    cmd = [sys.executable, G3_TRACE, '--klippy', klippy or KLIPPY]
    if fakepipe is not None:
        cmd += ['--fakepipe', str(fakepipe)]
    if reactor_class is not None:
        cmd += ['--reactor-class', reactor_class]
    return cmd + [trace]


def run_trace(trace, **kw):
    r = subprocess.run(trace_cmd(trace, **kw), capture_output=True, timeout=60)
    return r.returncode, r.stdout, r.stderr


def run_all(outdir, nseeds, klippy=None):
    env = dict(os.environ)
    if klippy is not None:
        env['KC_KLIPPY'] = klippy
    r = subprocess.run(['sh', RUN_ALL, 'py', outdir, str(nseeds)], capture_output=True, text=True, env=env, timeout=600)
    lines = r.stdout.splitlines()
    return r.returncode, (lines[-1] if lines else ''), r.stdout


def patched_klippy(tmp, edits):
    """Copy the Klipper klippy directory below tmp and apply (file, old, new) text edits; each old text must occur."""
    dst = os.path.join(tmp, 'klippy')
    shutil.copytree(KLIPPY, dst, ignore=shutil.ignore_patterns('__pycache__', '*.pyc'))
    for name, old, new in edits:
        p = os.path.join(dst, name)
        with open(p) as f:
            text = f.read()
        if old not in text:
            raise AssertionError('patch target not found in %s: %r' % (name, old))
        with open(p, 'w') as f:
            f.write(text.replace(old, new))
    return dst


def tmpdir(test):
    d = tempfile.mkdtemp(prefix='g3test.')
    test.addCleanup(shutil.rmtree, d, True)
    return d


class G3Harness(unittest.TestCase):
    def setUp(self):
        self.assertTrue(os.path.isdir(KLIPPY), 'KC_INPUTS/klipper/klippy not found: %r (run through kc_noble.sh)' % KLIPPY)

    def test_hand_written_traces_match_the_table(self):
        names = sorted(f[:-6] for f in os.listdir(TRACES) if f.endswith('.trace'))
        self.assertEqual(names, sorted(EXPECT))
        for name in names:
            rc, out, err = run_trace(os.path.join(TRACES, name + '.trace'), fakepipe=1)
            self.assertEqual(rc, 0, '%s: %s' % (name, err.decode()[-300:]))
            want_sha, want_lines = EXPECT[name]
            self.assertEqual(len(out.decode().splitlines()), want_lines, name)
            self.assertEqual(hashlib.sha256(out).hexdigest()[:16], want_sha, name)

    def test_t11_fake_pipe_equals_real_pipe(self):
        t11 = os.path.join(TRACES, 't11_async.trace')
        rc0, out0, err0 = run_trace(t11, fakepipe=0)
        rc1, out1, err1 = run_trace(t11, fakepipe=1)
        self.assertEqual((rc0, rc1), (0, 0), (err0 + err1).decode()[-300:])
        self.assertTrue(out0)
        self.assertEqual(out0, out1)

    def test_reactor_class_stub(self):
        # --reactor-class loads a PollReactor subclass from <dir>:<module>:<Class>; its own `now` attribute is the clock. A class without
        # _sys_pause/_setup_async_callbacks gets the harness ones (outputs equal the table); a class that defines _sys_pause keeps it.
        d = tmpdir(self)
        with open(os.path.join(d, 'g3stub_plain.py'), 'w') as f:
            f.write(STUB_PLAIN)
        with open(os.path.join(d, 'g3stub_own.py'), 'w') as f:
            f.write(STUB_OWN)
        for name in ('t01_order_equal_wake', 't05_pause_from_timer_handoff', 't14_sys_pause_before_run'):
            rc, out, err = run_trace(os.path.join(TRACES, name + '.trace'), reactor_class='%s:g3stub_plain:PlainReactor' % d)
            self.assertEqual(rc, 0, '%s: %s' % (name, err.decode()[-300:]))
            self.assertEqual(hashlib.sha256(out).hexdigest()[:16], EXPECT[name][0], name)
            self.assertNotIn(b'own _sys_pause', err, name)
        t14 = os.path.join(TRACES, 't14_sys_pause_before_run.trace')
        rc, out, err = run_trace(t14, reactor_class='%s:g3stub_own:OwnPauseReactor' % d)
        self.assertEqual(rc, 0, err.decode()[-300:])
        self.assertIn(b'own _sys_pause', err)
        self.assertTrue(out)

    def test_generator_is_deterministic(self):
        outs = [subprocess.run([sys.executable, G3_GEN, '7'], capture_output=True, timeout=60) for _ in range(2)]
        self.assertEqual([o.returncode for o in outs], [0, 0])
        self.assertTrue(outs[0].stdout.startswith(b'clock 0.0\n'))
        self.assertEqual(outs[0].stdout, outs[1].stdout)

    def test_run_all_ok_run_layout_and_manifests(self):
        out = os.path.join(tmpdir(self), 'o')
        rc, last, stdout = run_all(out, 3)
        self.assertEqual(rc, 0, stdout[-600:])
        m = LAST_LINE.match(last)
        self.assertTrue(m, last)
        self.assertEqual(m.group(1, 2, 3), ('20', '3', '0'))
        self.assertEqual(sorted(os.listdir(out)), sorted([n + '.out' for n in EXPECT] + ['gen_traces.tar.gz', 'gen.sha256']))
        for name, (sha, nlines) in EXPECT.items():
            with open(os.path.join(out, name + '.out'), 'rb') as f:
                data = f.read()
            self.assertEqual(hashlib.sha256(data).hexdigest()[:16], sha, name)
        with open(os.path.join(out, 'gen.sha256')) as f:
            rows = [ln.split('  ') for ln in f.read().splitlines()]
        self.assertEqual([r[1] for r in rows], ['g1.out', 'g2.out', 'g3.out'])
        events = 0
        for digest, name in rows:
            seed = name[1:-4]
            tr = subprocess.run([sys.executable, G3_GEN, seed], capture_output=True, timeout=60).stdout
            d = tmpdir(self)
            with open(os.path.join(d, 'x.trace'), 'wb') as f:
                f.write(tr)
            rc, o, _ = run_trace(os.path.join(d, 'x.trace'))
            self.assertEqual(rc, 0)
            self.assertEqual(hashlib.sha256(o).hexdigest(), digest, name)
            events += len(o.decode().splitlines())
        self.assertEqual(int(m.group(4)), events)
        tl = subprocess.run(['tar', '-tzf', os.path.join(out, 'gen_traces.tar.gz')], capture_output=True, text=True).stdout.split()
        self.assertEqual(tl, ['g1.trace', 'g2.trace', 'g3.trace'])

    def test_run_all_exits_1_on_a_failure(self):
        out = os.path.join(tmpdir(self), 'missing')
        rc, last, stdout = run_all(out, 2, klippy=os.path.join(tmpdir(self), 'no-such-dir'))
        self.assertEqual(rc, 1, stdout[-600:])
        m = LAST_LINE.match(last)
        self.assertTrue(m, last)
        self.assertGreater(int(m.group(3)), 0)
        # a reactor.py that hands timers a process-dependent eventtime: the rerun is a second process, so the outputs differ
        tmp = tmpdir(self)
        klippy = patched_klippy(tmp, [('reactor.py', 't.callback(eventtime)', 't.callback(eventtime + os.getpid() * 1e-6)')])
        out = os.path.join(tmp, 'nondet')
        rc, last, stdout = run_all(out, 2, klippy=klippy)
        self.assertEqual(rc, 1, stdout[-600:])
        m = LAST_LINE.match(last)
        self.assertTrue(m, last)
        self.assertGreater(int(m.group(3)), 0)
        self.assertIn('NONDETERMINISTIC', stdout)

    def test_run_all_exits_1_on_t11_pipe_mismatch(self):
        # The fake-pipe path of the harness never calls PollReactor._setup_async_callbacks; only the real-pipe path does. Altering what that
        # method registers makes the real-pipe run skip every async callback, so t11 differs between --fakepipe 0 and --fakepipe 1.
        tmp = tmpdir(self)
        klippy = patched_klippy(tmp, [('reactor.py', 'self.register_fd(self._pipe_fds[0], self._got_pipe_signal)\n    # Greenlets',
                                       'self.register_fd(self._pipe_fds[0], lambda eventtime: None)\n    # Greenlets')])
        rc, last, stdout = run_all(os.path.join(tmp, 'o'), 2, klippy=klippy)
        self.assertEqual(rc, 1, stdout[-600:])
        m = LAST_LINE.match(last)
        self.assertTrue(m, last)
        self.assertGreater(int(m.group(3)), 0)
        self.assertIn('FAIL t11 fakepipe != realpipe', stdout)
        self.assertNotIn('NONDETERMINISTIC', stdout)

    def test_seeds_1_to_300(self):
        d = tmpdir(self)
        total = 0
        capped = 0
        outs = {}
        for seed in range(1, 301):
            tr = subprocess.run([sys.executable, G3_GEN, str(seed)], capture_output=True, timeout=60, check=True).stdout
            path = os.path.join(d, 'g%d.trace' % seed)
            with open(path, 'wb') as f:
                f.write(tr)
            r = subprocess.run(trace_cmd(path), capture_output=True, timeout=20)
            self.assertEqual(r.returncode, 0, 'seed %d: %s' % (seed, r.stderr.decode()[-300:]))
            total += len(r.stdout.decode().splitlines())
            capped += b'CAPPED' in r.stdout
            outs['g%d.out' % seed] = r.stdout
        self.assertEqual(total, 105441)
        self.assertGreater(capped, 0)
        h = hashlib.sha256()
        for name in sorted(outs):          # C-locale name order: g1.out g10.out g100.out ...
            h.update(outs[name])
        self.assertTrue(h.hexdigest().startswith('698b98c2fe1812d4'), h.hexdigest())


if __name__ == '__main__':
    unittest.main()
