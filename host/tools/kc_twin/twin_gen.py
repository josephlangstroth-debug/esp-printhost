# SPDX-License-Identifier: GPL-3.0-only
# Random twin generator (contract 4.1, 4.2, 4.8; task P1.17). Drives Klipper's own c_helper.so (chelper.get_ffi) with random trapq cases
# through a real file-mode serialqueue and writes, per (kin, flips, seed):
#   <kin>-<flips>-<seed>.tape.jsonl   every call through the real ffi_lib as tape T, one CASE row per case (kc_replay replays it)
#   <kin>-<flips>-<seed>.ref.m.jsonl  raw M records of the S class, read from the real serialqueue's output file ("case" set)
#   <kin>-<flips>-<seed>.ref.digest   one digest line per case (4.8; D_full and D_batch are n/a: a real Klipper run has no batch boundaries)
# Runs in the noble sandbox (kc_noble.sh) only: it needs cffi, Klipper's klippy directory and a glibc/CPython that match the reference.
#
#   twin_gen.py --kin cartesian|extruder|extruder_pa --flips on|off --cases N --seed S --out DIR
#   twin_gen.py --self-test            asserts determinism, the tape shape and the drift check of the proxy and the hex-float writer
#   twin_gen.py --write-golden FILE    logs the fixed three-case call sequence of the self-test (the committed golden/proxy3.tape.jsonl)
# Exit 0 ok; 1 a case failed (drain timeout, errorf, truncated reference, self-test failure); 2 usage.
#
# The tape proxy, the block splitter and the hex-float writer below are deliberate copies of P0's (tracks share no files, contract rule 2);
# the drift check is --self-test (a) and (b), which compare them with fixed expectations and the committed golden.
import argparse
import hashlib
import json
import logging
import math
import os
import platform
import random
import re
import sys
import tempfile
import time

KLIPPER_COMMIT = '2817b348e23c779b68ae5f27f2b9b9af8cfcf0da'
HERE = os.path.dirname(os.path.abspath(__file__))
DICT_H = os.path.join(HERE, '..', '..', 'test', 'kc', 'golden', 'skr2_dict.h')
GOLDEN = os.path.join(HERE, 'golden', 'proxy3.tape.jsonl')
KLIPPER = os.environ.get('KC_KLIPPER', '/shared/home/hpc/ratos-esp/s2u/klipper/klippy')

KINS = ('cartesian', 'extruder', 'extruder_pa')
FLIPS = ('on', 'off')
STEP_DISTS = (0.0125, 0.005, 0.0025, 0.01, 0.03125)
MAX_ERRORS = (4200, 840, 168)
MCU_FREQ = 168000000.0      # steppersync_set_time frequency of the SKR2 (W1 tape)
OID = 8                     # stepcompress oid (the first stepper of W1)
MOVE_NUM = 490              # steppersync_alloc move_num of W1
FIXED_FD = 200              # the serialqueue file is dup'ed to this fd when it is free, so that the fd argument of the tape is stable
DRAIN_STEP = 0.01           # seconds between get_stats polls
DRAIN_MAX = 5.0             # seconds before "drain timeout"
FREE_MARGIN = 0.05          # trapq_finalize_moves free_time = flush_time - this (more than the extruder smoothing window, 0.02 s at most)
FINAL_PAST = 0.5            # the final flush is this far past the end of the last move

