# F2 proof-of-concept launcher: virtual-time reference run of unmodified klippy (no Klipper file edited).
# env: KCREF_KLIPPY (klippy dir), KCREF_CFG, KCREF_OUT (prefix), KCREF_FEED (gcode file), KCREF_DICT, KCREF_RPIDICT,
#      KCREF_R2F (seconds after ready of first chunk, default 5.0), KCREF_GAP (seconds between lines; 0 = one chunk)
import sys, os, math, select, json, time, atexit
KDIR = os.environ['KCREF_KLIPPY']
sys.path.insert(0, KDIR)
import chelper, reactor, klippy, serialhdl

OUT = os.environ['KCREF_OUT']
FEED = open(os.environ['KCREF_FEED'], 'rb').read()
R2F = float(os.environ.get('KCREF_R2F', '5.0'))
GAP = float(os.environ.get('KCREF_GAP', '0'))

class Tape:
    def __init__(self):
        self.rows = []; self.cqid = {}; self.counts = {}
    def add(self, *row):
        self.rows.append(row)
tape = Tape()

# ---------------- ffi proxy ----------------
SKIP = {'get_monotonic', 'free', 'serialqueue_free', 'serialqueue_free_commandqueue', 'stepcompress_free',
        'trapq_free', 'steppersync_free', 'extruder_stepper_free'}
class LibProxy:
    def __init__(self, ffi, lib):
        self._ffi = ffi; self._lib = lib; self._w = {}
    def _key(self, x):
        t = type(x).__name__
        if 'CData' in t:
            try: return 'p%x' % int(self._ffi.cast('uintptr_t', x))
            except Exception: return 'cdata'
        if isinstance(x, float): return x.hex()
        if isinstance(x, (list, bytes, bytearray)): return list(x) if not isinstance(x, list) else [int(v) for v in x]
        return x
    def __getattr__(self, name):
        if name in self._w: return self._w[name]
        f = getattr(self._lib, name)
        if name in SKIP or not callable(f):
            self._w[name] = f; return f
        ffi = self._ffi; me = self
        def w(*a):
            tape.counts[name] = tape.counts.get(name, 0) + 1
            if name == 'serialqueue_send':
                sq, cq, cmd, ln, minc, reqc, nid = a
                tape.add('serialqueue_send', tape.cqid.get(me._key(cq), 'q?'), bytes(bytearray(cmd)).hex(), minc, reqc, nid)
            elif name in ('steppersync_flush', 'steppersync_set_time', 'stepcompress_queue_msg', 'stepcompress_queue_mq_msg',
                          'trapq_append', 'trapq_finalize_moves', 'itersolve_generate_steps', 'itersolve_set_position',
                          'stepcompress_reset', 'stepcompress_set_last_position', 'extruder_set_pressure_advance',
                          'serialqueue_set_clock_est', 'trapq_set_position'):
                tape.add(name, *[me._key(x) for x in a[1:] if True] if name == 'steppersync_flush' else [me._key(x) for x in a])
            r = f(*a)
            if name == 'serialqueue_alloc_commandqueue':
                tape.cqid[me._key(r)] = 'q%d' % len(tape.cqid)
            return r
        self._w[name] = w
        return w
_proxy = {}
_orig_get_ffi = chelper.get_ffi
def get_ffi():
    ffi, lib = _orig_get_ffi()
    if 'p' not in _proxy: _proxy['p'] = LibProxy(ffi, lib)
    return ffi, _proxy['p']
chelper.get_ffi = get_ffi

# ---------------- virtual reactor ----------------
rfd, wfd = os.pipe()
state = {'ready_t0': None, 'sent': 0, 'eof': False}

class VPoll:
    def __init__(self, vr):
        self.vr = vr; self.p = select.poll()
    def register(self, fh, flags=None): self.p.register(fh, flags) if flags is not None else self.p.register(fh)
    def unregister(self, fh): self.p.unregister(fh)
    def modify(self, fh, flags): self.p.modify(fh, flags)
    def _next_feed(self):
        t0 = state['ready_t0']
        if t0 is None or state['eof']: return None
        return t0 + R2F + state['sent'] * GAP
    def _inject(self):
        if GAP == 0:
            os.write(wfd, FEED); os.close(wfd); state['eof'] = True
        else:
            lines = FEED.splitlines(True)
            os.write(wfd, lines[state['sent']]); state['sent'] += 1
            if state['sent'] >= len(lines): os.close(wfd); state['eof'] = True
    def poll(self, ms):
        vr = self.vr
        r = self.p.poll(0)
        if r or ms <= 0: return r
        end = vr.now + ms / 1000.0
        nf = self._next_feed()
        if nf is not None and nf <= end:
            vr.now = max(vr.now, nf)
            self._inject()
            return self.p.poll(0)
        vr.now = end
        return []

