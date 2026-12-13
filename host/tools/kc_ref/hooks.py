# SPDX-License-Identifier: GPL-3.0-only
# What the launcher patches into the unmodified Klipper to record a reference run (contract 1.2, 4.1, 4.2; starting material poc/kc_ref_poc.py):
#
#   Hooks(writer, out_dir=None, channels=())   one per run; writer is a tapeproxy.TapeWriter (or anything with .event(name, t, **fields));
#                                    channels is the subset of "k", "s", "e", "cfg", "obj" that is recorded into out_dir (files k.jsonl, s.jsonl,
#                                    e.jsonl, settings.jsonl, objects.jsonl); cfg and obj are implied by e and exist only with it (D27)
#     .reactor                       the VirtualReactor (kc_ref sets it from the Reactor subclass); None until then
#     .install_chelper()             chelper.get_ffi -> tapeproxy's logging lib, wrapped by HookedLib (steps cost, harness errors, alloc paths)
#     .install_encode()              MessageFormat.encode / encode_by_name capture -> .enc [(name, [[param, value]...], hex)]
#     .install_ready()               Printer._set_state: the READY tape event and .ready_t0 (the Feed starts counting from it)
#     .install_drain()               SerialReader.disconnect: the exit barrier, DRAIN tape event, wait time into .drain_waited_ms
#     .install_run()                 Printer.run: .run_result and .end ("exit" becomes "eof_restart", "error_exit" stays)
#     .install_gcode()               one dispatch-site wrapper on every handler given to GCodeDispatch.register_command and on cmd_default:
#                                    the cost charge (VTB 6) and the GLINE counter and tape event; one GLINE per source line (a line that
#                                    cmd_default hands to a registered handler is counted once, by cmd_default, see _begin)
#     .install_k()                   channel K: an output handler on every GCodeDispatch (records i, g, text)
#     .install_s()                   channel S: after each counted handler, in a finally, status of every printer object (tape muted)
#     .install_e()                   channel E: load_object, load_hit, add_object, reactor timers, event handlers, invoke (the three events of the
#                                    config phase), send_event, G-code registrations, shutdown, config_end; also the objects snapshot at the marker
#     .install_cfg()                 the settings snapshot at ConfigValidate.check_unused (contract 5.2)
#     .install() / .uninstall()      all of the above (k, s, e only for the requested channels) / restore every patched attribute
#     .close_channels()              close the K and S files; .commit_channels() writes E, settings and objects from memory and renames the
#                                    files into place; .discard_channels() removes them (a failed run leaves no channel file)
#   settings_records(items, status_settings, fileconfig)   the records of settings.jsonl (contract 5.2), a pure function
#   objects_records(items)           the records of objects.jsonl (contract 5.2), a pure function
#   label(callback)                  the E-channel owner label of a callback (contract 4.2)
#   encode_status(value)             value encoding V of contract 4.2 (HarnessError "unsupported status value type" for anything else)
#   HookedLib(hooks, lib, ffi=None)  the second proxy layer over the tape proxy; with ffi it also guards every trapq (link_trapq_guard)
#   link_trapq_guard(ffi, tq, guards) / unlink_trapq_guard(ffi, tq, guards)   the zero guard move before a trapq's head sentinel and its
#                                    removal before trapq_free (contract amendment 85, plan 3 T0.9: see the comment at TRAPQ_GUARD)
#   build_m_records(cmds, send_rows, enc_rows, streams)   raw M records of contract 4.2 for the streams of a finished run
#   HarnessError                     the run cannot be described faithfully (kc_ref exit 3)
import collections
import collections.abc
import fcntl
import functools
import hashlib
import json
import math
import os
import sys
import time
import types

import deframe
from tapeproxy import HarnessError

# the functions the tape proxy hands back raw (never logged); this layer must not wrap them either
_RAW = frozenset(('free', 'get_monotonic', 'set_python_logging_callback', 'serialqueue_free_commandqueue'))
_DRAIN_LIMIT_MS = 5000
# objects whose status the S record carries as the `cfg` hash only (spec 5.8.1: "configfile/fastconfig as a hash")
_HASHED_STATUS = ('configfile', 'fastconfig')
_REACTOR_NEVER = 9999999999999999.            # reactor.py _NEVER
CHANNEL_FILES = {'k': 'k.jsonl', 's': 's.jsonl', 'e': 'e.jsonl', 'cfg': 'settings.jsonl', 'obj': 'objects.jsonl'}
_INVOKE_EVENTS = ('klippy:mcu_identify', 'klippy:connect', 'klippy:ready')      # the events the config phase dispatches (contract 5.3, invoke rows)