# canonical function table of contract 4.1 (position = KCP1 opcode)
FUNCS = (
    'serialqueue_alloc', 'serialqueue_exit', 'serialqueue_free', 'serialqueue_alloc_commandqueue',
    'serialqueue_free_commandqueue', 'serialqueue_send', 'serialqueue_set_clock_est', 'serialqueue_get_stats',
    'steppersync_alloc', 'steppersync_free', 'steppersync_set_time', 'steppersync_flush',
    'stepcompress_alloc', 'stepcompress_fill', 'stepcompress_set_invert_sdir', 'stepcompress_free',
    'stepcompress_reset', 'stepcompress_set_last_position', 'stepcompress_find_past_position',
    'stepcompress_queue_msg', 'stepcompress_queue_mq_msg', 'stepcompress_extract_old',
    'itersolve_generate_steps', 'itersolve_check_active', 'itersolve_is_active_axis', 'itersolve_set_trapq',
    'itersolve_set_stepcompress', 'itersolve_calc_position_from_coord', 'itersolve_set_position',
    'itersolve_get_commanded_pos',
    'trapq_alloc', 'trapq_free', 'trapq_append', 'trapq_finalize_moves', 'trapq_set_position', 'trapq_extract_old',
    'cartesian_stepper_alloc', 'extruder_stepper_alloc', 'extruder_stepper_free', 'extruder_set_pressure_advance',
    'input_shaper_alloc', 'input_shaper_set_sk', 'input_shaper_set_shaper_params',
    'input_shaper_get_step_generation_window',
    'trdispatch_alloc', 'trdispatch_mcu_alloc', 'trdispatch_mcu_setup', 'trdispatch_start', 'trdispatch_stop',
)
S_NAMES = ('queue_step', 'set_next_step_dir', 'reset_step_clock')


class TwinError(Exception):
    pass


# ------------------------------------------------------------------ hex floats, JSON lines, the dictionary

def hexfloat(x):
    """Canonical text of a double on the tape and in M records (CPython float.hex(): 0x1.8000000000000p+1, -0x0.0p+0, inf, nan)."""
    return float(x).hex()


def dumps(obj):
    return json.dumps(obj, separators=(',', ':'), ensure_ascii=True)


def read_dict():
    """(bytes of the SKR2 dictionary JSON, their sha256, kSkr2DictSha256Hex) from the generated header skr2_dict.h."""
    with open(DICT_H, 'rb') as f:
        text = f.read()
    a = text.index(b'R"KCD(') + len(b'R"KCD(')
    blob = text[a:text.index(b')KCD"', a)]
    const = re.search(rb'kSkr2DictSha256Hex\[\] = "([0-9a-f]{64})"', text).group(1).decode()
    digest = hashlib.sha256(blob).hexdigest()
    if digest != const:
        raise TwinError('skr2_dict.h: the dictionary bytes hash to %s, kSkr2DictSha256Hex says %s' % (digest, const))
    return blob, digest, const


class Ctx:
    """The real Klipper library and the message parser of the SKR2 dictionary (loaded once)."""
    _inst = None

    def __init__(self):
        if KLIPPER not in sys.path:
            sys.path.append(KLIPPER)
        import chelper
        import msgproto
        self.msgproto = msgproto
        self.ffi, self.raw = chelper.get_ffi()
        self.blob, self.dict_sha, _ = read_dict()
        self.parser = msgproto.MessageParser()
        self.parser.process_identify(self.blob, decompress=False)
        self.qs_tag = self.parser.lookup_msgid('queue_step oid=%c interval=%u count=%hu add=%hi') & 0xffffffff
        self.sd_tag = self.parser.lookup_msgid('set_next_step_dir oid=%c dir=%c') & 0xffffffff
        self.errors = _ErrorCatcher()
        logging.getLogger().addHandler(self.errors)

    @classmethod
    def get(cls):
        if cls._inst is None:
            cls._inst = cls()
        return cls._inst


class _ErrorCatcher(logging.Handler):
    """Collects what the vendored C reports through errorf() (chelper's logging callback logs it as an error)."""
    def __init__(self):
        logging.Handler.__init__(self, logging.ERROR)
        self.msgs = []

    def emit(self, record):
        self.msgs.append(record.getMessage())


# ------------------------------------------------------------------ the tape proxy (contract 4.1; a copy of P0's rule)

class Tape:
    """Tape T: header line, then rows numbered from 0. `vt` is the virtual clock written into every row."""

    def __init__(self, path, scenario, dict_sha):
        self.f = open(path, 'wb')
        self.n = 0
        self.vt = 0.0
        self.labels = {}
        self.counts = {}
        header = {'tape': 1, 'klipper': KLIPPER_COMMIT, 'scenario': scenario, 'python': platform.python_version(), 'dict_sha256': dict_sha}
        self.f.write((dumps(header) + '\n').encode('ascii'))

    def write(self, fields):
        obj = {'n': self.n}
        obj.update(fields)
        self.f.write((dumps(obj) + '\n').encode('ascii'))
        self.n += 1

    def event(self, ev, **kw):
        fields = {'t': hexfloat(self.vt), 'ev': ev}
        fields.update(kw)
        self.write(fields)

    def new_case(self, k):
        """A CASE row; handle ordinals start again."""
        self.event('CASE', id=k)
        self.labels, self.counts = {}, {}

    def label(self, kind, addr, new):
        key = (kind, addr)
        if key in self.labels:
            if new:
                raise TwinError('%s at 0x%x was returned twice (address reuse aliases two handles)' % (kind, addr))
            return self.labels[key]
        k = self.counts.get(kind, 0)
        self.counts[kind] = k + 1
        self.labels[key] = '%s:%d' % (kind, k)
        return self.labels[key]