class VirtualReactor(reactor.PollReactor):
    def __init__(self, gc_checking=False):
        reactor.PollReactor.__init__(self, gc_checking)
        self.now = 0.0
        self.monotonic = lambda: self.now
        self._poll = VPoll(self)
VR = {}
class _VR(VirtualReactor):
    def __init__(self, gc_checking=False):
        VirtualReactor.__init__(self, gc_checking); VR['r'] = self
reactor.Reactor = _VR

# ---------------- python-side encode tape (original python ints, before VLQ) ----------------
import msgproto
ENC = []
_oe = msgproto.MessageFormat.encode
def _enc(self, params):
    out = _oe(self, params); ENC.append((self.name, [p if isinstance(p, int) else repr(p) for p in params], bytes(bytearray(out)).hex())); return out
msgproto.MessageFormat.encode = _enc
_oebn = msgproto.MessageFormat.encode_by_name
def _enc_bn(self, **params):
    out = _oebn(self, **params); ENC.append((self.name, [params[n] if isinstance(params[n], int) else repr(params[n]) for n, t in self.param_names], bytes(bytearray(out)).hex())); return out
msgproto.MessageFormat.encode_by_name = _enc_bn

# ---------------- cost knob (virtual cpu seconds charged per dispatched G-code command) ----------------
COST = float(os.environ.get('KCREF_COST_MS', '0')) / 1000.0
if COST:
    import gcode
    _orig_gc_init = gcode.GCodeCommand.__init__
    def _gc_init(self, *a, **k):
        VR['r'].now += COST
        return _orig_gc_init(self, *a, **k)
    gcode.GCodeCommand.__init__ = _gc_init

# ---------------- ready marker, drain barrier ----------------
_orig_set_state = klippy.Printer._set_state
def _set_state(self, msg):
    if msg == klippy.message_ready and state['ready_t0'] is None:
        state['ready_t0'] = VR['r'].now
        tape.add('READY', len(tape.rows))
    return _orig_set_state(self, msg)
klippy.Printer._set_state = _set_state

_orig_disc = serialhdl.SerialReader.disconnect
def disconnect(self):
    if self.serialqueue is not None:
        waited = 0
        while waited < 5000:
            self.ffi_lib.serialqueue_get_stats(self.serialqueue, self.stats_buf, len(self.stats_buf))
            s = self.ffi_main.string(self.stats_buf).decode()
            kv = dict(x.split('=') for x in s.split())
            if kv['ready_bytes'] == '0' and kv['upcoming_bytes'] == '0': break
            time.sleep(0.001); waited += 1
        tape.add('DRAIN', self.warn_prefix or 'mcu', waited, s)
    return _orig_disc(self)
serialhdl.SerialReader.disconnect = disconnect

def dump():
    with open(OUT + '.tape', 'w') as f:
        for row in tape.rows: f.write(json.dumps(row, default=str) + '\n')
    with open(OUT + '.enc', 'w') as f:
        for row in ENC: f.write(json.dumps(row) + '\n')
    with open(OUT + '.counts', 'w') as f: json.dump(tape.counts, f, indent=0, sort_keys=True)
    import resource
    ru = resource.getrusage(resource.RUSAGE_SELF)
    with open(OUT + '.vtime', 'w') as f: f.write('virtual_end=%.3f ready_t0=%s maxrss_kb=%d user=%.2f sys=%.2f\n' % (VR['r'].now, state['ready_t0'], ru.ru_maxrss, ru.ru_utime, ru.ru_stime))
atexit.register(dump)

sys.argv = ['klippy.py', os.environ['KCREF_CFG'], '-i', '/proc/self/fd/%d' % rfd, '-o', OUT + '.serial',
            '-d', os.environ['KCREF_DICT'], '-d', 'rpi=' + os.environ['KCREF_RPIDICT'], '-v', '-l', OUT + '.log']
klippy.main()
