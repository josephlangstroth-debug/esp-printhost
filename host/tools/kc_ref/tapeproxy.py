# SPDX-License-Identifier: GPL-3.0-only
# Tape proxy: a stand-in for the cffi library that chelper.get_ffi() returns. Every call into Klipper's C helper that the core must
# reproduce is written to tape T (contract 4.1) before the call's result goes back to Python. Imports nothing from Klipper: the caller
# hands in the chelper module. Runs inside the noble sandbox (it needs cffi types), never on the laptop.
#
#   FUNCS                      the 49 functions of the contract 4.1 table in table order (the KCP1 opcode is the position)
#   HarnessError               the proxy cannot describe a call faithfully (the launcher maps it to exit 3)
#   HandleTable.new/.ref       "<struct>:<k>" labels for object addresses
#   TapeWriter(path, scenario, dict_sha256)   .row() .event() .flush() .close() .suspended()
#   LibProxy(ffi, lib, writer, clock)         the logging stand-in for lib
#   install(chelper_module, writer, clock)    replaces chelper_module.get_ffi
#
# Encoding is chosen by the declared C type (ffi.typeof(fn).args / .result), see contract 4.1:
#   integers -> JSON integer; char -> ord; double -> float.hex() string; struct X * -> "X:<k>" or null; uint8_t*/uint32_t*/double* with a
#   length argument -> list; struct X ** -> list of handles; char* and struct pull_* -> {"buf": capacity}.
# Not logged (the raw cffi function is returned): free, every *_free, get_monotonic, set_python_logging_callback, and the ffi.gc
# destructor serialqueue_free_commandqueue. A function outside FUNCS is logged by name and then called (replay exits 3 on it).
import contextlib
import json
import platform
import threading

KLIPPER_COMMIT = '2817b348e23c779b68ae5f27f2b9b9af8cfcf0da'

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

# handed back raw, never logged (F2 2.5: the poc SKIP set, plus the logging callback and every *_free)
_UNLOGGED = frozenset(('free', 'get_monotonic', 'set_python_logging_callback', 'serialqueue_free_commandqueue'))


class HarnessError(Exception):
    pass


class _NoRet:
    """Marks a void call: the row has no "r" key."""
    def __repr__(self):
        return 'NO_RET'


NO_RET = _NoRet()


def hexfloat(x):
    """The canonical text of a double on the tape (CPython float.hex(): 0x1.8000000000000p+1, inf, nan)."""
    return float(x).hex()


def _dumps(obj):
    return json.dumps(obj, separators=(',', ':'), ensure_ascii=True)


class HandleTable:
    """Labels for the C objects of one tape: "<struct name>:<k>", k = 0-based order of first appearance per struct name."""

    def __init__(self):
        self._label = {}
        self._count = {}

    def _make(self, kind, addr):
        k = self._count.get(kind, 0)
        self._count[kind] = k + 1
        label = '%s:%d' % (kind, k)
        self._label[(kind, addr)] = label
        return label

    def new(self, kind, addr):
        """A returned handle. An address already in the table would alias two objects (a freed object's address reused): HarnessError."""
        if (kind, addr) in self._label:
            raise HarnessError('%s at 0x%x was returned twice (address reuse after a free aliases two handles)' % (kind, addr))
        return self._make(kind, addr)

    def ref(self, kind, addr):
        """A handle passed as an argument; one never seen before is created."""
        label = self._label.get((kind, addr))
        return label if label is not None else self._make(kind, addr)


class TapeWriter:
    """Tape T of contract 4.1: the header line, then rows numbered from 0."""

    def __init__(self, path, scenario, dict_sha256):
        self._f = open(path, 'wb')
        self._lock = threading.Lock()
        self._n = 0
        self._muted = 0
        header = {'tape': 1, 'klipper': KLIPPER_COMMIT, 'scenario': scenario, 'python': platform.python_version(),
                  'dict_sha256': dict_sha256}
        self._f.write((_dumps(header) + '\n').encode('ascii'))

    @property
    def muted(self):
        return self._muted > 0

    @contextlib.contextmanager
    def suspended(self):
        """Inside the block the proxy calls the raw lib and writes no row (status queries that call non-replayable functions)."""
        self._muted += 1
        try:
            yield
        finally:
            self._muted -= 1

    def _write(self, fields):
        with self._lock:
            obj = {'n': self._n}
            obj.update(fields)
            self._f.write((_dumps(obj) + '\n').encode('ascii'))
            self._n += 1

    def row(self, fn, args, ret, t):
        """A call row. ret is NO_RET for a void function; t is the virtual clock as a float."""
        fields = {'t': hexfloat(t), 'fn': fn, 'a': args}
        if ret is not NO_RET:
            fields['r'] = ret
        self._write(fields)

    def event(self, ev, t, **kw):
        fields = {'t': hexfloat(t), 'ev': ev}
        fields.update(kw)
        self._write(fields)

    def flush(self):
        with self._lock:
            self._f.flush()

    def close(self):
        with self._lock:
            if not self._f.closed:
                self._f.close()