class Proxy:
    """Logging stand-in for the cffi lib: every call is a tape row, encoded by the declared C type; free, *_free are raw."""

    def __init__(self, ffi, lib, tape):
        self.ffi, self.lib, self.tape = ffi, lib, tape
        self.wrapped = {}

    def __getattr__(self, name):
        w = self.wrapped.get(name)
        if w is None:
            raw = getattr(self.lib, name)
            w = raw if (name == 'free' or name.endswith('_free') or name == 'serialqueue_get_stats') else self.wrap(name, raw)
            self.wrapped[name] = w
        return w

    def enc(self, ct, v, new=False):
        if ct.kind == 'primitive':
            if ct.cname == 'double':
                return hexfloat(v)
            return (v if isinstance(v, int) else ord(v)) if ct.cname == 'char' else int(v)
        if ct.kind == 'pointer' and ct.item.kind == 'struct':
            addr = int(self.ffi.cast('uintptr_t', v))
            return None if addr == 0 else self.tape.label(ct.item.cname.replace('struct ', '', 1), addr, new)
        raise TwinError('the twin proxy cannot encode a value of type %s' % ct.cname)

    def wrap(self, name, raw):
        ct = self.ffi.typeof(raw)
        types, rtype = list(ct.args), ct.result

        def call(*args):
            t = self.tape.vt
            row = []
            for i, a in enumerate(args):
                at = types[i]
                if at.kind == 'pointer' and at.item.kind == 'pointer':   # struct X ** with the length in the next int argument
                    row.append([self.enc(at.item, a[j]) for j in range(int(args[i + 1]))])
                else:
                    row.append(self.enc(at, a))
            res = raw(*args)
            fields = {'t': hexfloat(t), 'fn': name, 'a': row}
            if rtype.kind != 'void':
                fields['r'] = self.enc(rtype, res, new=True)
            self.tape.write(fields)
            return res
        call.__name__ = name
        return call


# ------------------------------------------------------------------ cases

def build_moves(p0, pos0, specs):
    """trapq_append argument rows from move specs (accel_t, cruise_t, decel_t, (rx, ry, rz), start_v, cruise_v, accel): print times and
    start positions follow from the previous move, in the same order of additions as trapq.c."""
    pt, pos, moves = p0, list(pos0), []
    for at, ct, dt, r, sv, cv, acc in specs:
        moves.append((pt, at, ct, dt, pos[0], pos[1], pos[2], r[0], r[1], r[2], sv, cv, acc))
        dist = sv * at + 0.5 * acc * at * at if at else 0.0
        dist += cv * ct
        dist += cv * dt - 0.5 * acc * dt * dt if dt else 0.0
        pos = [pos[0] + r[0] * dist, pos[1] + r[1] * dist, pos[2] + r[2] * dist]
        pt = pt + at
        pt = pt + ct
        pt = pt + dt
    return moves, pt


def make_case(kin, step_dist, max_error, p0, pos0, specs, flushes, pa=0.0, smooth=0.0):
    moves, end = build_moves(p0, pos0, specs)
    return {'kin': kin, 'step_dist': step_dist, 'max_error': max_error, 'pos0': pos0, 'moves': moves, 'end': end,
            'flushes': list(flushes) + [end + FINAL_PAST], 'pa': pa, 'smooth': smooth}


