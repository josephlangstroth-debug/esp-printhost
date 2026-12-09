# SPDX-License-Identifier: GPL-3.0-only
# Self-test of tapeproxy.py against Klipper's real chelper library. Runs inside the noble sandbox (it imports Klipper's chelper):
#   KN --name s2-p0-tp -- 'python -m unittest discover -s host/tools/kc_ref -p "test_tapeproxy.py"'
# GuardCase and HeapContentsCase test the layer above the tape proxy, hooks.HookedLib, on the same library: its trapq head-sentinel guard
# (hooks.py TRAPQ_GUARD, contract amendment 85; plan 3 T0.9, where the fm0010 reference was not deterministic).
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

KC_INPUTS = os.environ.get('KC_INPUTS', '/shared/home/hpc/ratos-esp/kc/inputs')
KC_WORK = os.environ.get('KC_WORK', tempfile.gettempdir())
KLIPPY = os.path.join(KC_INPUTS, 'klipper', 'klippy')
sys.path.insert(0, KLIPPY)
import chelper  # noqa: E402

import hooks  # noqa: E402
import tapeproxy  # noqa: E402
from tapeproxy import HandleTable, HarnessError, LibProxy, TapeWriter  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
RAW_GET_FFI = chelper.get_ffi
HEX0 = '0x0.0p+0'
DICT_SHA = 'ab' * 32


