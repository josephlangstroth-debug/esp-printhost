#!/usr/bin/env python3
# g3_trace.py: run a G3 trace script through Klipper's REAL klippy/reactor.py (unmodified) on a virtual clock.
#   python g3_trace.py --klippy <dir holding reactor.py and util.py> [--fakepipe 0|1] [--reactor-class DIR:MODULE:CLASS] script.trace > script.out
# Needs: CPython 3.12 + greenlet 3.0.3 (the s2u venv). No cffi, no c_helper.so, no real fds (with --fakepipe 1).
# What is stubbed: module `chelper` (reactor.py imports it for get_monotonic only), the poll object, the async pipe
# (fake fds), reactor._sys_pause (reactor.py:202 sleeps for real). Everything else in reactor.py runs as shipped.
# --reactor-class: the harness reactor subclasses CLASS (module MODULE found in DIR, built with gc_checking=False) instead of
# reactor.PollReactor, and the virtual clock is that reactor's own `now` attribute. The poll object stays the harness FakePoll. A class that
# defines _sys_pause or _setup_async_callbacks (an attribute that is not the one of reactor.SelectReactor) keeps its own; --fakepipe then
# applies only when the class does not define _setup_async_callbacks.
import sys, os, types, math, select, struct, argparse, importlib
sys.dont_write_bytecode = True

ap = argparse.ArgumentParser()
ap.add_argument('--klippy', required=True)
ap.add_argument('--fakepipe', type=int, default=1)
ap.add_argument('--reactor-class', default=None)
ap.add_argument('script')
args = ap.parse_args()

# ---- stub chelper before reactor.py is imported (reactor.py:7-8: import chelper, util)
_clock_cell = [None]
_chelper = types.ModuleType('chelper')
_chelper.get_ffi = lambda: (None, types.SimpleNamespace(get_monotonic=lambda: _clock_cell[0].now))
sys.modules['chelper'] = _chelper
sys.path.insert(0, args.klippy)
import reactor  # the real file

NOW, NEVER = reactor._NOW, reactor._NEVER

def bits(x):
    return '%016x' % struct.unpack('<Q', struct.pack('<d', float(x)))[0]

class VClock:
    def __init__(self, t0):
        self.now = t0
    def monotonic(self):
        return self.now

class TraceError(Exception):
    pass

class Out:
    def __init__(self, vt):
        self.vt, self.seq, self.lines = vt, 0, []
    def emit(self, text):
        self.seq += 1
        self.lines.append('%04d %s %.9f | %s' % (self.seq, bits(self.vt.now), self.vt.now, text))

class FakePoll:
    def __init__(self, R):
        self.R, self.n = R, 0
    def register(self, *a): pass
    def unregister(self, *a): pass
    def modify(self, *a): pass
    def poll(self, ms):
        R = self.R
        self.n += 1
        R.tr.emit('POLL #%d ms=%d' % (self.n, ms))
        injected = False
        for fn in R.injections.pop(self.n, []):
            fn()
            injected = True            # an injection ends the sleep at once: no time advance in this poll
        if self.n >= R.maxpoll:
            R.tr.emit('LIMIT maxpoll')
            R.end()
        if not injected:
            R.vt.now = R.vt.now + ms / 1000.      # VTB rule (a): idle advances by the millisecond-rounded timeout
        ev = []
        if not R._async_queue.empty():
            ev.append((R._pipe_fds[0], select.POLLIN))
        for fdnum in R.pending_fd:                  # scripted data arrival; a closed fd is never reported
            if fdnum in R._fds:
                ev.append((fdnum, select.POLLIN))
        R.pending_fd = []
        return ev

class RClock:
    """The clock of a --reactor-class run: `now` is the attribute `now` of the reactor (bound right after its construction)."""
    def __init__(self, t0):
        self.t0, self.R = t0, None
    @property
    def now(self):
        return self.t0 if self.R is None else self.R.now
    @now.setter
    def now(self, v):
        self.R.now = v
    def monotonic(self):
        return self.now
    def bind(self, R):
        self.R = R
        R.now = self.t0