def draw_case(rng, kin, flips):
    """One random case. The first move starts after print_time 1.0, so that trapq.c's leading null move (up to 1.0 s long) always lies in
    front of it and the extruder smoothing never walks back past the head sentinel (amendment 85, kin_extruder.c:103).
    Cartesian moves carry a random unit vector in axes_r and positive velocities; a reversal flips the sign of axes_r.x. The extruder
    kinds use the library's own convention (extruder.py): axes_r = (1, can_pressure_advance, 0) and signed velocities, a reversal is a
    retraction (negative start_v, cruise_v and accel; the vendored extruder does not scale its distance by axes_r.x)."""
    extruder = kin != 'cartesian'

    def phase():
        return 0.0 if rng.random() < 0.1 else rng.uniform(0.0, 0.5)

    def direction():
        rx = rng.uniform(0.3, 1.0)
        rest = math.sqrt(1.0 - rx * rx)
        u, v = rng.uniform(-1.0, 1.0), rng.uniform(-1.0, 1.0)
        if rng.random() < 0.25:
            u, v = 0.0, (1.0 if v >= 0.0 else -1.0)      # no y component
        norm = math.sqrt(u * u + v * v) or 1.0
        return rx, rest * u / norm, rest * v / norm

    n = rng.randint(1, 6)
    step_dist, max_error = rng.choice(STEP_DISTS), rng.choice(MAX_ERRORS)
    pa = rng.uniform(0.01, 0.2) if kin == 'extruder_pa' else 0.0
    smooth = rng.uniform(0.02, 0.04) if kin == 'extruder_pa' else 0.0
    p0 = rng.uniform(1.5, 4.0)
    pos0 = [rng.uniform(-100.0, 100.0) for _ in range(3)]
    sign = rng.choice((1.0, -1.0)) if flips == 'on' else 1.0
    specs, end_v = [], 0.0
    for i in range(n):
        flipped = False
        if i and flips == 'on' and rng.random() < 0.6:
            sign, flipped = -sign, True
        at, ct, dt = phase(), phase(), phase()
        cv, acc = rng.uniform(5.0, 300.0), rng.uniform(100.0, 20000.0)
        sv = 0.0 if (i == 0 or flipped or rng.random() < 0.5) else end_v
        at = 0.0 if sv >= cv else min(at, (cv - sv) / acc)       # never above cruise_v while accelerating
        dt = min(dt, cv / acc)                                   # never through zero while decelerating
        if at + ct + dt == 0.0:
            ct = rng.uniform(0.01, 0.5)
        end_v = cv - acc * dt
        if extruder:
            pa_flag = 1.0 if (sign > 0.0 and rng.random() < 0.75) else 0.0
            specs.append((at, ct, dt, (1.0, pa_flag, 0.0), sign * sv, sign * cv, sign * acc))
        else:
            rx, ry, rz = direction()
            specs.append((at, ct, dt, (sign * rx, ry, rz), sv, cv, acc))
    _, end = build_moves(p0, pos0, specs)
    flushes = sorted(rng.uniform(0.5, end) for _ in range(rng.randint(1, 4)))
    return make_case(kin, step_dist, max_error, p0, pos0, specs, flushes, pa, smooth)


def golden_cases():
    """The fixed three-case sequence of the drift check: no random numbers (one case per kinematics, a reversal in two of them)."""
    return [
        make_case('cartesian', 0.0125, 4200, 2.0, [1.0, 2.0, 3.0],
                  [(0.1, 0.2, 0.1, (0.6, 0.8, 0.0), 0.0, 100.0, 1000.0), (0.025, 0.1, 0.025, (-1.0, 0.0, 0.0), 0.0, 50.0, 2000.0)], [2.2]),
        make_case('extruder', 0.005, 840, 2.0, [0.0, 0.0, 0.0], [(0.05, 0.1, 0.05, (1.0, 0.0, 0.0), 0.0, 40.0, 800.0)], [2.1]),
        make_case('extruder_pa', 0.0025, 168, 2.5, [-5.0, 0.0, 0.0],
                  [(0.1, 0.1, 0.1, (1.0, 1.0, 0.0), 0.0, 60.0, 600.0), (0.025, 0.2, 0.025, (1.0, 0.0, 0.0), 0.0, -30.0, -1200.0)],
                  [2.6, 2.8], 0.1, 0.04),
    ]


# ------------------------------------------------------------------ reading the serialqueue file