class ProxyCase(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.path = os.path.join(self.dir, 'x.tape.jsonl')
        self.writer = TapeWriter(self.path, 'unit', DICT_SHA)
        self.ffi, raw = RAW_GET_FFI()
        self.lib = LibProxy(self.ffi, raw, self.writer, lambda: 0.0)

    def tearDown(self):
        self.writer.close()
        shutil.rmtree(self.dir, ignore_errors=True)

    def lines(self):
        self.writer.flush()
        with open(self.path, 'rb') as f:
            return f.read().decode('ascii').split('\n')[:-1]

    def rows(self):
        return self.lines()[1:]

    def test_funcs_table(self):
        n = tapeproxy.FUNCS
        self.assertEqual((len(n), n[0], n[5], n[32], n[48]), (49, 'serialqueue_alloc', 'serialqueue_send', 'trapq_append', 'trdispatch_stop'))
        self.assertEqual(len(set(n)), 49)
        _, raw = RAW_GET_FFI()
        for name in n:
            self.assertTrue(callable(getattr(raw, name)), name)

    def test_header_exact(self):
        self.assertEqual(self.lines()[0], '{"tape":1,"klipper":"2817b348e23c779b68ae5f27f2b9b9af8cfcf0da","scenario":"unit","python":"3.12.3",'
                         '"dict_sha256":"%s"}' % DICT_SHA)

    def test_alloc_row_exact(self):
        self.lib.trapq_alloc()
        self.assertEqual(self.rows()[0], '{"n":0,"t":"0x0.0p+0","fn":"trapq_alloc","a":[],"r":"trapq:0"}')

    def test_double_args_use_declared_type(self):
        tq = self.lib.trapq_alloc()
        self.lib.trapq_append(tq, 0.25, 0.1, 0.0, 0.1, 1.0, 2.0, 3.0, 1.0, 0.0, 0.0, 0.0, 5.0, 50.0)
        row = json.loads(self.rows()[1])
        self.assertEqual((row['a'][0], row['a'][1], len(row['a'])), ('trapq:0', '0x1.0000000000000p-2', 14))
        self.assertNotIn('r', row)
        self.lib.trapq_set_position(tq, 1, 0, 0, 0)
        self.assertEqual(json.loads(self.rows()[2])['a'][1], '0x1.0000000000000p+0')  # int to double param

    def test_char_arg_is_ord(self):
        self.lib.cartesian_stepper_alloc(b'x')
        self.assertEqual(json.loads(self.rows()[-1])['a'], [120])

    def test_handles_numbered_per_struct(self):
        self.lib.trapq_alloc()
        self.lib.trapq_alloc()
        self.lib.stepcompress_alloc(5)
        self.assertEqual([json.loads(r)['r'] for r in self.rows()], ['trapq:0', 'trapq:1', 'stepcompress:0'])

    def test_free_not_logged(self):
        tq = self.lib.trapq_alloc()
        n = len(self.rows())
        self.lib.trapq_free(tq)
        self.assertEqual(len(self.rows()), n)

    def test_u32_list_arg(self):
        sc = self.lib.stepcompress_alloc(5)
        self.lib.stepcompress_queue_msg(sc, [1, 2, 3], 3)
        self.assertEqual(json.loads(self.rows()[-1])['a'], ['stepcompress:0', [1, 2, 3], 3])

    def test_address_reuse_is_a_harness_error(self):
        t = HandleTable()
        t.new('trapq', 0x10)
        self.assertRaises(HarnessError, t.new, 'trapq', 0x10)

    def test_null_handle_is_json_null(self):
        sk = self.lib.cartesian_stepper_alloc(b'x')
        self.lib.itersolve_set_trapq(sk, self.ffi.NULL)
        self.assertEqual(json.loads(self.rows()[-1])['a'], ['stepper_kinematics:0', None])

    def test_suspended_writes_no_row(self):
        tq = self.lib.trapq_alloc()
        buf = self.ffi.new('struct pull_move[]', 1)
        n = len(self.rows())
        with self.writer.suspended():
            self.lib.trapq_extract_old(tq, buf, 1, 0.0, 1.0)
        self.assertEqual(len(self.rows()), n)

    def test_output_buffer_is_capacity(self):
        tq = self.lib.trapq_alloc()
        buf = self.ffi.new('struct pull_move[]', 4)
        self.assertEqual(self.lib.trapq_extract_old(tq, buf, 4, 0.0, 1.0), 0)
        row = json.loads(self.rows()[-1])
        self.assertEqual((row['fn'], row['a'], row['r']), ('trapq_extract_old', ['trapq:0', {'buf': 4}, 4, HEX0, '0x1.0000000000000p+0'], 0))

    def test_function_outside_funcs_is_logged_by_name(self):
        self.lib.corexy_stepper_alloc(b'+')
        row = json.loads(self.rows()[-1])
        self.assertEqual((row['fn'], row['a'], row['r']), ('corexy_stepper_alloc', [43], 'stepper_kinematics:0'))

    def test_install_replaces_get_ffi_and_wraps_once(self):
        orig = chelper.get_ffi
        try:
            tapeproxy.install(chelper, self.writer, lambda: 0.0)
            ffi, lib = chelper.get_ffi()
            ffi2, lib2 = chelper.get_ffi()
            self.assertIs(lib, lib2)
            self.assertIsInstance(lib, LibProxy)
            lib.trapq_alloc()
            self.assertEqual(len(self.rows()), 1)
        finally:
            chelper.get_ffi = orig


# ---- the trapq head-sentinel guard of hooks.HookedLib ------------------------------------------------------------------------------------
# The walk of kin_extruder.c pa_range_integrate past a trapq's head sentinel reads the head's predecessor as a struct move. Upstream that
# predecessor is the list root inside struct trapq, so the walk reads the heap bytes in front of the trapq allocation (another allocation's
# memory). The hooked library must give every trapq a zeroed guard move there, and a reference must not depend on the heap's contents.
MOVE_NODE = 80                  # offsetof(struct move, node) on LP64; the fields before it are ten doubles
H = float.fromhex
# fm0010's first extruder flush, from its tape (rows 34-142 of screen-fm/fm0010): the extruder's step distance, the PA of the config,
# the flush at 0.05 with an empty trapq, SET_PRESSURE_ADVANCE ADVANCE=0.079 SMOOTH_TIME=0.195 at print time 0.3475 and the first extrude move
STEP_DIST = H('0x1.ced916872b021p-8')
PA_CONFIG = (0.25, H('0x1.999999999999ap-5'), H('0x1.47ae147ae147bp-5'))
PA_SET = (H('0x1.63d70a3d70a3ep-2'), H('0x1.4395810624dd3p-4'), H('0x1.8f5c28f5c28f6p-3'))
FIRST_MOVE = (H('0x1.63d70a3d70a3ep-2'), H('0x1.220e9fe923de1p-4'), H('0x1.a3a623e44e236p-1'), H('0x1.220e9fe923de1p-4'),
              0.0, 0.0, 0.0, 1.0, 1.0, 0.0, 0.0, H('0x1.4d8f70f149580p+5'), H('0x1.26652f3d92cc6p+9'))
# the window [last_flush_time 0.05, 0.07] of the null move [0, 0.3475]: move_time - hst < 0, so pa_range_integrate walks past the head
WALK_FLUSH = 0.07
# fm0010 itself (the moves family's seed 10): its reference takes the walk in every run; once in about 200 runs (T0.9) the bytes it read
# moved the extruder (a NaN there gives exactly that odd reference: MALLOC_PERTURB_=255 reproduces it)
FM_SEED = 10
# glibc MALLOC_PERTURB_=v: freed heap memory is filled with the byte v, fresh memory with v ^ 0xff. Without the guard, 0x55.. (a huge double)
# and 0xff.. (a NaN) move the extruder when they lie in front of the extruder's trapq, 0xaa.. (a tiny negative double) does not; 0xf0.. (a
# huge negative move_t) makes the walk circle the list for ever, so it is left out (RUN_TIMEOUT turns any such hang into a failure)
PERTURB = ('85', '170', '255')
RUN_TIMEOUT = 120


class GuardCase(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.writer = TapeWriter(os.path.join(self.dir, 'g.tape.jsonl'), 'unit', DICT_SHA)
        self.hooks = hooks.Hooks(self.writer)
        self.hooks.install_chelper()
        self.ffi, self.lib = chelper.get_ffi()
        # the tape is not under test here, and its handle table refuses an address that a free hands back to a later alloc: muted, the
        # tape proxy calls the raw library (the HookedLib layer with the guard stays in front of it)
        self.mute = self.writer.suspended()
        self.mute.__enter__()

    def tearDown(self):
        self.mute.__exit__(None, None, None)
        self.hooks.uninstall()
        self.writer.close()
        shutil.rmtree(self.dir, ignore_errors=True)

    def links(self, tq):
        """(root address, head node, tail node, the head node's prev) of a trapq."""
        root = self.ffi.cast('uintptr_t *', tq)
        head, tail = int(root[0]), int(root[1])
        return int(self.ffi.cast('uintptr_t', tq)), head, tail, int(self.ffi.cast('uintptr_t *', head)[1])

    def guard_of(self, tq):
        """The struct move that list_prev_entry(head sentinel) yields, as ten doubles; it must not be the trapq's own list root."""
        root, _, _, pred = self.links(tq)
        self.assertNotEqual(pred, root, 'the head sentinel follows the trapq list root: a walk past it reads the heap bytes in front of '
                            'the trapq allocation')
        return self.ffi.cast('double *', pred - MOVE_NODE)

    def test_every_trapq_gets_a_zero_guard_before_its_head_sentinel(self):
        tqs = [self.lib.trapq_alloc() for _ in range(3)]
        for tq in tqs:
            root, head, tail, pred = self.links(tq)
            g = self.guard_of(tq)
            self.assertEqual(bytes(self.ffi.buffer(self.ffi.cast('char *', g), MOVE_NODE)), bytes(MOVE_NODE))
            node = self.ffi.cast('uintptr_t *', pred)
            self.assertEqual((int(node[0]), int(node[1])), (head, tail))       # the root's own links: the walk goes on to the tail sentinel
            self.assertEqual(int(self.ffi.cast('uintptr_t *', tail)[0]), root)  # the tail and the root are untouched
        for tq in tqs:
            self.lib.trapq_free(tq)

    def test_unlink_gives_the_head_its_root_back_before_trapq_free(self):
        ffi, raw = self.hooks.raw_get_ffi()
        guards = {}
        tq = raw.trapq_alloc()
        root, head, _, pred0 = self.links(tq)
        self.assertEqual(pred0, root)
        hooks.link_trapq_guard(ffi, tq, guards)
        self.assertEqual(list(guards), [root])
        self.assertNotEqual(self.links(tq)[3], root)
        hooks.unlink_trapq_guard(ffi, tq, guards)
        self.assertEqual((self.links(tq)[3], guards), (root, {}))
        raw.trapq_free(tq)

    def test_guarded_trapqs_append_finalize_and_free(self):
        for k in range(50):
            tq = self.lib.trapq_alloc()
            self.lib.trapq_append(tq, 0.5 + k, 0.1, 0.2, 0.1, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 10.0, 100.0)
            self.lib.trapq_finalize_moves(tq, 0.6 + k, 0.0)
            self.lib.trapq_set_position(tq, 2.0 + k, 1.0, 2.0, 3.0)
            self.lib.trapq_free(tq)
        tq = self.lib.trapq_alloc()
        self.guard_of(tq)
        self.lib.trapq_free(tq)

    def first_flush(self, poison):
        """fm0010's first extruder flush up to WALK_FLUSH; returns the extruder's commanded position. With poison the guard holds a move
        (move_t 0.06, start_pos.x -0.5) while the steps are generated, and is zeroed again before the trapq is freed."""
        ffi, lib = self.ffi, self.lib
        tq = lib.trapq_alloc()
        sk = ffi.gc(lib.extruder_stepper_alloc(), lib.extruder_stepper_free)
        sc = ffi.gc(lib.stepcompress_alloc(9), lib.stepcompress_free)
        lib.stepcompress_fill(sc, 4200, 1, 2)
        lib.itersolve_set_stepcompress(sk, sc, STEP_DIST)
        lib.itersolve_set_trapq(sk, tq)
        lib.extruder_set_pressure_advance(sk, *PA_CONFIG)
        lib.itersolve_generate_steps(sk, PA_CONFIG[1])
        lib.extruder_set_pressure_advance(sk, *PA_SET)
        lib.trapq_append(tq, *FIRST_MOVE)
        g = self.guard_of(tq) if poison else None
        if g is not None:
            g[1], g[4] = 0.06, -0.5
        try:
            self.assertEqual(lib.itersolve_generate_steps(sk, WALK_FLUSH), 0)
            return lib.itersolve_get_commanded_pos(sk)
        finally:
            if g is not None:
                g[1] = g[4] = 0.0
            lib.itersolve_set_trapq(sk, ffi.NULL)
            lib.trapq_free(tq)

    def test_the_walk_past_the_head_reads_the_guard(self):
        self.assertEqual(self.first_flush(False).hex(), '0x0.0p+0')               # zeros: no step before the first move's own window
        self.assertLess(self.first_flush(True), -STEP_DIST)                         # the guard's bytes are what moves the extruder there
        self.assertEqual(self.first_flush(False).hex(), '0x0.0p+0')


class HeapContentsCase(unittest.TestCase):
    """End to end: fm0010's reference must not depend on what the heap holds. glibc's MALLOC_PERTURB_ fills fresh and freed heap memory
    with a pattern; a run that reads only memory it owns gives the same M records whatever the pattern."""

    @classmethod
    def setUpClass(cls):
        cls.base = os.path.join(KC_WORK, 'trapq-guard')
        shutil.rmtree(cls.base, ignore_errors=True)
        progs = os.path.join(cls.base, 'progs')
        r = subprocess.run([sys.executable, os.path.join(HERE, 'kc_fuzz_moves.py'), '--seeds', '%d-%d' % (FM_SEED, FM_SEED), '--out', progs],
                           capture_output=True, text=True)
        if r.returncode != 0:
            raise AssertionError('kc_fuzz_moves failed: %s' % r.stderr[-400:])
        cls.scn = os.path.join(progs, 'fm%04d.json' % FM_SEED)
        cls.runs = {}
        for v in ('',) + PERTURB:
            env = dict(os.environ)
            env.pop('MALLOC_PERTURB_', None)
            if v:
                env['MALLOC_PERTURB_'] = v
            out = os.path.join(cls.base, 'p' + (v or 'none'))
            try:
                r = subprocess.run([sys.executable, os.path.join(HERE, 'kc_ref.py'), '--scenario', cls.scn, '--out', out, '--inputs', KC_INPUTS,
                                    '--channels', 'm,t'], capture_output=True, text=True, env=env, timeout=RUN_TIMEOUT)
            except subprocess.TimeoutExpired:
                r = subprocess.CompletedProcess([], None, '', 'kc_ref did not end within %d s' % RUN_TIMEOUT)
            cls.runs[v] = (r, os.path.join(out, 'fm%04d' % FM_SEED))

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.base, ignore_errors=True)

    def records(self, v):
        """The M records of a run as {oid: [(name, bytes)]} in stream order (commands without an oid sorted): the serialqueue thread
        decides how the queues interleave in the file, so only the order inside one oid is fixed."""
        r, d = self.runs[v]
        self.assertEqual(r.returncode, 0, r.stderr[-600:])
        by_oid = {}
        with open(os.path.join(d, 'm.jsonl'), encoding='ascii') as f:
            for line in f:
                rec = json.loads(line)
                oid = dict((k, val) for k, val in rec['args']).get('oid', -1)
                by_oid.setdefault(oid, []).append((rec['name'], rec['bytes']))
        by_oid[-1] = sorted(by_oid.get(-1, []))
        return by_oid

    def test_the_reference_does_not_depend_on_the_heap(self):
        want = self.records('')
        for v in PERTURB:
            got = self.records(v)
            self.assertEqual(sorted(got), sorted(want))
            for oid in sorted(want):
                self.assertEqual(got[oid], want[oid], 'MALLOC_PERTURB_=%s changes the M records of oid %s' % (v, oid))


if __name__ == '__main__':
    unittest.main()
