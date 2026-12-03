# SPDX-License-Identifier: GPL-3.0-only
# What the launcher patches into the unmodified Klipper to record a reference run (contract 1.2, 4.1, 4.2; starting material poc/kc_ref_poc.py):
#
#   Hooks(writer)                    one per run; writer is a tapeproxy.TapeWriter (or anything with .event(name, t, **fields))
#     .reactor                       the VirtualReactor (kc_ref sets it from the Reactor subclass); None until then
#     .install_chelper()             chelper.get_ffi -> tapeproxy's logging lib, wrapped by HookedLib (steps cost, harness errors, alloc paths)
#     .install_encode()              MessageFormat.encode / encode_by_name capture -> .enc [(name, [[param, value]...], hex)]
#     .install_ready()               Printer._set_state: the READY tape event and .ready_t0 (the Feed starts counting from it)
#     .install_drain()               SerialReader.disconnect: the exit barrier, DRAIN tape event, wait time into .drain_waited_ms
#     .install_run()                 Printer.run: .run_result and .end ("exit" becomes "eof_restart", "error_exit" stays)
#     .install_gcode()               one dispatch-site wrapper on every handler given to GCodeDispatch.register_command and on cmd_default:
#                                    the cost charge (VTB 6) and the GLINE counter and tape event
#     .install() / .uninstall()      all of the above / restore every patched attribute
#   HookedLib(hooks, lib)            the second proxy layer over the tape proxy
#   build_m_records(cmds, send_rows, enc_rows, streams)   raw M records of contract 4.2 for the streams of a finished run
#   HarnessError                     the run cannot be described faithfully (kc_ref exit 3)
import collections
import functools
import math
import os
import time

import deframe
from tapeproxy import HarnessError

# the functions the tape proxy hands back raw (never logged); this layer must not wrap them either
_RAW = frozenset(('free', 'get_monotonic', 'set_python_logging_callback', 'serialqueue_free_commandqueue'))
_DRAIN_LIMIT_MS = 5000


def _value(v):
    """A Python value captured at encode time as JSON holds it: enumeration keys stay strings, buffers become lowercase hex."""
    if isinstance(v, (bytes, bytearray, list, tuple)):
        return bytes(bytearray(v)).hex()
    return v


class HookedLib:
    """Second layer over tapeproxy.LibProxy (or any object with the lib's functions): charges cost_per_1000_steps_ms for the steps that
    itersolve_generate_steps returns (VTB 6), remembers the file behind each serialqueue_alloc, and keeps the first HarnessError that a
    proxied call raised (Klipper's own except clauses would otherwise swallow it)."""

    def __init__(self, hooks, lib):
        self._hooks = hooks
        self._lib = lib
        self._wrapped = {}

    def __getattr__(self, name):
        if name.startswith('_'):
            raise AttributeError(name)
        w = self._wrapped.get(name)
        if w is None:
            f = getattr(self._lib, name)
            if not callable(f) or name in _RAW or name.endswith('_free'):
                w = f
            else:
                w = self._wrap(name, f)
            self._wrapped[name] = w
        return w

    def _wrap(self, name, f):
        hooks = self._hooks

        def call(*args):
            try:
                return f(*args)
            except HarnessError as e:
                if hooks.harness_error is None:
                    hooks.harness_error = e
                raise

        if name == 'itersolve_generate_steps':
            def wrapper(*args):
                n = call(*args)
                vr = hooks.reactor
                if vr is not None and vr.cost_per_1000_steps_ms and n:
                    vr.now = vr.now + math.fabs(n) * (vr.cost_per_1000_steps_ms / 1000.0) / 1000.0      # no remainder carry
                return n
        elif name == 'serialqueue_alloc':
            def wrapper(fd, *args):
                try:
                    hooks.alloc_paths.append(os.readlink('/proc/self/fd/%d' % fd))   # the file this serialqueue writes (the stream of its sends)
                except OSError:
                    hooks.alloc_paths.append(None)
                return call(fd, *args)
        else:
            wrapper = call
        wrapper.__name__ = name
        return wrapper