def split_blocks(data):
    """Message blocks of a file-mode serialqueue stream: msgproto.py check_packet (243-262) applied until the data is used up."""
    mp = Ctx.get().msgproto
    blocks, pos = [], 0
    while pos < len(data):
        s = data[pos:]
        n = s[0]
        if len(s) < mp.MESSAGE_MIN or n < mp.MESSAGE_MIN or n > mp.MESSAGE_MAX:
            raise TwinError('the serialqueue file has a bad or cut block at byte %d' % pos)
        if (s[1] & ~mp.MESSAGE_SEQ_MASK) != mp.MESSAGE_DEST or len(s) < n or s[n - 1] != mp.MESSAGE_SYNC:
            raise TwinError('the serialqueue file has a bad or cut block at byte %d' % pos)
        if list(s[n - 3:n - 1]) != mp.crc16_ccitt(s[:n - 3]):
            raise TwinError('the serialqueue file has a block with a bad crc at byte %d' % pos)
        blocks.append(bytes(s[:n]))
        pos += n
    return blocks


def plain(v):
    return bytes(v).hex() if isinstance(v, (bytes, bytearray)) else v


def read_messages(data):
    """[(payload bytes, name, params)] of every message of the file, in order."""
    ctx = Ctx.get()
    mp = ctx.msgproto
    out = []
    for block in split_blocks(data):
        pos, end = mp.MESSAGE_HEADER_SIZE, len(block) - mp.MESSAGE_TRAILER_SIZE
        while pos < end:
            msgid, _ = ctx.parser.msgid_parser.parse(block, pos)
            fmt = ctx.parser.messages_by_id.get(msgid)
            if fmt is None:
                raise TwinError('unknown message id %d in the serialqueue file' % msgid)
            params, npos = fmt.parse(block, pos)
            if npos > end:
                raise TwinError('a message overruns its block in the serialqueue file')
            out.append((block[pos:npos], fmt.name, params))
            pos = npos
    return out


def open_fds():
    out = set()
    for fd in range(256):
        try:
            os.fstat(fd)
            out.add(fd)
        except OSError:
            pass
    return out


# ------------------------------------------------------------------ one case through the real library

def drain(ctx, sq, k):
    """The exit barrier (F2 3.3): poll the raw get_stats until nothing is left in the ready and upcoming queues; returns the wait in s."""
    buf = ctx.ffi.new('char[]', 512)
    t0 = time.monotonic()
    while True:
        ctx.raw.serialqueue_get_stats(sq, buf, 512)
        m = re.search(r'ready_bytes=(\d+) upcoming_bytes=(\d+)', ctx.ffi.string(buf).decode())
        if m.group(1) == '0' and m.group(2) == '0':
            return time.monotonic() - t0
        if time.monotonic() - t0 >= DRAIN_MAX:
            raise TwinError('twin_gen: drain timeout (case %d)' % k)
        time.sleep(DRAIN_STEP)