# TRAPQ_GUARD (contract amendment 85; plan 3 T0.9, fm0010). kin_extruder.c pa_range_integrate (lines 101-107) and kin_shaper.c
# get_axis_position_across_moves (lines 80-83) step back with list_prev_entry while the smoothing window starts before the move. In the
# batch mode kc_ref runs, the MCU's estimated print time is 0 (mcu.py _connect_file), so a trapq's first move has a print time below 1.0 and
# trapq_add_move puts its null move at [0, t1]; itersolve then generates the extruder over [last_flush_time, 0 + hst] (itersolve.c 157 and
# 193-199) and the walk passes the head sentinel (move_t 0). Upstream the head's predecessor is the list root inside struct trapq, read as a fake
# struct move whose fields are the 80 heap bytes in front of the trapq allocation: another allocation's memory, different from run to run
# (pointers, so ASLR alone changes them). Usually they are denormals that add exactly 0; once in about 200 fm0010 runs they turned the
# integral into a NaN and the extruder made a spurious out-and-back (glibc MALLOC_PERTURB_=255 reproduces that reference exactly; 0xf0
# bytes even make the walk circle the list for ever).
# HookedLib therefore links a zeroed struct move as the head sentinel's predecessor of every trapq it allocates, with node.next = the head and
# node.prev = the tail sentinel (the root's own links), so the walk reads zeros and stops at the tail sentinel exactly as on the stage-2 core,
# whose Trapq has a zeroed kTrapqPad in front of the struct (host/src/kc/chelper/chelper.cpp). trapq_free gets the root back as the head's
# predecessor first (its list_del of the head needs it). No C call is added: the tape is unchanged. Layout of the pinned C on LP64:
_MOVE_SIZE = 96                 # sizeof(struct move): print_time, move_t, start_v, half_accel, start_pos, axes_r (ten doubles), node
_MOVE_NODE = 80                 # offsetof(struct move, node); a list_node is (next, prev), struct trapq starts with moves.root


def _dumps(obj, **kw):
    return json.dumps(obj, separators=(',', ':'), ensure_ascii=True, **kw)


class _Unsupported(Exception):
    def __init__(self, tname):
        Exception.__init__(self, tname)
        self.tname = tname
        self.path = []


def _v(x):
    """Value encoding V (contract 4.2): float -> {"f": hex}, int/bool/None/str as they are, list/tuple/namedtuple -> array, dict -> object."""
    if x is None or isinstance(x, (bool, str)):
        return x
    if isinstance(x, int):
        return x
    if isinstance(x, float):
        return {'f': x.hex()}
    if isinstance(x, (list, tuple)):
        out = []
        for k, e in enumerate(x):
            try:
                out.append(_v(e))
            except _Unsupported as u:
                u.path.insert(0, '[%d]' % k)
                raise
        return out
    if isinstance(x, collections.abc.Mapping):        # dict, and read-only mappings such as fastconfig's ImmutablePrinterConfigStatusWrapper
        out = {}
        for k, e in x.items():
            if not isinstance(k, str):
                raise _Unsupported('dict key of type %s' % type(k).__name__)
            try:
                out[k] = _v(e)
            except _Unsupported as u:
                u.path.insert(0, '.' + k)
                raise
        return out
    raise _Unsupported(type(x).__name__)


def encode_status(x, where=''):
    """V of contract 4.2 for a status value; HarnessError (`unsupported status value type <type> at <where><path>`) for any other type."""
    try:
        return _v(x)
    except _Unsupported as u:
        raise HarnessError('unsupported status value type %s at %s%s' % (u.tname, where, ''.join(u.path)))