class Hooks:
    def __init__(self, writer):
        self.writer = writer
        self.reactor = None
        self.gline = 0                  # the next GLINE counter value (equals the number of handler invocations so far)
        self.enc = []
        self.ready_t0 = None
        self.run_result = None
        self.end = None
        self.drain_waited_ms = 0
        self.harness_error = None
        self.alloc_paths = []           # the file of each serialqueue_alloc, in call order (the tape labels them serialqueue:0, serialqueue:1 ...)
        self.raw_get_ffi = None
        self._undo = []

    def now(self):
        return 0.0 if self.reactor is None else self.reactor.now

    # -- patching ------------------------------------------------------------------------------------------------------------------
    def _patch(self, obj, name, new):
        self._undo.append((obj, name, vars(obj)[name]))
        setattr(obj, name, new)

    def install(self):
        self.install_chelper()
        self.install_encode()
        self.install_ready()
        self.install_drain()
        self.install_run()
        self.install_gcode()

    def uninstall(self):
        while self._undo:
            obj, name, orig = self._undo.pop()
            setattr(obj, name, orig)

    def install_chelper(self):
        import chelper
        import tapeproxy
        self._patch(chelper, 'get_ffi', chelper.get_ffi)
        tapeproxy.install(chelper, self.writer, self.now)
        self.raw_get_ffi = chelper.get_ffi.kc_orig
        logging_get_ffi = chelper.get_ffi
        cache = {}

        def get_ffi():
            ffi, lib = logging_get_ffi()
            hl = cache.get('lib')
            if hl is None or hl._lib is not lib:
                hl = cache['lib'] = HookedLib(self, lib)
            return ffi, hl

        chelper.get_ffi = get_ffi

    def install_encode(self):
        import msgproto
        mf = msgproto.MessageFormat
        orig_encode, orig_by_name = mf.encode, mf.encode_by_name
        hooks = self

        def encode(self, params):
            out = orig_encode(self, params)
            hooks.enc.append((self.name, [[n, _value(params[i])] for i, (n, _) in enumerate(self.param_names)], bytes(bytearray(out)).hex()))
            return out

        def encode_by_name(self, **params):
            out = orig_by_name(self, **params)
            hooks.enc.append((self.name, [[n, _value(params[n])] for n, _ in self.param_names], bytes(bytearray(out)).hex()))
            return out

        self._patch(mf, 'encode', encode)
        self._patch(mf, 'encode_by_name', encode_by_name)

    def install_ready(self):
        import klippy
        orig = klippy.Printer._set_state
        hooks = self

        def _set_state(printer, msg):
            if msg == klippy.message_ready and hooks.ready_t0 is None:
                hooks.ready_t0 = hooks.now()
                if hooks.reactor is not None and hooks.reactor.feed is not None:
                    hooks.reactor.feed.ready_t0 = hooks.ready_t0
                hooks.writer.event('READY', hooks.ready_t0)
            return orig(printer, msg)

        self._patch(klippy.Printer, '_set_state', _set_state)

    def install_drain(self):
        import serialhdl
        orig = serialhdl.SerialReader.disconnect
        hooks = self

        def disconnect(sr):
            if sr.serialqueue is not None:
                raw = hooks.raw_get_ffi()[1]              # the unproxied lib: serialqueue_get_stats never reaches the tape
                waited = 0
                while waited < _DRAIN_LIMIT_MS:
                    raw.serialqueue_get_stats(sr.serialqueue, sr.stats_buf, len(sr.stats_buf))
                    kv = dict(x.split('=') for x in sr.ffi_main.string(sr.stats_buf).decode().split())
                    if kv['ready_bytes'] == '0' and kv['upcoming_bytes'] == '0':
                        break
                    time.sleep(0.001)
                    waited += 1
                hooks.drain_waited_ms += waited
                hooks.writer.event('DRAIN', hooks.now())
            return orig(sr)

        self._patch(serialhdl.SerialReader, 'disconnect', disconnect)

    def install_run(self):
        import klippy
        orig = klippy.Printer.run
        hooks = self

        def run(printer):
            res = orig(printer)
            hooks.run_result = res
            hooks.end = 'eof_restart' if res == 'exit' else res
            return res

        self._patch(klippy.Printer, 'run', run)

    def _on_dispatch(self):
        vr = self.reactor
        if vr is not None and vr.cost_ms:
            vr.now = vr.now + vr.cost_ms / 1000.0                 # VTB 6: once per handler invocation, before the handler runs
        i = self.gline
        self.gline += 1
        self.writer.event('GLINE', self.now(), i=i)

    def install_gcode(self):
        import gcode
        gd = gcode.GCodeDispatch
        orig_register, orig_default = gd.register_command, gd.cmd_default
        hooks = self

        def wrap(func):
            if func is None or getattr(func, 'kc_wrapped', False):
                return func                                       # a handler that Klipper re-registers (rename_existing) is wrapped once

            @functools.wraps(func)
            def wrapper(gcmd):
                hooks._on_dispatch()
                return func(gcmd)
            wrapper.kc_wrapped = True
            wrapper.kc_orig = func
            return wrapper

        def register_command(self, cmd, func, when_not_ready=False, desc=None):
            result = orig_register(self, cmd, wrap(func), when_not_ready, desc)
            if func is not None:
                stored = self.ready_gcode_handlers.get(cmd)       # an extended command is stored as a lambda around the wrapper: mark it too
                if stored is not None and not getattr(stored, 'kc_wrapped', False):
                    stored.kc_wrapped = True
            return result

        def cmd_default(self, gcmd):
            hooks._on_dispatch()
            return orig_default(self, gcmd)
        cmd_default.kc_wrapped = True

        self._patch(gd, 'register_command', register_command)
        self._patch(gd, 'cmd_default', cmd_default)