def run_case(ctx, lib, tape, k, c, workdir):
    """Issue the calls of case k through the proxy; returns (messages read from the file, drain wait)."""
    ffi = ctx.ffi
    tape.vt = 0.0
    tape.new_case(k)
    if k == 0:
        tape.event('READY')     # klippy:ready, once; the replay keeps the phase for the later cases
    path = os.path.join(workdir, 'sq.bin')
    f = open(path, 'wb')
    try:
        os.fstat(FIXED_FD)
        fd = f.fileno()
    except OSError:
        fd = os.dup2(f.fileno(), FIXED_FD)
    before = open_fds()
    sq = lib.serialqueue_alloc(fd, b'f', 0)
    leaked = open_fds() - before        # serialqueue_free never closes the pipe of its poll reactor
    lib.serialqueue_set_clock_est(sq, 1e12, tape.vt, 0, 0)
    tq = lib.trapq_alloc()
    sk = lib.cartesian_stepper_alloc(b'x') if c['kin'] == 'cartesian' else lib.extruder_stepper_alloc()
    sc = lib.stepcompress_alloc(OID)
    lib.stepcompress_fill(sc, c['max_error'], ctx.qs_tag, ctx.sd_tag)
    lib.stepcompress_set_invert_sdir(sc, 0)
    lib.itersolve_set_stepcompress(sk, sc, c['step_dist'])
    lib.itersolve_set_trapq(sk, tq)
    ss = lib.steppersync_alloc(sq, ffi.new('struct stepcompress *[]', [sc]), 1, MOVE_NUM)
    lib.steppersync_set_time(ss, 0.0, MCU_FREQ)
    lib.itersolve_set_position(sk, *c['pos0'])
    if c['kin'] == 'extruder_pa':
        lib.extruder_set_pressure_advance(sk, 0.0, c['pa'], c['smooth'])
    for m in c['moves']:
        lib.trapq_append(tq, *m)
    for ft in c['flushes']:
        tape.vt = ft
        ret = lib.itersolve_generate_steps(sk, ft)
        if ret:
            raise TwinError('twin_gen: itersolve_generate_steps returned %d (case %d): %s' % (ret, k, '; '.join(ctx.errors.msgs)))
        lib.trapq_finalize_moves(tq, ft - FREE_MARGIN, ft - 30.0)
        ret = lib.steppersync_flush(ss, int(ft * MCU_FREQ), 0)
        if ret:
            raise TwinError('twin_gen: steppersync_flush returned %d (case %d): %s' % (ret, k, '; '.join(ctx.errors.msgs)))
    wait = drain(ctx, sq, k)
    lib.serialqueue_exit(sq)
    buf = ffi.new('char[]', 512)
    ctx.raw.serialqueue_get_stats(sq, buf, 512)
    written = int(re.search(r'bytes_write=(\d+)', ffi.string(buf).decode()).group(1))
    with open(path, 'rb') as g:
        data = g.read()
    if written != len(data):
        raise TwinError('twin_gen: truncated reference (case %d): the serialqueue wrote %d bytes, the file holds %d' % (k, written, len(data)))
    lib.steppersync_free(ss)
    lib.stepcompress_free(sc)
    if c['kin'] == 'cartesian':
        lib.free(sk)
    else:
        lib.extruder_stepper_free(sk)
    lib.trapq_free(tq)
    lib.serialqueue_free(sq)
    for lfd in leaked:
        os.close(lfd)
    if fd != f.fileno():
        os.close(fd)
    f.close()
    if ctx.errors.msgs:
        raise TwinError('twin_gen: errorf in case %d: %s' % (k, ctx.errors.msgs[0]))
    return read_messages(data), wait


def case_outputs(scenario, k, msgs, first_i):
    """(M records, digest line) of case k."""
    h = hashlib.sha256()
    counts = {'queue_step': 0, 'set_next_step_dir': 0}
    steps = 0
    recs = []
    for j, (payload, name, params) in enumerate(msgs):
        h.update(bytes([len(payload)]))
        h.update(bytes(payload))
        if name in counts:
            counts[name] += 1
        if name == 'queue_step':
            steps += params['count']
        recs.append({'i': first_i + j, 'q': None, 'phase': 'R', 'py': False, 'name': name, 'bytes': bytes(payload).hex(),
                     'args': [[a, plain(v)] for a, v in params.items()], 'min_clock': None, 'req_clock': None, 'notify_id': None, 'case': k})
    line = ('digest scenario=%s case=%d msgs=%d queue_step=%d set_next_step_dir=%d steps=%d D_pay=%s D_full=n/a D_batch=n/a'
            % (scenario, k, len(msgs), counts['queue_step'], counts['set_next_step_dir'], steps, h.hexdigest()))
    return recs, line


def run_cases(scenario, cases, tape_path, m_path, dg_path):
    """Run the cases (dicts of make_case) in order and write the three files; returns {'rows', 'max_wait', 'dir_changes'}."""
    ctx = Ctx.get()
    workdir = tempfile.mkdtemp(prefix='twin_gen')
    tape = Tape(tape_path, scenario, ctx.dict_sha)
    lib = Proxy(ctx.ffi, ctx.raw, tape)
    max_wait, dir_changes, i = 0.0, 0, 0
    try:
        with open(m_path, 'wb') as mf, open(dg_path, 'wb') as df:
            for k, c in enumerate(cases):
                msgs, wait = run_case(ctx, lib, tape, k, c, workdir)
                recs, line = case_outputs(scenario, k, msgs, i)
                i += len(recs)
                for r in recs:
                    mf.write((dumps(r) + '\n').encode('ascii'))
                df.write((line + '\n').encode('ascii'))
                max_wait = max(max_wait, wait)
                dir_changes += 1 if sum(1 for r in recs if r['name'] == 'set_next_step_dir') > 1 else 0
    finally:
        tape.f.close()
        try:
            os.unlink(os.path.join(workdir, 'sq.bin'))
            os.rmdir(workdir)
        except OSError:
            pass
    return {'rows': tape.n, 'max_wait': max_wait, 'dir_changes': dir_changes}