def load_reactor_class(spec):
    parts = spec.split(':')
    if len(parts) != 3 or not all(parts):
        raise SystemExit('g3_trace.py: --reactor-class needs DIR:MODULE:CLASS, got %r' % spec)
    sys.path.append(os.path.abspath(parts[0]))      # after the Klipper directory: the module never shadows reactor.py or util.py
    return getattr(importlib.import_module(parts[1]), parts[2])

BASE = load_reactor_class(args.reactor_class) if args.reactor_class else reactor.PollReactor

def own(name):
    """A reactor-class run keeps a method the class defines itself (every PollReactor subclass inherits both names from SelectReactor)."""
    return args.reactor_class is not None and getattr(BASE, name) is not getattr(reactor.SelectReactor, name)

def _init(self, vt, tr, fakepipe):
    BASE.__init__(self, gc_checking=False)
    self.vt, self.tr, self.fakepipe = vt, tr, fakepipe
    if args.reactor_class:
        vt.bind(self)
    else:
        self.monotonic = vt.monotonic
    self._poll = FakePoll(self)
    self.injections, self.maxpoll, self.pending_fd = {}, 10000, []

def _setup_async_callbacks(self):
    if self.fakepipe:
        self._pipe_fds = (-2, -3)          # os.read/os.write on these raise OSError, which reactor.py catches
        self.register_fd(self._pipe_fds[0], self._got_pipe_signal)
    else:
        reactor.PollReactor._setup_async_callbacks(self)

def _sys_pause(self, waketime):             # reactor.py:202-207 minus time.sleep
    delay = waketime - self.monotonic()
    if delay > 0.:
        self.vt.now = self.vt.now + delay
    return self.monotonic()

_methods = {'__init__': _init}
if not own('_setup_async_callbacks'):
    _methods['_setup_async_callbacks'] = _setup_async_callbacks
if not own('_sys_pause'):
    _methods['_sys_pause'] = _sys_pause
VirtualReactor = type('VirtualReactor', (BASE,), _methods)

# ---- script parsing
def parse(path):
    setup, bodies, cur = [], {}, None
    for raw in open(path):
        line = raw.strip()
        if not line or line.startswith('#'):
            continue
        tok = line.split()
        if tok[0] == 'body':
            cur = bodies.setdefault(tok[1], [])
        elif tok[0] == 'end_body':
            cur = None
        elif cur is not None:
            cur.append(tok)
        else:
            setup.append(tok)
    return setup, bodies

