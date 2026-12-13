#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""kc_ref: run unmodified Klipper 2817b348 on a scenario in virtual time and record every MCU message (contract 5.1, 4.1, 4.2).

Runs inside the noble sandbox (host/tools/kc_ref/kc_noble.sh), cwd = the worktree copy root:

  kc_ref.py --scenario <scenario.json> --out <dir> [--inputs <KC_INPUTS dir>] [--channels m,m2,k,s,e,t,cfg,obj]
            [--variant base|fma|pow2mul|sumnaive|all|record] [--cost-ms F] [--cost-per-1000-steps-ms F] [--ready-to-feed F]
            [--feed-rounding exact|ms] [--real-time] [--jitter-ms F] [--jitter-seed N] [--max-virtual-s F] [--keep-log]
  kc_ref.py --scenario <scenario.json> --pi-only [--inputs <KC_INPUTS dir>]

Config kind `file` copies the scenario's .kcfg (a path relative to the copy root) to the private printer.cfg; kind `owner` lays out the owner files.
A scenario `config.autosave` list (contract 5.8) is appended to that printer.cfg as the SAVE_CONFIG block kc_scn.render_autosave builds (after a newline
when the file lacks one), for both kinds.
Output <out>/<id>/: meta.json, m.jsonl and m2.jsonl (raw M records, not canonical), t.tape.jsonl, raw.serial, raw.serial-rpi (klippy.log only
with --keep-log: it holds the config text), and k.jsonl, s.jsonl, e.jsonl for the channels asked for (a channel file exists only for a run that
wrote its M records). The channels cfg and obj (settings.jsonl, objects.jsonl, contract 5.2) are implied by e: they are written whenever e is
recorded and cannot be requested without it (exit 2). `--pi-only` validates the scenario, builds the private home (build_pi)
and prints `kc_ref: private home built for <id>`: no Klipper runs, no --out is taken and no input is hashed. build_pi needs the marker
file /home/pi/.kc_noble_home that kc_noble.sh creates (it keeps the file when it wipes the home and refuses a home without it). A non-zero
--cost-per-1000-steps-ms is exit 2 (the knob is inert, amendment 90).
`--variant V` (variants.py, P0.10) runs a private patched copy of Klipper, $KC_VARIANTS/V/klipper (default $KC_WORK/variants),
made on first use; meta.json then also carries `variant_hits` (calls through each replaced site) and, for fma and all, `vfmadd`; the `record`
variant writes recorded.jsonl (contract 4.7 V3). The base variant is the unpatched $KC_INPUTS/klipper.
A scenario with `probe_surface` (contract 5.4) runs with seam S1: wire_surface wraps klippy.Printer.run (on top of the hooks, which put the
original back) so that surface.install replaces ProbeSessionHelper.run_probe when the printer starts running, in both modes; a scenario
without the key is run exactly as before and meta.json carries no new key.