def generate(kin, flips, ncases, seed, out_dir):
    """The twin run: returns (summary line, info, the three file paths)."""
    os.makedirs(out_dir, exist_ok=True)
    stem = os.path.join(out_dir, '%s-%s-%d' % (kin, flips, seed))
    paths = (stem + '.tape.jsonl', stem + '.ref.m.jsonl', stem + '.ref.digest')
    cases = [draw_case(random.Random((seed << 32) | k), kin, flips) for k in range(ncases)]
    info = run_cases('twin-%s-%s-%d' % (kin, flips, seed), cases, *paths)
    with open(paths[0], 'rb') as f:
        sha = hashlib.sha256(f.read()).hexdigest()
    return 'twin_gen: kin=%s flips=%s cases=%d rows=%d sha256=%s' % (kin, flips, ncases, info['rows'], sha), info, paths


# ------------------------------------------------------------------ self-test

def sha_of(path):
    with open(path, 'rb') as f:
        return hashlib.sha256(f.read()).hexdigest()


def self_test():
    fails = []

    def check(ok, what):
        if not ok:
            fails.append(what)
            print('twin_gen: check failed: %s' % what)

    # (a) the hex-float writer on the five values of P0.4's test_hexfloat
    got = [hexfloat(v) for v in (0.5, -0.0, float('inf'), float('nan'), 6.0)]
    check(got == ['0x1.0000000000000p-1', '-0x0.0p+0', 'inf', 'nan', '0x1.8000000000000p+2'], 'hexfloat writer: %s' % got)

    ctx = Ctx.get()
    blob, dsha, const = read_dict()
    check(dsha == const == ctx.dict_sha, 'dictionary hash')
    tmp = tempfile.mkdtemp(prefix='twin_self')

    # (b) the proxy on a fixed call sequence of three cases equals the committed golden, byte for byte
    gpath = os.path.join(tmp, 'proxy3.tape.jsonl')
    run_cases('twin-proxy3', golden_cases(), gpath, os.path.join(tmp, 'g.m'), os.path.join(tmp, 'g.dg'))
    try:
        with open(GOLDEN, 'rb') as f:
            want = f.read()
    except OSError as e:
        want = None
        check(False, 'golden %s is missing (%s)' % (GOLDEN, e))
    if want is not None:
        with open(gpath, 'rb') as f:
            have = f.read()
        if have != want:
            wl, hl = want.splitlines(), have.splitlines()
            bad = next((i for i in range(min(len(wl), len(hl))) if wl[i] != hl[i]), min(len(wl), len(hl)))
            check(False, 'proxy3 golden differs at line %d: golden %r, now %r' % (bad + 1, wl[bad:bad + 1], hl[bad:bad + 1]))

    # determinism, tape shape, digests and direction changes for every (kin, flips), 40 cases, seed 1
    max_wait = 0.0
    digest_re = re.compile(r'^digest scenario=twin-\S+ case=(\d+) msgs=(\d+) queue_step=(\d+) set_next_step_dir=(\d+) steps=(\d+) '
                           r'D_pay=[0-9a-f]{64} D_full=n/a D_batch=n/a$')
    for kin in KINS:
        for flips in FLIPS:
            outs = []
            for run in (1, 2):
                _, info, paths = generate(kin, flips, 40, 1, os.path.join(tmp, 'r%d' % run))
                outs.append((info, paths))
                max_wait = max(max_wait, info['max_wait'])
            tag = '%s/%s' % (kin, flips)
            check([sha_of(p) for p in outs[0][1]] == [sha_of(p) for p in outs[1][1]], '%s: two runs differ' % tag)
            info, (tp, mp, dp) = outs[0]
            with open(tp, 'rb') as f:
                lines = f.read().decode('ascii').splitlines()
            hdr = json.loads(lines[0])
            check(list(hdr) == ['tape', 'klipper', 'scenario', 'python', 'dict_sha256'] and hdr['tape'] == 1 and hdr['klipper'] == KLIPPER_COMMIT
                  and hdr['scenario'] == 'twin-%s-%s-1' % (kin, flips) and hdr['python'] == '3.12.3' and hdr['dict_sha256'] == dsha,
                  '%s: header %s' % (tag, lines[0]))
            ncase = nready = 0
            for ln in lines[1:]:
                row = json.loads(ln)
                if 'fn' in row:
                    check(row['fn'] in FUNCS[:49], '%s: fn %s not in the table' % (tag, row['fn']))
                else:
                    check(row['ev'] in ('READY', 'CASE'), '%s: ev %s' % (tag, row['ev']))
                    ncase += row['ev'] == 'CASE'
                    nready += row['ev'] == 'READY'
            check(ncase == 40 and nready == 1, '%s: %d CASE rows, %d READY rows' % (tag, ncase, nready))
            with open(dp, 'rb') as f:
                dlines = f.read().decode('ascii').splitlines()
            check(len(dlines) == 40 and all(digest_re.match(x) for x in dlines), '%s: digest lines' % tag)
            per_case = {}
            with open(mp, 'rb') as f:
                for ln in f.read().decode('ascii').splitlines():
                    r = json.loads(ln)
                    per_case[r['case']] = per_case.get(r['case'], 0) + 1
            dirs = 0
            for x in dlines:
                m = digest_re.match(x)
                if m:
                    check(per_case.get(int(m.group(1)), 0) == int(m.group(2)), '%s: case %s has %d S records, msgs=%s' %
                          (tag, m.group(1), per_case.get(int(m.group(1)), 0), m.group(2)))
                    dirs += int(m.group(4)) > 1
            if flips == 'on':
                check(dirs >= 15, '%s: only %d of 40 cases change direction' % (tag, dirs))
            print('twin_gen: %s rows=%d cases with a direction change=%d' % (tag, info['rows'], dirs))
    print('twin_gen: largest drain wait %.0f ms' % (max_wait * 1000.0))
    check(max_wait <= 1.0, 'a drain poll waited %.2f s' % max_wait)
    if fails:
        print('twin_gen: self-test FAILED (%d checks)' % len(fails))
        return 1
    print('twin_gen: self-test ok')
    return 0