def _ordinal(label):
    """3 for "command_queue:3" (tape handle labels: 0-based order of first appearance, so the serialqueue_alloc_commandqueue order)."""
    try:
        return int(label.rsplit(':', 1)[1])
    except (AttributeError, IndexError, ValueError):
        raise HarnessError('serialqueue_send names the command queue %r, which is not a tape handle label' % (label,))


def build_m_records(cmds, send_rows, enc_rows, streams):
    """Raw M records (contract 4.2) for each stream of a run.

    cmds       {stream: [command dicts of deframe.deframe()]} in file order, one entry per stream file ('m' = raw.serial, 'm2' = raw.serial-rpi)
    send_rows  the tape rows of the run (call rows of serialqueue_send and the READY event row; other rows are ignored)
    enc_rows   hooks.enc: (name, [[param, value]...], hex) per MessageFormat.encode / encode_by_name call, in call order
    streams    {serialqueue handle label of the tape: stream key}

    A command whose bytes equal the next unmatched serialqueue_send row of its stream (first unmatched, by bytes) is py:true and takes q,
    min_clock, req_clock, notify_id from the row and args from the first unmatched encode capture with the same bytes; every other command
    is py:false with args decoded from its bytes. phase is C for a Python send before the READY row; a py:false record is C when it stands
    at or before the last C record of its stream (the file order of one stream is the order the serialqueue wrote it in), else R.
    A send row that no file command matches, a send without an encode capture, or a send on a serialqueue without a stream is a HarnessError."""
    ready = [r['n'] for r in send_rows if r.get('ev') == 'READY']
    if len(ready) != 1:
        raise HarnessError('the tape holds %d READY rows, expected 1' % len(ready))
    ready_n = ready[0]
    pending = {s: collections.defaultdict(collections.deque) for s in cmds}
    for r in send_rows:
        if r.get('fn') != 'serialqueue_send':
            continue
        a = r['a']
        stream = streams.get(a[0])
        if stream not in cmds:
            raise HarnessError('serialqueue_send row %d is on %s, which has no stream file (streams %s)' % (r['n'], a[0], sorted(cmds)))
        pending[stream][bytes(a[2][:a[3]]).hex()].append(r)
    captures = collections.defaultdict(collections.deque)
    for name, args, hexbytes in enc_rows:
        captures[hexbytes].append((name, args))
    out = {}
    for stream, clist in cmds.items():
        recs = []
        last_c = -1
        for i, c in enumerate(clist):
            queue = pending[stream].get(c['raw'])
            if queue:
                row = queue.popleft()
                caps = captures.get(c['raw'])
                if not caps:
                    raise HarnessError('serialqueue_send row %d (%s) has no MessageFormat.encode capture' % (row['n'], c['name']))
                args = [[k, deframe.plain(v)] for k, v in caps.popleft()[1]]
                a = row['a']
                phase = 'C' if row['n'] < ready_n else 'R'
                recs.append(deframe.m_record(i, _ordinal(a[1]), phase, True, c['name'], c['raw'], args, a[4], a[5], a[6]))
                if phase == 'C':
                    last_c = i
            else:
                recs.append(deframe.m_record(i, None, 'R', False, c['name'], c['raw'], deframe.decoded_args(c['params']), None, None, None))
        for r in recs[:last_c + 1]:
            r['phase'] = 'C'
        out[stream] = recs
        left = [row for q in pending[stream].values() for row in q]
        if left:
            first = min(left, key=lambda row: row['n'])
            raise HarnessError('serialqueue_send row %d has no command in the %s stream (%d unmatched send rows)' % (first['n'], stream, len(left)))
    return out