--real-time (contract 5.1, P0.9): the unmodified reactor on the real clock; the tape clock is time.monotonic(); a feeder thread that starts at
the ready marker writes chunk k at ready_wall + feed_schedule()[k], that is ready_wall + ready_to_feed + at_k + jitter_k, with jitter_k =
uniform(0, --jitter-ms)/1000 from random.Random(--jitter-seed) (defaults 30 ms and seed 1). The cost model and --feed-rounding belong to the
virtual clock (a cost or rounding flag with --real-time, or a jitter flag without it, is exit 2). The `expect` fields of the scenario describe
the virtual reference, so a real run does not check them (screen.py reads a different outcome as data); meta.mode is "real".
Exit codes: 0 done; 2 usage or input error; 3 a harness invariant broke; 4 limit (virtual time, wall clock in real mode); 5 stale input.
"""
import argparse
import hashlib
import json
import math
import os
import platform
import random
import resource
import shutil
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import kc_scn  # noqa: E402  (standard library only)
CMP = os.path.normpath(os.path.join(HERE, '..', 'kc_cmp'))
if CMP not in sys.path:
    sys.path.insert(0, CMP)
import kc_chan  # noqa: E402  (standard library only; the one class rule of both sides)
import surface  # noqa: E402  (standard library only; imports extras.probe only when the printer runs)

PI = '/home/pi'                                     # the private home bound by kc_noble.sh; wiped and rebuilt on every run
MARKER = '.kc_noble_home'                              # kc_noble.sh creates it in the private home; build_pi keeps it and refuses a home without it
OWNER_FILES = ('printer.cfg', 'RatOS.cfg', 'ratos-variables.cfg')
CHANNELS = ('m', 'm2', 'k', 's', 'e', 't', 'cfg', 'obj')
VARIANTS = ('base', 'fma', 'pow2mul', 'sumnaive', 'all', 'record')
KLIPPER = '2817b348e23c779b68ae5f27f2b9b9af8cfcf0da'
STALE_EXIT, LIMIT_EXIT = 5, 4


class UsageError(Exception):
    pass


class _Parser(argparse.ArgumentParser):
    def error(self, message):
        self.print_usage(sys.stderr)
        print('kc_ref: %s' % message, file=sys.stderr)
        raise SystemExit(2)


def _parser():
    p = _Parser(prog='kc_ref.py', description=__doc__.split('\n')[0])
    p.add_argument('--scenario', required=True)
    p.add_argument('--out')
    p.add_argument('--pi-only', action='store_true')
    p.add_argument('--inputs')
    p.add_argument('--channels')
    p.add_argument('--variant', default='base', choices=VARIANTS)
    p.add_argument('--cost-ms', type=float)
    p.add_argument('--cost-per-1000-steps-ms', type=float)
    p.add_argument('--ready-to-feed', type=float)
    p.add_argument('--feed-rounding', choices=('exact', 'ms'))
    p.add_argument('--real-time', action='store_true')
    p.add_argument('--jitter-ms', type=float)
    p.add_argument('--jitter-seed', type=int)
    p.add_argument('--max-virtual-s', type=float, default=600.0)
    p.add_argument('--keep-log', action='store_true')
    return p


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()


def tree_hash(top):
    """setup_inputs.sh / kc_cmp manifest definition: sha256 of the sorted '<sha256>  <relative path>' listing of every regular file and
    file symlink below `top` (symlinks hashed through the link), sorted bytewise by relative path."""
    rels = []
    for dp, dns, fns in os.walk(top):
        for n in dns + fns:
            p = os.path.join(dp, n)
            if os.path.isfile(p) and (n in fns or os.path.islink(p)):
                rels.append(os.path.relpath(p, top))
    rels.sort(key=lambda s: s.encode())
    return hashlib.sha256(''.join('%s  %s\n' % (sha256_file(os.path.join(top, r)), r) for r in rels).encode()).hexdigest()


def input_path(inputs, key):
    """(kind, path) of an `input:` key of the manifests under the inputs directory, or None for a key kc_ref does not check."""
    if not key.startswith('input:'):
        return None
    k = key[len('input:'):]
    if k == 'ratos-tree':
        return 'tree', os.path.join(inputs, 'ratos-configuration')
    if k == 'klipper-tree':
        return 'tree', os.path.join(inputs, 'klipper', 'klippy')
    if '#' in k or k.startswith('harness/'):
        return None
    if k.split('/', 1)[0] in ('owner', 'dict', 'baseline', 'klipper'):
        return 'file', os.path.join(inputs, k)
    return None


def read_manifest(path):
    out = []
    with open(path, encoding='utf-8') as f:
        for line in f:
            line = line.rstrip('\n')
            if line and not line.startswith('#'):
                digest, _, key = line.partition('  ')
                out.append((digest, key))
    return out


def check_inputs(inputs, refs):
    """Hash every input of inputs.sha256 (and the `input:` keys of refs.sha256 when that file exists). Returns ({key: hash} of inputs.sha256,
    [stale key lines])."""
    stale, seen = [], {}
    manifests = [(os.path.join(inputs, 'inputs.sha256'), True)]
    if os.path.exists(refs):
        manifests.append((refs, False))
    for path, primary in manifests:
        for digest, key in read_manifest(path):
            r = input_path(inputs, key)
            if r is None:
                continue
            kind, p = r
            try:
                got = tree_hash(p) if kind == 'tree' else sha256_file(p)
            except OSError:
                stale.append('STALE %s (cannot read %s)' % (key, p))
                continue
            if got != digest:
                stale.append('STALE %s' % key)
            elif primary:
                seen[key] = digest
    return seen, stale


def build_pi(inputs, scn):
    """Wipe the private home (all but the marker file) and lay out the config tree (contract 5.1: owner files and the RatOS symlink, or the
    scenario's bare config), then append the scenario's `config.autosave` block to printer.cfg (kc_scn.render_autosave). A home without the
    marker file is refused before anything is wiped."""
    if os.path.realpath(PI) != PI:
        raise UsageError('%s is not the private home directory of the sandbox' % PI)
    if not os.path.isfile(os.path.join(PI, MARKER)):         # PH8: nothing is wiped in a directory that kc_noble.sh did not make
        raise UsageError('/home/pi is not the private home of a kc_noble job')
    for name in os.listdir(PI):
        if name == MARKER:
            continue
        p = os.path.join(PI, name)
        if os.path.islink(p) or not os.path.isdir(p):
            os.unlink(p)
        else:
            shutil.rmtree(p)
    cfg = os.path.join(PI, 'printer_data', 'config')
    os.makedirs(cfg)
    os.makedirs(os.path.join(PI, 'printer_data', 'gcodes'))
    os.makedirs(os.path.join(PI, 'printer_data', 'logs'))
    c = scn['config']
    if c['kind'] == 'owner':
        for f in OWNER_FILES:
            shutil.copyfile(os.path.join(inputs, 'owner', f), os.path.join(cfg, f))
        os.symlink(os.path.join(inputs, 'ratos-configuration'), os.path.join(cfg, 'RatOS'))
    else:
        shutil.copyfile(os.path.join(kc_scn.ROOT, c['path']), os.path.join(cfg, 'printer.cfg'))
    printer_cfg = os.path.join(cfg, 'printer.cfg')
    if c.get('autosave'):                                   # contract 5.8: the block goes after the copied text, for both kinds
        with open(printer_cfg, 'rb') as f:
            text = f.read()
        with open(printer_cfg, 'ab') as f:
            if text and not text.endswith(b'\n'):
                f.write(b'\n')
            f.write(kc_scn.render_autosave(c['autosave']).encode('utf-8'))
    return printer_cfg


def wire_surface(klippy, scn):
    """Seam S1 (contract 5.4 and Changes 14): when the scenario has `probe_surface`, wrap klippy.Printer.run so that surface.install runs
    with the printer before the original run ([probe] loads lazily during _connect, after run starts). The wrapper is set like the one of
    --real-time, on top of the hooks' own, so hooks.uninstall puts the original back. Returns whether it wrapped."""
    spec = scn.get('probe_surface')
    if spec is None:
        return False
    orig_run = klippy.Printer.run

    def run(printer):
        surface.install(printer, spec)
        return orig_run(printer)

    klippy.Printer.run = run
    return True


def write_meta(path, meta):
    with open(path, 'wb') as f:
        f.write((json.dumps(meta, separators=(',', ':'), ensure_ascii=True) + '\n').encode('ascii'))


def stderr(msg):
    print('kc_ref: %s' % msg, file=sys.stderr)


REAL_JITTER_MS, REAL_JITTER_SEED = 30.0, 1         # contract 5.1 and Q1


def feed_schedule(chunks, eof_at, ready_to_feed, jitter_ms, seed):
    """The real-time feed schedule, in seconds after the ready marker: one entry per chunk in chunk order (stable sort by `at`, as
    vtime.Feed does), then the EOF entry. Entry k of a chunk is ready_to_feed + at_k + jitter_k with jitter_k = uniform(0, jitter_ms)/1000
    drawn from random.Random(seed), one draw per chunk and none for the EOF; an entry is never earlier than the one before it (chunks and EOF
    stay in order). The EOF entry is ready_to_feed + eof_at (the last chunk's entry when eof_at is None or earlier). `chunks` holds
    scenario chunks (dicts with `at`) or (at, data) pairs."""
    rng = random.Random(seed)
    ats = sorted(float(c['at'] if isinstance(c, dict) else c[0]) for c in chunks)
    times = []
    for at in ats:
        t = float(ready_to_feed) + at + rng.uniform(0, jitter_ms) / 1000.0
        times.append(max(t, times[-1]) if times else t)
    eof = times[-1] if eof_at is None else float(ready_to_feed) + float(eof_at)
    times.append(max(eof, times[-1]) if times else eof)
    return times


class RealClock:
    """What `Hooks.reactor` is in real mode: the tape clock is time.monotonic() (`now`), no cost is charged, and `feed` is the RealFeed."""
    cost_ms = 0.0
    cost_per_1000_steps_ms = 0.0

    def __init__(self):
        self.feed = None
        self.limit_hit = False

    @property
    def now(self):
        return time.monotonic()


class RealFeed:
    """The G-code pipe of a real run. Setting `ready_t0` (the ready hook does, with time.monotonic()) starts the feeder thread, which writes
    chunk k at ready_t0 + schedule[k] and closes the write end at schedule[-1] (EOF); nothing is written before the ready marker."""

    def __init__(self, schedule, datas):
        if len(schedule) != len(datas) + 1:
            raise ValueError('a schedule holds one time per chunk and one for the EOF')
        self.schedule = list(schedule)
        self.datas = list(datas)
        self.rfd, self.wfd = os.pipe()
        try:
            import fcntl
            fcntl.fcntl(self.wfd, fcntl.F_SETPIPE_SZ, 1 << 20)
        except (ImportError, OSError):
            pass
        self.error = None                           # an unexpected failure of the feeder (a vanished reader is not one)
        self._lock = threading.Lock()
        self._stop = threading.Event()
        self._thread = None
        self._ready_t0 = None

    @property
    def ready_t0(self):
        return self._ready_t0

    @ready_t0.setter
    def ready_t0(self, t0):
        if self._thread is None:
            self._ready_t0 = t0
            self._thread = threading.Thread(target=self._run, name='kc_ref-feeder', daemon=True)
            self._thread.start()

    def _run(self):
        try:
            for off, data in zip(self.schedule, self.datas + [None]):
                delay = self._ready_t0 + off - time.monotonic()
                if delay > 0 and self._stop.wait(delay):
                    return
                if self._stop.is_set():
                    return
                with self._lock:
                    if self.wfd is None:
                        return
                    if data is None:
                        os.close(self.wfd)
                        self.wfd = None
                    else:
                        view = memoryview(data)
                        while view:
                            view = view[os.write(self.wfd, view):]
        except BrokenPipeError:
            pass                                    # klippy ended and closed its end before the feed was over
        except Exception as e:                      # noqa: BLE001  (recorded, kc_ref turns it into a harness error)
            self.error = e

    def _close_fd(self, name):
        fd = getattr(self, name)
        if fd is not None:
            setattr(self, name, None)
            try:
                os.close(fd)
            except OSError:
                pass

    def close(self):
        self._stop.set()
        self._close_fd('rfd')                       # a feeder blocked in a write to a full pipe gets EPIPE and lets go of the lock
        if self._thread is not None:
            self._thread.join(10.0)
        got = self._lock.acquire(timeout=5.0)
        try:
            self._close_fd('wfd')
        finally:
            if got:
                self._lock.release()


def main(argv=None):
    try:
        a = _parser().parse_args(argv)
    except SystemExit as e:
        return e.code if isinstance(e.code, int) else 2
    if a.cost_per_1000_steps_ms is not None and a.cost_per_1000_steps_ms != 0:      # I5: the knob is inert (amendment 90)
        stderr('--cost-per-1000-steps-ms must be 0 (inert, amendment 90)')
        return 2
    if a.pi_only:
        if a.out is not None:
            stderr('--pi-only takes no --out')
            return 2
    elif a.out is None:
        stderr('--out is required (unless --pi-only is given)')
        return 2
    real = a.real_time
    if real:
        used = [f for f, v in (('--cost-ms', a.cost_ms), ('--cost-per-1000-steps-ms', a.cost_per_1000_steps_ms), ('--feed-rounding', a.feed_rounding))
                if v is not None]
        if used:
            stderr('%s belong to the virtual clock and have no meaning with --real-time' % ', '.join(used))
            return 2
    elif a.jitter_ms is not None or a.jitter_seed is not None:
        stderr('--jitter-ms and --jitter-seed need --real-time')
        return 2
    jitter_ms = REAL_JITTER_MS if a.jitter_ms is None else a.jitter_ms
    jitter_seed = REAL_JITTER_SEED if a.jitter_seed is None else a.jitter_seed
    if not (math.isfinite(jitter_ms) and jitter_ms >= 0):
        stderr('--jitter-ms must be a finite number of at least 0 (got %r)' % jitter_ms)
        return 2
    try:
        kc_scn.validate(a.scenario)
        scn = kc_scn.load(a.scenario)
    except kc_scn.ScnError as e:
        print(e, file=sys.stderr)
        return 2
    inputs = a.inputs or os.environ.get('KC_INPUTS', '/shared/home/hpc/ratos-esp/kc/inputs')
    if a.pi_only:                                   # no Klipper, no stale-input hashing: only the private home
        try:
            build_pi(inputs, scn)
        except (UsageError, OSError) as e:
            stderr('cannot build the private home %s: %s' % (PI, e))
            return 2
        print('kc_ref: private home built for %s' % scn['id'])
        return 0
    channels = scn['channels'] if a.channels is None else [c for c in a.channels.split(',') if c]
    bad = [c for c in channels if c not in CHANNELS]
    if bad or not channels:
        stderr('--channels must be a list of %s (got %r)' % (','.join(CHANNELS), a.channels))
        return 2
    if ('cfg' in channels or 'obj' in channels) and 'e' not in channels:        # D27: settings and objects are implied by E
        stderr('channels cfg and obj need channel e')
        return 2
    skr2 = os.path.join(inputs, 'dict', '%s.dict' % scn['dict'])
    rpi = os.path.join(inputs, 'dict', '%s.dict' % scn['rpi_dict']) if scn.get('rpi_dict') else None
    for p in [skr2, rpi, os.path.join(inputs, 'inputs.sha256'), os.path.join(inputs, 'klipper', 'klippy', 'klippy.py')]:
        if p is not None and not os.path.isfile(p):
            stderr('missing input %s' % p)
            return 2
    klippy_dir = os.path.join(inputs, 'klipper', 'klippy')

    # stale inputs: nothing is run on a reference that no longer matches its manifest (exit 5)
    seen, stale = check_inputs(inputs, os.path.join(kc_scn.ROOT, 'host', 'test', 'kc', 'refs.sha256'))
    if stale:
        for line in stale:
            print(line, file=sys.stderr)
        return STALE_EXIT
    if a.variant != 'base':                         # a private patched copy of Klipper, made on first use (variants.py)
        import variants
        vdir = os.path.join(os.environ.get('KC_VARIANTS') or os.path.join(os.environ.get('KC_WORK') or tempfile.gettempdir(), 'variants'),
                            a.variant, 'klipper')
        try:
            variants.ensure(a.variant, inputs, vdir)
        except variants.Stale as e:
            print('STALE %s' % e, file=sys.stderr)
            return STALE_EXIT
        except variants.VariantError as e:
            print(e.msg, file=sys.stderr)
            return e.code
        except (OSError, shutil.Error) as e:
            stderr('cannot make the %s variant in %s: %s' % (a.variant, vdir, e))
            return 2
        klippy_dir = os.path.join(vdir, 'klippy')

    sys.path.insert(1, klippy_dir)
    import deframe
    import hooks
    import tapeproxy
    import vtime
    import msgproto

    sid = scn['id']
    d = os.path.join(a.out, sid)
    os.makedirs(d, exist_ok=True)
    for f in ('meta.json', 'm.jsonl', 'm2.jsonl', 'k.jsonl', 's.jsonl', 'e.jsonl', 'settings.jsonl', 'objects.jsonl', 'k.jsonl.tmp', 's.jsonl.tmp',
              'e.jsonl.tmp', 'settings.jsonl.tmp', 'objects.jsonl.tmp', 'm.jsonl.tmp', 'm2.jsonl.tmp',
              't.tape.jsonl', 'raw.serial', 'raw.serial-rpi', 'klippy.log', 'recorded.jsonl', 'recorded.jsonl.tmp'):
        if os.path.lexists(os.path.join(d, f)):
            os.unlink(os.path.join(d, f))
    rec_tmp = os.path.join(d, 'recorded.jsonl.tmp')

    def drop_recorded():
        if os.path.lexists(rec_tmp):
            os.unlink(rec_tmp)

    if a.variant == 'record':                       # the helper of the variant appends to this file (variants.py kc_record)
        open(rec_tmp, 'wb').close()
        os.environ['KC_RECORD_OUT'] = rec_tmp
    else:
        os.environ.pop('KC_RECORD_OUT', None)
    try:
        config = build_pi(inputs, scn)
    except (UsageError, OSError) as e:
        stderr('cannot build the private home %s: %s' % (PI, e))
        drop_recorded()
        return 2

    ready_to_feed = scn['ready_to_feed'] if a.ready_to_feed is None else a.ready_to_feed
    if real:                                        # the cost model and the feed rounding are the virtual clock's: the real run has neither
        cost_ms, per1000, rounding = 0.0, 0.0, None
    else:
        cost_ms = scn['cost']['per_command_ms'] if a.cost_ms is None else a.cost_ms
        per1000 = scn['cost']['per_1000_steps_ms'] if a.cost_per_1000_steps_ms is None else a.cost_per_1000_steps_ms
        rounding = a.feed_rounding or 'exact'
    chunks = [(c['at'], c['gcode'].encode('utf-8')) for c in scn['chunks']]
    eof_at = scn['eof_at']

    import reactor
    import klippy

    tape_path = os.path.join(d, 't.tape.jsonl')
    writer = tapeproxy.TapeWriter(tape_path, sid, sha256_file(skr2))
    h = hooks.Hooks(writer, d, [c for c in channels if c in ('k', 's', 'e')])
    if real:
        # the schedule sorts the chunks by `at` as vtime.Feed does, so the data is sorted the same way (stable)
        schedule = feed_schedule(chunks, eof_at, ready_to_feed, jitter_ms, jitter_seed)
        feed = RealFeed(schedule, [data for _, data in sorted(chunks, key=lambda c: c[0])])
        h.reactor = RealClock()
        h.reactor.feed = feed
        real_state = {'printer': None, 'done': threading.Event()}

        def watchdog():                             # the wall-clock limit: ask the printer to exit, the way request_exit does
            if real_state['done'].wait(a.max_virtual_s):
                return
            h.reactor.limit_hit = True
            while real_state['printer'] is None and not real_state['done'].wait(0.1):
                pass
            p = real_state['printer']
            if p is not None:
                p.get_reactor().register_async_callback(lambda eventtime: p.request_exit('exit'))
    else:
        feed = vtime.Feed(ready_to_feed, chunks, eof_at, rounding)

        class KcReactor(vtime.VirtualReactor):
            def __init__(self, gc_checking=True):
                vtime.VirtualReactor.__init__(self, gc_checking=False)
                self.limit = a.max_virtual_s
                self.feed = feed
                self.cost_ms = cost_ms
                self.cost_per_1000_steps_ms = per1000
                self.feed_rounding = rounding
                h.reactor = self

    log_fd, log_path = (None, os.path.join(d, 'klippy.log')) if a.keep_log else tempfile.mkstemp(prefix='kc_ref-klippy-', suffix='.log')
    if log_fd is not None:
        os.close(log_fd)
    argv_klippy = ['klippy.py', config, '-i', '/proc/self/fd/%d' % feed.rfd, '-o', os.path.join(d, 'raw.serial'), '-d', skr2]
    if rpi:
        argv_klippy += ['-d', 'rpi=' + rpi]
    argv_klippy += ['-v', '-l', log_path]

    h.install()
    wire_surface(klippy, scn)                       # seam S1 for a scenario with probe_surface, both modes
    if real:                                        # the reactor stays klippy's own; only the printer is noted, for the wall-clock limit
        orig_run = klippy.Printer.run

        def run(printer):
            real_state['printer'] = printer
            return orig_run(printer)

        klippy.Printer.run = run                    # on top of the hook's own wrapper; hooks.uninstall puts the original back
        threading.Thread(target=watchdog, name='kc_ref-watchdog', daemon=True).start()
    else:
        reactor.Reactor = KcReactor
    saved_argv = sys.argv
    sys.argv = argv_klippy
    t_start = time.time()
    variant_hits = {}
    try:
        klippy.main()
    except SystemExit:
        pass                                        # error_exit ends klippy.main with sys.exit(-1); the result is in h.end
    finally:
        wall_s = time.time() - t_start
        sys.argv = saved_argv
        if real:
            real_state['done'].set()
        kc_record = sys.modules.get('kc_record')    # the counting helper of a variant copy (variants.py)
        if kc_record is not None:
            variant_hits = kc_record.hits()
            kc_record.close()
        h.uninstall()
        h.close_channels()
        writer.close()
        feed.close()
        if not a.keep_log and os.path.exists(log_path):
            os.unlink(log_path)
    vr = h.reactor
    rss_kb = resource.getrusage(resource.RUSAGE_SELF).ru_maxrss
    meta = {'scenario': sid, 'mode': 'real' if real else 'virtual', 'klipper': KLIPPER, 'python': platform.python_version(), 'variant': a.variant,
            'cost_ms': float(cost_ms), 'cost_per_1000_steps_ms': float(per1000), 'ready_to_feed': float(ready_to_feed),
            'feed_rounding': rounding, 'ready_t0': h.ready_t0, 'end': h.end,
            'virtual_end': None if real or vr is None else vr.now,
            'n': {'m': 0, 'm2': 0}, 'class_sizes': None, 'blocks': 0,
            'jitter_ms': float(jitter_ms) if real else None, 'jitter_seed': jitter_seed if real else None,
            'wall_s': round(wall_s, 3), 'rss_kb': rss_kb, 'drain_waited_ms': h.drain_waited_ms, 'inputs': seen}
    if a.variant != 'base':                         # calls through each replaced site (a variant of no Python patch reports {})
        meta['variant_hits'] = dict(sorted(variant_hits.items()))

    if vr is not None and vr.limit_hit:
        meta['end'] = 'limit'
        drop_recorded()
        h.discard_channels()
        write_meta(os.path.join(d, 'meta.json'), meta)
        stderr('%s limit of %s s reached' % ('wall-clock' if real else 'virtual-time', a.max_virtual_s))
        return LIMIT_EXIT
    try:
        if h.harness_error is not None:
            raise h.harness_error
        if a.variant in ('fma', 'all'):             # the .so the run loaded must hold FMA code, else "equals base" would say nothing
            try:
                meta['vfmadd'] = variants.vfmadd_count(os.path.join(klippy_dir, 'chelper', 'c_helper.so'))
            except variants.VariantError as e:
                raise tapeproxy.HarnessError(e.msg)
            if meta['vfmadd'] == 0:
                raise tapeproxy.HarnessError('variant %s: c_helper.so holds no vfmadd instruction (a stale base build?)' % a.variant)
        if real and feed.error is not None:
            raise tapeproxy.HarnessError('the real-time feeder failed: %r' % (feed.error,))
        if h.ready_t0 is None:
            raise tapeproxy.HarnessError('klippy did not reach klippy:ready (end %r)' % (h.end,))
        streams_cmds, blocks = {}, {}
        for key, dictionary, fname in (('m', skr2, 'raw.serial'), ('m2', rpi, 'raw.serial-rpi')):
            path = os.path.join(d, fname)
            if not os.path.exists(path):
                continue
            mp = msgproto.MessageParser()
            with open(dictionary, 'rb') as f:
                mp.process_identify(f.read(), decompress=False)
            with open(path, 'rb') as f:
                streams_cmds[key], blocks[key] = deframe.deframe(f.read(), mp)
        with open(tape_path, 'rb') as f:
            rows = [json.loads(line) for line in f.read().decode('ascii').split('\n')[1:] if line]
        labels = {}
        for k, p in enumerate(h.alloc_paths):
            name = None if p is None else os.path.basename(p)
            if name not in ('raw.serial', 'raw.serial-rpi'):
                raise tapeproxy.HarnessError('serialqueue_alloc %d wrote to %r, not to a recorded stream file' % (k, p))
            labels['serialqueue:%d' % k] = 'm' if name == 'raw.serial' else 'm2'
        records = hooks.build_m_records(streams_cmds, rows, h.enc, labels)
        try:
            meta['class_sizes'] = kc_chan.class_sizes(records['m'])        # in memory, from the raw records: normalise is a separate step
        except kc_chan.ChanError as e:
            raise tapeproxy.HarnessError('classes of the main stream: %s' % e)
    except (tapeproxy.HarnessError, deframe.DeframeError) as e:
        write_meta(os.path.join(d, 'meta.json'), meta)
        drop_recorded()
        h.discard_channels()
        stderr('harness invariant broken: %s' % e)
        return 3
    meta['n'] = {'m': len(records.get('m', [])), 'm2': len(records.get('m2', []))}
    meta['blocks'] = blocks.get('m', 0)
    if 'm' in channels:
        deframe.write_jsonl(os.path.join(d, 'm.jsonl'), records['m'])
    if 'm2' in channels and 'm2' in records:
        deframe.write_jsonl(os.path.join(d, 'm2.jsonl'), records['m2'])
    h.commit_channels()
    if a.variant == 'record':
        os.replace(rec_tmp, os.path.join(d, 'recorded.jsonl'))
    if 't' not in channels:
        os.unlink(tape_path)
    write_meta(os.path.join(d, 'meta.json'), meta)
    if real:                                        # `expect` describes the virtual reference; screen.py reads a different real outcome as data
        return 0
    want = scn['expect'].get('end')
    if want is not None and want != meta['end']:
        stderr('expect.end is %r but the run ended %r' % (want, meta['end']))
        return 3
    want_sizes = scn['expect'].get('class_sizes')
    if want_sizes is not None:
        got = meta['class_sizes']
        for c in sorted(want_sizes):             # the listed classes only (a subset is a sanity check)
            if want_sizes[c] != got.get(c, 0):
                stderr('expect.class_sizes mismatch: %s want %d got %d' % (c, want_sizes[c], got.get(c, 0)))
                return 3
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