def main(argv):
    ap = argparse.ArgumentParser(prog='twin_gen.py', add_help=False)
    ap.add_argument('--kin', choices=KINS)
    ap.add_argument('--flips', choices=FLIPS)
    ap.add_argument('--cases', type=int)
    ap.add_argument('--seed', type=int)
    ap.add_argument('--out')
    ap.add_argument('--self-test', action='store_true')
    ap.add_argument('--write-golden')
    try:
        a = ap.parse_args(argv)
    except SystemExit:
        a = None
    usage = ('usage: twin_gen.py --kin cartesian|extruder|extruder_pa --flips on|off --cases N --seed S --out DIR\n'
             '       twin_gen.py --self-test | --write-golden FILE')
    if a is None:
        print(usage, file=sys.stderr)
        return 2
    try:
        if a.self_test:
            return self_test()
        if a.write_golden:
            run_cases('twin-proxy3', golden_cases(), a.write_golden, a.write_golden + '.m.tmp', a.write_golden + '.dg.tmp')
            os.unlink(a.write_golden + '.m.tmp')
            os.unlink(a.write_golden + '.dg.tmp')
            print('twin_gen: wrote %s' % a.write_golden)
            return 0
        if None in (a.kin, a.flips, a.cases, a.seed, a.out) or a.cases < 1 or a.seed < 0:
            print(usage, file=sys.stderr)
            return 2
        line, info, _ = generate(a.kin, a.flips, a.cases, a.seed, a.out)
        print(line)
        print('twin_gen: largest drain wait %.0f ms' % (info['max_wait'] * 1000.0), file=sys.stderr)
        return 0
    except TwinError as e:
        msg = str(e)
        print(msg if msg.startswith('twin_gen:') else 'twin_gen: %s' % msg, file=sys.stderr)
        return 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