def label(cb):
    """E-channel owner label (contract 4.2): bound method -> <type(self).__name__>.<method name>; plain function -> its __qualname__;
    lambda, partial, builtin or any other callable -> <anon>. A handler the dispatch-site wrapper made is labelled by what it wraps."""
    cb = getattr(cb, 'kc_orig', cb)
    if isinstance(cb, types.MethodType):
        name = cb.__func__.__name__
        if name == '<lambda>':
            return '<anon>'
        owner = cb.__self__
        return '%s.%s' % (owner.__name__ if isinstance(owner, type) else type(owner).__name__, name)
    if isinstance(cb, types.FunctionType):
        return '<anon>' if cb.__name__ == '<lambda>' else cb.__qualname__
    return '<anon>'


def _harness(cb):
    return getattr(cb, 'kc_harness', False)


def _setting_type(value, where):
    """The `ty` of a settings record (contract 5.2): bool is tested before int, a list or tuple is `tuple`, any other type is refused."""
    if isinstance(value, bool):
        return 'bool'
    if isinstance(value, int):
        return 'int'
    if isinstance(value, float):
        return 'float'
    if isinstance(value, str):
        return 'str'
    if isinstance(value, (list, tuple)):
        return 'tuple'
    raise HarnessError('unsupported settings value type %s at %s' % (type(value).__name__, where))


def settings_records(items, status_settings, fileconfig):
    """The records of settings.jsonl (contract 5.2), one per option of `status_settings` (Klipper's grouped dict: sections in the order of
    their first access, options in the order of their first access inside it), in that walk order. `items` is the flat
    `list(access_tracking.items())` taken before the check: `acc` is the index of the (section, option) key in it. `fileconfig` is anything
    with sections() and has_option(section, option): `file` is true when some section S has S.lower() == sec and holds the option."""
    acc = {key: n for n, (key, _) in enumerate(items)}
    by_lower = {}
    for s in fileconfig.sections():
        by_lower.setdefault(s.lower(), []).append(s)
    out = []
    for sec, options in status_settings.items():
        for opt, value in options.items():
            where = '%s.%s' % (sec, opt)
            ty = _setting_type(value, where)
            out.append({'i': len(out), 'sec': sec, 'opt': opt, 'ty': ty, 'val': encode_status(value, where), 'acc': acc[(sec, opt)],
                        'file': any(fileconfig.has_option(s, opt) for s in by_lower.get(sec, ()))})
    return out


def objects_records(items):
    """The records of objects.jsonl (contract 5.2) for `items` = [(name, obj)] in insertion order: `cls` is type(obj).__name__."""
    return [{'i': i, 'name': name, 'cls': type(obj).__name__} for i, (name, obj) in enumerate(items)]


def _caller_label(frame):
    """The `by` of a load_object, load_hit or add_object row (contract 5.3): for the CALLING frame, Type.method when it has `self`, else the
    function's qualified name."""
    if 'self' in frame.f_locals:
        return '%s.%s' % (type(frame.f_locals['self']).__name__, frame.f_code.co_name)
    return getattr(frame.f_code, 'co_qualname', None)


def _value(v):
    """A Python value captured at encode time as JSON holds it: enumeration keys stay strings, buffers become lowercase hex."""
    if isinstance(v, (bytes, bytearray, list, tuple)):
        return bytes(bytearray(v)).hex()
    return v