def main():
    setup, bodies = parse(args.script)
    t0 = 0.0
    for tok in setup:
        if tok[0] == 'clock':
            t0 = float(tok[1])
    vt = RClock(t0) if args.reactor_class else VClock(t0); _clock_cell[0] = vt
    tr = Out(vt)
    R = VirtualReactor(vt, tr, args.fakepipe)
    timers, comps, mutexes, labels, unregd = {}, {}, {}, {}, set()

    def tval(s, t):
        if s == 'now': return NOW
        if s == 'never': return NEVER
        if s.startswith('m+'): return R.monotonic() + float(s[2:])
        if s.startswith('+'): return t + float(s[1:])
        if s.startswith('@'): return float(s[1:])
        raise ValueError('bad time ' + s)

    def val(s):
        return int(s) if s.lstrip('-').isdigit() else s

    def show(v):
        return 'None' if v is None else str(v)

    def run_body(who, bname, ev, kind):
        is_timer = (kind == 'timer')
        t, ret, result = ev, NEVER, None
        tr.emit('FIRE %s body=%s ev=%s' % (who, bname, bits(ev)))
        for op in bodies[bname]:
            k = op[0]
            if k in ('pause', 'lock', 'wait') and len(R._all_greenlets) >= 16:
                # a self-re-arming timer that blocks starts a new fiber every pass: stop the run (both sides do the same)
                tr.emit('CAPPED %s' % who)
                R.end()
                break
            if k == 'log':
                tr.emit('LOG %s %s' % (who, ' '.join(op[1:])))
            elif k == 'pause':
                w = tval(op[1], t)
                tr.emit('PAUSE %s until=%s' % (who, bits(w)))
                t = R.pause(w)
                tr.emit('PAUSERET %s ret=%s' % (who, bits(t)))
            elif k == 'lock':
                tr.emit('LOCK %s %s locked=%d' % (who, op[1], mutexes[op[1]].test()))
                mutexes[op[1]].lock()
                tr.emit('GOT %s %s' % (who, op[1]))
            elif k == 'unlock':
                mutexes[op[1]].unlock()
                tr.emit('UNLOCK %s %s locked=%d' % (who, op[1], mutexes[op[1]].test()))
            elif k == 'wait':
                w = tval(op[2], t)
                dflt = val(op[3]) if len(op) > 3 else None
                tr.emit('WAIT %s %s until=%s' % (who, op[1], bits(w)))
                r = comps[op[1]].wait(w, dflt)
                tr.emit('WAITRET %s %s res=%s' % (who, op[1], show(r)))
            elif k == 'complete':
                tr.emit('COMPLETE %s %s val=%s' % (who, op[1], op[2]))
                comps[op[1]].complete(val(op[2]))
            elif k == 'regtimer':
                w = tval(op[2], t)
                timers[op[1]] = R.register_timer(make_timer(op[1], op[3]), w)
                unregd.discard(op[1])
                labels[id(timers[op[1]])] = op[1]
                tr.emit('REGTIMER %s %s at=%s' % (who, op[1], bits(w)))
            elif k == 'unreg':
                if op[1] not in timers:
                    tr.emit('NOSUCH %s unreg %s' % (who, op[1]))
                elif op[1] in unregd:
                    tr.emit('ALREADY %s unreg %s' % (who, op[1]))
                else:
                    R.unregister_timer(timers[op[1]])
                    unregd.add(op[1])
                    tr.emit('UNREG %s %s' % (who, op[1]))
            elif k == 'upd':
                w = tval(op[2], t)
                if op[1] not in timers:
                    tr.emit('NOSUCH %s upd %s' % (who, op[1]))
                else:
                    R.update_timer(timers[op[1]], w)   # legal on an unregistered timer: only next_timer changes
                    tr.emit('UPD %s %s to=%s' % (who, op[1], bits(w)))
            elif k == 'regcb':
                w = tval(op[2], t)
                comps[op[1]] = R.register_callback(make_cb(op[1], op[3]), w)
                tr.emit('REGCB %s %s at=%s' % (who, op[1], bits(w)))
            elif k == 'regfd':
                reg_fd(op[1], op[2])
                tr.emit('REGFD %s %s' % (who, op[1]))
            elif k == 'unregfd':
                R.unregister_fd(fdhandles[op[1]])
                tr.emit('UNREGFD %s %s' % (who, op[1]))
            elif k == 'result':
                result = val(op[1])
            elif k == 'return':
                ret = tval(op[1], t)
            elif k == 'end':
                R.end()
                tr.emit('END %s' % who)
            elif k == 'raise':
                tr.emit('RAISE %s %s' % (who, op[1]))
                raise TraceError(op[1])
            elif k == 'testlock':
                tr.emit('TESTLOCK %s %s locked=%d' % (who, op[1], mutexes[op[1]].test()))
            elif k == 'state':
                tr.emit('STATE %s ntimers=%d next=%s nfree=%d nall=%d'
                        % (who, len(R._timers), bits(R._next_timer), len(R._greenlets), len(R._all_greenlets)))
            elif k == 'order':   # timer vector order, by label ('?' = a pause timer)
                tr.emit('ORDER %s %s' % (who, ' '.join('%s@%s' % (labels.get(id(x), '?'), bits(x.waketime))
                                                          for x in R._timers)))
            else:
                raise ValueError('bad op ' + k)
        if is_timer:
            tr.emit('RETURN %s wake=%s' % (who, bits(ret)))
            return ret
        if kind == 'fd':
            tr.emit('FDDONE %s' % who)
            return None
        tr.emit('CBDONE %s result=%s' % (who, show(result)))
        return result

    def make_timer(name, bname):
        return lambda ev: run_body(name, bname, ev, 'timer')
    def make_cb(name, bname):
        return lambda ev: run_body(name, bname, ev, 'cb')
    def make_fd(name, bname):
        return lambda ev: run_body(name, bname, ev, 'fd')
    fdnums, fdhandles = {}, {}
    def reg_fd(name, bname):
        num = fdnums.setdefault(name, 100 + len(fdnums))
        fdhandles[name] = R.register_fd(num, make_fd(name, bname))

    for tok in setup:
        k = tok[0]
        if k == 'clock':
            pass
        elif k == 'maxpoll':
            R.maxpoll = int(tok[1])
        elif k == 'timer':
            w = tval(tok[2], 0.)
            timers[tok[1]] = R.register_timer(make_timer(tok[1], tok[3]), w)
            labels[id(timers[tok[1]])] = tok[1]
        elif k == 'cb':
            comps[tok[1]] = R.register_callback(make_cb(tok[1], tok[3]), tval(tok[2], 0.))
        elif k == 'mutex':
            mutexes[tok[1]] = R.mutex(len(tok) > 2 and tok[2] == 'locked')
        elif k == 'comp':
            comps[tok[1]] = R.completion()
        elif k == 'syspause':
            w = tval(tok[1], 0.)
            tr.emit('SYSPAUSE until=%s' % bits(w))
            tr.emit('SYSPAUSERET ret=%s' % bits(R.pause(w)))
        elif k == 'fd':
            reg_fd(tok[1], tok[2])
        elif k == 'inject':
            n = int(tok[1])
            if tok[2] == 'cb':
                nm, w, bn = tok[3], tval(tok[4], 0.), tok[5]
                def f(nm=nm, w=w, bn=bn):
                    tr.emit('INJECT async_cb %s at=%s' % (nm, bits(w)))
                    R.register_async_callback(make_cb(nm, bn), w)
                R.injections.setdefault(n, []).append(f)
            elif tok[2] == 'ready':
                fn_ = tok[3]
                def f(fn_=fn_):
                    tr.emit('INJECT ready %s' % fn_)
                    R.pending_fd.append(fdnums[fn_])
                R.injections.setdefault(n, []).append(f)
            elif tok[2] == 'complete':
                cn, v = tok[3], val(tok[4])
                def f(cn=cn, v=v):
                    tr.emit('INJECT async_complete %s val=%s' % (cn, v))
                    R.async_complete(comps[cn], v)
                R.injections.setdefault(n, []).append(f)
        else:
            raise ValueError('bad setup ' + k)

    tries = 0
    while True:
        tr.emit('RUN')
        try:
            R.run()
            tr.emit('RUNRETURN')
            break
        except TraceError as e:
            tr.emit('RUNRAISED %s' % e)
            tries += 1
            if tries >= 3:
                tr.emit('GIVEUP')
                break
            R.register_callback(lambda ev: tr.emit('RECOVERY ev=%s' % bits(ev)), NOW)   # klippy.py:182-184
    tr.emit('FINAL ntimers=%d nfree=%d nall=%d' % (len(R._timers), len(R._greenlets), len(R._all_greenlets)))
    R._pipe_fds = None            # fake fds must not reach os.close in finalize (reactor.py:304-307)
    R.finalize()                  # throws GreenletExit into every greenlet (reactor.py:295-307)
    tr.emit('FINALIZED nall=%d' % len(R._all_greenlets))
    sys.stdout.write('\n'.join(tr.lines) + '\n')

main()