def _is_int_type(ct):
    return ct.kind == 'primitive' and ct.cname == 'int'


class LibProxy:
    """Logging stand-in for the cffi lib object; attribute access returns a wrapper per C function."""

    def __init__(self, ffi, lib, writer, clock):
        self._ffi = ffi
        self._lib = lib
        self._writer = writer
        self._clock = clock
        self._handles = HandleTable()
        self._wrapped = {}

    def __getattr__(self, name):
        if name.startswith('_'):
            raise AttributeError(name)
        w = self._wrapped.get(name)
        if w is None:
            raw = getattr(self._lib, name)
            if name in _UNLOGGED or name.endswith('_free') or not callable(raw):
                w = raw
            else:
                w = self._make_wrapper(name, raw)
            self._wrapped[name] = w
        return w

    # -- encoding by declared type ------------------------------------------------------------------------------------------------
    def _addr(self, value):
        return int(self._ffi.cast('uintptr_t', value))

    def _struct_kind(self, ct):
        """Struct name of a "struct X *" type, else None."""
        if ct.kind == 'pointer' and ct.item.kind == 'struct':
            return ct.item.cname.replace('struct ', '', 1)
        return None

    def _scalar(self, ct, value):
        if ct.cname in ('double', 'float'):
            return hexfloat(value)
        if ct.cname == 'char':
            return value if isinstance(value, int) else ord(value)
        return int(value)

    def _length(self, types, values, i):
        """Length of the array argument i: the nearest int argument after it, else the nearest one before it."""
        for j in list(range(i + 1, len(types))) + list(range(i - 1, -1, -1)):
            if _is_int_type(types[j]):
                return int(values[j])
        raise HarnessError('no length argument for argument %d' % i)

    def _items(self, value, n):
        if isinstance(value, (list, tuple, bytes, bytearray)):
            return list(value)[:n]
        return [value[k] for k in range(n)]

    def _handle(self, kind, value, make):
        if value is None:
            return None
        addr = self._addr(value)
        return None if addr == 0 else make(kind, addr)

    def _arg(self, types, values, i):
        ct, value = types[i], values[i]
        if ct.kind == 'primitive':
            return self._scalar(ct, value)
        kind = self._struct_kind(ct)
        if kind is not None:
            if kind.startswith('pull_'):
                return {'buf': self._cap(types, values, i)}
            return self._handle(kind, value, self._handles.ref)
        if ct.kind == 'pointer':
            item = ct.item
            if item.kind == 'primitive':
                if item.cname == 'char':
                    return {'buf': self._cap(types, values, i)}
                n = self._length(types, values, i)
                return [self._scalar(item, v) for v in self._items(value, n)]
            ikind = self._struct_kind(item)
            if ikind is not None:
                n = self._length(types, values, i)
                return [self._handle(ikind, v, self._handles.ref) for v in self._items(value, n)]
        raise HarnessError('cannot encode argument %d of type %s' % (i, ct.cname))

    def _cap(self, types, values, i):
        """Capacity of an output buffer: the nearest int argument after it (len, max), else 1."""
        for j in range(i + 1, len(types)):
            if _is_int_type(types[j]):
                return int(values[j])
        return 1

    def _ret(self, ct, value):
        if ct.kind == 'void':
            return NO_RET
        if ct.kind == 'primitive':
            return self._scalar(ct, value)
        kind = self._struct_kind(ct)
        if kind is not None:
            return self._handle(kind, value, self._handles.new)
        raise HarnessError('cannot encode a return value of type %s' % ct.cname)

    def _make_wrapper(self, name, raw):
        ct = self._ffi.typeof(raw)
        types = list(ct.args)
        rtype = ct.result
        writer = self._writer
        clock = self._clock

        def wrapper(*args):
            if writer.muted:
                return raw(*args)
            if len(args) != len(types):
                return raw(*args)  # cffi reports the TypeError
            t = clock()
            enc = [self._arg(types, args, i) for i in range(len(types))]
            res = raw(*args)
            writer.row(name, enc, self._ret(rtype, res), t)
            return res

        wrapper.__name__ = name
        return wrapper


def install(chelper_module, writer, clock):
    """Replace chelper_module.get_ffi so that it returns (ffi, LibProxy). Idempotent: a second call swaps the writer, never stacks."""
    orig = getattr(chelper_module.get_ffi, 'kc_orig', chelper_module.get_ffi)
    cache = {}

    def get_ffi():
        ffi, lib = orig()
        p = cache.get('p')
        if p is None or p._lib is not lib:
            p = cache['p'] = LibProxy(ffi, lib, writer, clock)
        return ffi, p

    get_ffi.kc_orig = orig
    chelper_module.get_ffi = get_ffi
    return get_ffi