def link_trapq_guard(ffi, tq, guards):
    """TRAPQ_GUARD: link a zeroed struct move as the predecessor of the head sentinel of the fresh trapq `tq` (root -> head -> tail, as
    trapq_alloc leaves it), with the root's links: node.next = the head, node.prev = the tail sentinel. The guard is kept alive in `guards`
    under the trapq's address. A NULL trapq is left alone; sentinels that are not linked to the root are a HarnessError."""
    addr = int(ffi.cast('uintptr_t', tq))
    if not addr:
        return
    root = ffi.cast('uintptr_t *', tq)
    head, tail = int(root[0]), int(root[1])
    head_node = ffi.cast('uintptr_t *', head)
    if int(head_node[1]) != addr or int(ffi.cast('uintptr_t *', tail)[0]) != addr:
        raise HarnessError('trapq at 0x%x: its sentinels are not linked to its list root' % addr)
    g = ffi.new('uintptr_t[]', _MOVE_SIZE // 8)                 # zero-filled
    g[_MOVE_NODE // 8] = head
    g[_MOVE_NODE // 8 + 1] = tail
    head_node[1] = int(ffi.cast('uintptr_t', g)) + _MOVE_NODE
    guards[addr] = g


def unlink_trapq_guard(ffi, tq, guards):
    """Give the head sentinel of `tq` its list root back as predecessor and drop the guard (before trapq_free, whose list_del of the head
    needs the root there). A trapq without a guard is left alone."""
    addr = int(ffi.cast('uintptr_t', tq))
    if guards.pop(addr, None) is None:
        return
    ffi.cast('uintptr_t *', int(ffi.cast('uintptr_t *', tq)[0]))[1] = addr


class HookedLib:
    """Second layer over tapeproxy.LibProxy (or any object with the lib's functions): charges cost_per_1000_steps_ms for the steps that
    itersolve_generate_steps returns (VTB 6), remembers the file behind each serialqueue_alloc, and keeps the first HarnessError that a
    proxied call raised (Klipper's own except clauses would otherwise swallow it). Given the ffi, it also links the zero guard move before
    the head sentinel of every trapq that trapq_alloc returns, and trapq_free unlinks it before the C free (TRAPQ_GUARD)."""

    def __init__(self, hooks, lib, ffi=None):
        self._hooks = hooks
        self._lib = lib
        self._ffi = ffi
        self._guards = {}               # trapq address -> its guard move (alive until trapq_free)
        self._wrapped = {}

    def __getattr__(self, name):
        if name.startswith('_'):
            raise AttributeError(name)
        w = self._wrapped.get(name)
        if w is None:
            f = getattr(self._lib, name)
            if self._ffi is not None and name in ('trapq_alloc', 'trapq_free'):
                w = self._guarded(name, f)
            elif not callable(f) or name in _RAW or name.endswith('_free'):
                w = f
            else:
                w = self._wrap(name, f)
            self._wrapped[name] = w
        return w

    def _guarded(self, name, f):
        ffi, guards = self._ffi, self._guards
        if name == 'trapq_alloc':
            alloc = self._wrap(name, f)

            def trapq_alloc():
                tq = alloc()
                link_trapq_guard(ffi, tq, guards)
                return tq
            trapq_alloc.__name__ = name
            return trapq_alloc

        def trapq_free(tq):
            unlink_trapq_guard(ffi, tq, guards)
            return f(tq)
        trapq_free.__name__ = name
        return trapq_free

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
    def __init__(self, writer, out_dir=None, channels=()):
        self.writer = writer
        self.out_dir = out_dir
        self.channels = frozenset(c for c in channels if c in CHANNEL_FILES)
        if 'e' in self.channels:                # settings and objects are implied by E, and exist only with it (D27)
            self.channels |= {'cfg', 'obj'}
        else:
            self.channels -= {'cfg', 'obj'}
        if self.channels and out_dir is None:
            raise ValueError('channels %s need an out_dir' % sorted(self.channels))
        self._files = {}                # 'k', 's': the open temporary file; 'e', 'cfg' and 'obj' are held in memory until commit_channels
        self._events = [] if 'e' in self.channels else None      # E records without their `i` (the file index is assigned at commit)
        self._k_n = 0
        self._settings = None           # settings.jsonl records, captured at ConfigValidate.check_unused (install_cfg)
        self._objects = None            # objects.jsonl records, captured at the config_end marker (install_e)
        self._handoff = False           # set by the cmd_default wrapper: the first wrapped handler it calls is the same source line
        self.reactor = None
        self.gline = 0                  # the next GLINE counter value (equals the number of counted source lines so far)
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
        if 'k' in self.channels:
            self.install_k()
        if 's' in self.channels:
            self.install_s()
        if 'e' in self.channels:
            self.install_e()
            self.install_cfg()

    def uninstall(self):
        while self._undo:
            obj, name, orig = self._undo.pop()
            setattr(obj, name, orig)

    # -- channel files ---------------------------------------------------------------------------------------------------------------
    def _open(self, ch):
        """The channel file is held on a descriptor number of 200 or more, so that the descriptors klippy opens (the serialqueue's output
        file is an argument of serialqueue_alloc on the tape) have the same numbers whatever channels are recorded."""
        path = os.path.join(self.out_dir, CHANNEL_FILES[ch]) + '.tmp'
        f = open(path, 'wb')
        try:
            high = fcntl.fcntl(f.fileno(), fcntl.F_DUPFD, 200)
        except OSError:
            self._files[ch] = f
            return
        f.close()
        self._files[ch] = os.fdopen(high, 'wb')

    def close_channels(self):
        for f in self._files.values():
            if not f.closed:
                f.close()

    def discard_channels(self):
        """A run that did not end well leaves no channel file (K, S and E exist only for a run whose M records were written)."""
        self.close_channels()
        for ch in CHANNEL_FILES:
            path = os.path.join(self.out_dir, CHANNEL_FILES[ch]) + '.tmp' if self.out_dir else None
            if path and os.path.lexists(path):
                os.unlink(path)

    def commit_channels(self):
        """Close K and S, write E, settings and objects from memory (one line per record), and rename the temporary files that exist to
        k.jsonl, s.jsonl, e.jsonl, settings.jsonl and objects.jsonl. A snapshot that was never taken (a run that did not get there) writes
        nothing."""
        self.close_channels()
        if self._events is not None:
            self._write_lines('e', ({'i': i, **rec} for i, rec in enumerate(self._events)))
        if self._settings is not None and 'cfg' in self.channels:
            self._write_lines('cfg', self._settings)
        if self._objects is not None and 'obj' in self.channels:
            self._write_lines('obj', self._objects)
        for ch in self.channels:
            path = os.path.join(self.out_dir, CHANNEL_FILES[ch])
            if os.path.lexists(path + '.tmp'):
                os.replace(path + '.tmp', path)

    def _write_lines(self, ch, records):
        with open(os.path.join(self.out_dir, CHANNEL_FILES[ch]) + '.tmp', 'wb') as f:
            for rec in records:
                f.write((_dumps(rec) + '\n').encode('ascii'))

    # -- channel K -------------------------------------------------------------------------------------------------------------------
    def install_k(self):
        """An output handler on every GCodeDispatch (file input registers none, gcode.py:383-386): K record {i, g, text}; g is the counter of
        the line most recently entered (-1 before the first), the text is the string given to respond_raw, unmodified."""
        import gcode
        orig = gcode.GCodeDispatch.__init__
        hooks = self
        self._open('k')

        def k_output(msg):
            hooks._files['k'].write((_dumps({'i': hooks._k_n, 'g': hooks.gline - 1, 'text': msg}) + '\n').encode('ascii'))
            hooks._k_n += 1
        k_output.kc_harness = True

        def __init__(self, printer):
            orig(self, printer)
            self.register_output_handler(k_output)

        self._patch(gcode.GCodeDispatch, '__init__', __init__)

    # -- channel S -------------------------------------------------------------------------------------------------------------------
    def install_s(self):
        """The record itself is written by _end (called from the dispatch-site wrapper); this only opens the file."""
        self._open('s')

    def _status(self, printer):
        """(status {object: V}, pt, cpos, cfg) of the printer now; every get_status runs with the tape muted (motion_report.get_status calls
        trapq_extract_old, a function that is not replayable, once eventtime passes next_status_time)."""
        eventtime = printer.get_reactor().monotonic()
        status, hashed = {}, {}
        with self.writer.suspended():
            for name, obj in list(printer.objects.items()):
                get_status = getattr(obj, 'get_status', None)
                if get_status is None:
                    continue
                try:
                    st = get_status(eventtime)
                except Exception as e:
                    raise HarnessError('get_status of %s raised %s: %s' % (name, type(e).__name__, e))
                if name in _HASHED_STATUS:
                    hashed[name] = encode_status(st, name)
                else:
                    status[name] = encode_status(st, name)
            toolhead = printer.objects.get('toolhead')
            pt = None if toolhead is None else encode_status(toolhead.print_time, 'toolhead.print_time')
            cpos = None if toolhead is None else encode_status(list(toolhead.commanded_pos), 'toolhead.commanded_pos')
        cfg = hashlib.sha256(_dumps([hashed.get(n) for n in _HASHED_STATUS], sort_keys=True).encode('ascii')).hexdigest()
        return status, pt, cpos, cfg

    def _write_s(self, i, cmd, gcode):
        try:
            status, pt, cpos, cfg = self._status(gcode.printer)
        except HarnessError as e:
            if self.harness_error is None:
                self.harness_error = e
            raise
        rec = {'i': i, 'cmd': cmd.upper(), 'status': status, 'pt': pt, 'cpos': cpos, 'cfg': cfg}
        self._files['s'].write((_dumps(rec) + '\n').encode('ascii'))

    # -- channel E -------------------------------------------------------------------------------------------------------------------
    def install_e(self):
        import klippy
        import reactor
        hooks = self
        events = self._events

        def wake(t):
            return {'f': float(t).hex()}

        orig_load = klippy.Printer.load_object

        def load_object(self, config, section, *rest, **kw):
            by = _caller_label(sys._getframe(1))
            if section in self.objects:                 # the early return of klippy.py:91-92
                events.append({'ev': 'load_hit', 'name': section, 'by': by})
                return orig_load(self, config, section, *rest, **kw)
            rec = {'ev': 'load_object', 'name': section, 'module': section.split()[0], 'by': by}
            events.append(rec)          # before the call: the order is the order the loads begin in
            ok = False
            try:
                res = orig_load(self, config, section, *rest, **kw)
                ok = section in self.objects
                return res
            finally:
                if not ok:              # a module that does not exist (the caller passed a default) or a failing constructor loads nothing
                    for k in range(len(events) - 1, -1, -1):
                        if events[k] is rec:
                            del events[k]
                            break

        orig_add = klippy.Printer.add_object

        def add_object(self, name, obj):
            by = _caller_label(sys._getframe(1))
            res = orig_add(self, name, obj)
            events.append({'ev': 'add_object', 'name': name, 'by': by})        # after the call returned: a refused duplicate leaves no row
            return res

        orig_reg, orig_unreg, orig_upd = reactor.SelectReactor.register_timer, reactor.SelectReactor.unregister_timer, reactor.SelectReactor.update_timer

        def register_timer(self, callback, *rest, **kw):
            t = orig_reg(self, callback, *rest, **kw)
            if not _harness(callback):
                events.append({'ev': 'timer', 'op': 'register', 'owner': label(callback), 'wake': wake(t.waketime)})
            return t

        def unregister_timer(self, timer_handler):
            res = orig_unreg(self, timer_handler)
            if not _harness(timer_handler.callback):
                events.append({'ev': 'timer', 'op': 'unregister', 'owner': label(timer_handler.callback), 'wake': wake(_REACTOR_NEVER)})
            return res

        def update_timer(self, timer_handler, waketime):
            if not _harness(timer_handler.callback):
                events.append({'ev': 'timer', 'op': 'update', 'owner': label(timer_handler.callback), 'wake': wake(waketime)})
            return orig_upd(self, timer_handler, waketime)

        orig_handler, orig_send, orig_shutdown = klippy.Printer.register_event_handler, klippy.Printer.send_event, klippy.Printer.invoke_shutdown

        def invoking(event, cb):
            def invoke(*args, **kw):
                events.append({'ev': 'invoke', 'event': event, 'owner': label(cb)})      # immediately before the handler runs
                return cb(*args, **kw)
            invoke.kc_orig = getattr(cb, 'kc_orig', cb)         # label() and the send_event list name the handler, not this closure
            return invoke

        def register_event_handler(self, event, callback):
            if not _harness(callback):
                events.append({'ev': 'event_handler', 'event': event, 'owner': label(callback)})
                if event in _INVOKE_EVENTS:
                    callback = invoking(event, callback)
            return orig_handler(self, event, callback)

        def send_event(self, event, *params):
            events.append({'ev': 'send_event', 'event': event,
                           'handlers': [label(cb) for cb in self.event_handlers.get(event, []) if not _harness(cb)]})
            return orig_send(self, event, *params)

        def invoke_shutdown(self, msg, details={}):
            if not self.in_shutdown_state:
                events.append({'ev': 'shutdown', 'msg': msg})
            return orig_shutdown(self, msg, details)

        orig_connect = klippy.Printer._connect

        def _connect(self, eventtime):
            res = orig_connect(self, eventtime)
            if self.state_message is klippy.message_ready:      # the klippy:ready loop returned with the state still ready: the marker
                events.append({'ev': 'config_end', 'k': hooks._k_n})
                hooks._objects = objects_records(list(self.objects.items()))
            return res

        self._patch(klippy.Printer, 'load_object', load_object)
        self._patch(klippy.Printer, 'add_object', add_object)
        self._patch(klippy.Printer, '_connect', _connect)
        self._patch(reactor.SelectReactor, 'register_timer', register_timer)
        self._patch(reactor.SelectReactor, 'unregister_timer', unregister_timer)
        self._patch(reactor.SelectReactor, 'update_timer', update_timer)
        self._patch(klippy.Printer, 'register_event_handler', register_event_handler)
        self._patch(klippy.Printer, 'send_event', send_event)
        self._patch(klippy.Printer, 'invoke_shutdown', invoke_shutdown)

    # -- channel cfg (settings.jsonl) ---------------------------------------------------------------------------------------------------
    def install_cfg(self):
        """The settings snapshot (contract 5.2): the flat tracker is copied before ConfigValidate.check_unused, the records are built from the
        grouped dict it leaves in status_settings, and only when the check returned (an exception goes on to Klipper and no snapshot exists)."""
        import configfile
        orig = configfile.ConfigValidate.check_unused
        hooks = self

        def check_unused(self, fileconfig):
            items = list(self.access_tracking.items())
            res = orig(self, fileconfig)
            try:
                hooks._settings = settings_records(items, self.status_settings, fileconfig)
            except HarnessError as e:                   # Klipper would turn it into "Internal error during connect": keep the real cause
                if hooks.harness_error is None:
                    hooks.harness_error = e
                raise
            return res

        self._patch(configfile.ConfigValidate, 'check_unused', check_unused)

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
                hl = cache['lib'] = HookedLib(self, lib, ffi)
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

    def _begin(self, gcode, gcmd):
        """VTB 6 charge, GLINE counter and tape event for one source line. Returns the token _end needs, or None for the handler that a
        cmd_default invocation hands its own line to (M117, M118 and M23 lines whose text starts with a digit): the line was counted by
        cmd_default already, so one source line is one GLINE, one S record and one cost charge."""
        if self._handoff:
            self._handoff = False
            return None
        vr = self.reactor
        if vr is not None and vr.cost_ms:
            vr.now = vr.now + vr.cost_ms / 1000.0                 # VTB 6: once per counted line, before the handler runs
        i = self.gline
        self.gline += 1
        self.writer.event('GLINE', self.now(), i=i)
        return i, (gcmd.get_command().split() or [''])[0], gcode

    def _end(self, token):
        """The S record of a counted line, written in a finally after its handler returned or raised (nested macro lines finish first)."""
        if token is not None and 's' in self._files:
            self._write_s(*token)

    def install_gcode(self):
        import gcode
        gd = gcode.GCodeDispatch
        orig_register, orig_default = gd.register_command, gd.cmd_default
        hooks = self

        def wrap(func, dispatch):
            if func is None or getattr(func, 'kc_wrapped', False):
                return func                                       # a handler that Klipper re-registers (rename_existing) is wrapped once

            @functools.wraps(func)
            def wrapper(gcmd):
                token = hooks._begin(dispatch, gcmd)
                try:
                    return func(gcmd)
                finally:
                    hooks._end(token)
            wrapper.kc_wrapped = True
            wrapper.kc_orig = func
            return wrapper

        def register_command(self, cmd, func, when_not_ready=False, desc=None):
            result = orig_register(self, cmd, wrap(func, self), when_not_ready, desc)
            if func is not None:
                stored = self.ready_gcode_handlers.get(cmd)       # an extended command is stored as a lambda around the wrapper: mark it too
                if stored is not None and not getattr(stored, 'kc_wrapped', False):
                    stored.kc_wrapped = True
                    stored.kc_orig = func
            ev = hooks._events
            if ev is not None and not _harness(func):
                if func is None:                                  # unregister: the owner is the handler that was removed
                    ev.append({'ev': 'gcode_cmd', 'op': 'unregister', 'cmd': cmd, 'owner': None if result is None else label(result)})
                else:
                    ev.append({'ev': 'gcode_cmd', 'op': 'register', 'cmd': cmd, 'owner': label(func)})
            return result

        def cmd_default(self, gcmd):
            token = hooks._begin(self, gcmd)
            hooks._handoff = token is not None
            try:
                return orig_default(self, gcmd)
            finally:
                hooks._handoff = False
                hooks._end(token)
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
