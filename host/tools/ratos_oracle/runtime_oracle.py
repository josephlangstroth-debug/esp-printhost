#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Runtime oracle: drives Klipper's real gcode.py, gcode_macro.py and delayed_gcode.py.

Every non-macro command of a world is replaced by a recorder that applies the ops of effects.json;
the event stream (commands, console messages, macro enter/exit, variable changes, timers, final state)
is the golden that the C++ runtime must reproduce.  See README.md, section "Runtime oracle".

  runtime_oracle.py --synthetic [--world W] [--update | --check]
  runtime_oracle.py --list-unknown WORLD
  runtime_oracle.py --export-macros WORLD [--out FILE]

Run it with host/tools/ratos_oracle/.venv/bin/python -I (started with another interpreter it
re-executes itself under the venv's).
"""
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
HOST = os.path.join(REPO_ROOT, 'host')
SCEN_DIR = os.path.join(HOST, 'test', 'gcode_rt', 'scenarios')
EXPECTED_DIR = os.path.join(SCEN_DIR, 'expected')
MANIFEST = os.path.join(SCEN_DIR, 'scenarios.sha256')
VENV_PY = os.path.join(HERE, '.venv', 'bin', 'python')

try:
    import jinja2   # noqa: F401
except ImportError:
    if os.path.exists(VENV_PY) and not os.environ.get('RATOS_ORACLE_REEXEC'):
        os.environ['RATOS_ORACLE_REEXEC'] = '1'
        os.execv(VENV_PY, [VENV_PY, '-I', os.path.abspath(__file__)] + sys.argv[1:])
    raise SystemExit('jinja2 is not installed: run `python3 host/tools/ratos_oracle/make_golden.py` first')

sys.path.insert(0, HERE)     # python -I does not put the script directory on the path

import argparse, ast, collections, copy, hashlib, json

PYVER = '%d.%d.%d' % sys.version_info[:3]


def fail(msg):
    print('FAILED: ' + msg)
    raise SystemExit(1)


# ----------------------------------------------------------------------------------------------
# Assertions run by --check on the generated streams
# ----------------------------------------------------------------------------------------------

def assert_nested_prim_fail(stream):
    """bare_nested_prim_fail: a primitive fails three scripts deep.  The message is echoed once per level
    (S_LEAF, S_MID and S_TOP script, then the console: 4), the console acks `ok` once for the failed line,
    and P_C of the next line still runs."""
    errs = [i for i, ev in enumerate(stream) if ev['e'] == 'say' and ev['text'] == '!! inject failed']
    assert len(errs) == 4, 'expected 4 echoes of the failure, got %d' % len(errs)
    after_last = stream[errs[-1] + 1:]
    pc = [i for i, ev in enumerate(after_last) if ev['e'] == 'cmd' and ev['cmd'] == 'P_C']
    assert pc, 'P_C did not run after the failed line'
    between = after_last[:pc[0]]
    oks = [ev for ev in between if ev['e'] == 'say' and ev['text'] == 'ok']
    assert len(oks) == 1, 'expected exactly one ok between the last echo and P_C, got %d' % len(oks)
    assert not [ev for ev in stream if ev['e'] == 'shutdown'], 'a command error must not shut down'


def assert_post_state(stream):
    """Every stream: the mutex alternates acquire/release and ends released, every macro enter has its exit,
    and the post-scenario state is idle."""
    held = False
    for ev in stream:
        if ev['e'] == 'mutex':
            assert (ev['op'] == 'acquire') != held, 'mutex %s while held=%s' % (ev['op'], held)
            held = ev['op'] == 'acquire'
    assert not held, 'mutex still held at the end'
    stack = []
    for ev in stream:
        if ev['e'] == 'macro':
            if ev['phase'] == 'enter':
                stack.append(ev['name'])
            else:
                assert stack and stack[-1] == ev['name'], 'macro exit without matching enter: %s' % ev['name']
                stack.pop()
    assert not stack, 'macro enter without exit: %s' % stack
    assert stream and stream[-1]['e'] == 'final', 'stream does not end with final'
    assert stream[-1]['idle'] == {'mutex_held': False, 'in_script': []}, 'not idle: %s' % (stream[-1]['idle'],)


def _says(stream):
    return [ev['text'] for ev in stream if ev['e'] == 'say']


def _cmds(stream, name=None):
    return [ev for ev in stream if ev['e'] == 'cmd' and (name is None or ev['cmd'] == name)]


def _params(ev):
    return [tuple(kv) for kv in ev['params']]


def _one_ok_between(stream, last_echo_index, next_cmd):
    """Exactly one `ok` between the last echo and the next command event `next_cmd`."""
    after = stream[last_echo_index + 1:]
    nxt = [i for i, ev in enumerate(after) if ev['e'] == 'cmd' and ev['cmd'] == next_cmd]
    assert nxt, '%s did not run after the failed line' % next_cmd
    oks = [ev for ev in after[:nxt[0]] if ev['e'] == 'say' and ev['text'] == 'ok']
    assert len(oks) == 1, 'expected exactly one ok between the last echo and %s, got %d' % (next_cmd, len(oks))


def assert_nested_render_fail(stream):
    """basic_nested_render_fail: console -> FAIL_TOP -> FAIL_MID -> FAIL_LEAF whose template raises.  The failure
    of a nested macro's render counts at its CALLER's level: 3 echoes (FAIL_MID's script, FAIL_TOP's script, the
    console), each an info block of two lines plus the `!!` line, 3 gcode:command_error events, one `ok`, nothing
    of FAIL_LEAF's own text runs, FAIL_TOP's second line is skipped, and the console goes on with P_Z."""
    head = "Error evaluating 'gcode_macro FAIL_LEAF:gcode': gcode.CommandError: leaf failed"
    errs = [i for i, ev in enumerate(stream) if ev['e'] == 'say' and ev['text'] == '!! ' + head]
    assert len(errs) == 3, 'expected 3 !! echoes, got %d' % len(errs)
    blocks = [ev['text'] for ev in stream if ev['e'] == 'say' and ev['text'].startswith('// ' + head)]
    assert len(blocks) == 3, 'expected 3 // blocks, got %d' % len(blocks)
    assert all(b == '// ' + head + '\n// second line' for b in blocks), 'block text: %r' % (blocks[0],)
    assert len([ev for ev in stream if ev['e'] == 'event' and ev['name'] == 'gcode:command_error']) == 3
    assert not _cmds(stream, 'P_T2'), 'P_T2 ran after the failure'
    assert not _cmds(stream, 'P_X'), 'the template of FAIL_LEAF ran partly'
    assert [c['cmd'] for c in _cmds(stream)] == ['P_M1', 'P_Z'], [c['cmd'] for c in _cmds(stream)]
    _one_ok_between(stream, errs[-1], 'P_Z')
    assert not [ev for ev in stream if ev['e'] == 'shutdown']


def assert_basic_prim_fail(stream):
    """basic_prim_fail: P_Y fails three macros deep: 4 echoes (3 scripts and the console), one `ok`, and the
    console's next line P_Z runs; the rest of the three macros (P_B, P_C) does not."""
    errs = [i for i, ev in enumerate(stream) if ev['e'] == 'say' and ev['text'] == '!! inject failed']
    assert len(errs) == 4, 'expected 4 echoes of the failure, got %d' % len(errs)
    names = [c['cmd'] for c in _cmds(stream)]
    assert names == ['P_A', 'P_A', 'P_X', 'P_Z'], names
    _one_ok_between(stream, errs[-1], 'P_Z')


def assert_recursion(stream):
    """basic_recursion: SELF_CALL calls itself.  Per console line exactly 2 echoes (the macro's script, the
    console) and one `ok`; P_A runs on both lines, so in_script was cleared; P_B never runs."""
    echoes = [ev for ev in stream if ev['e'] == 'say' and ev['text'] == '!! Macro SELF_CALL called recursively']
    assert len(echoes) == 4, 'expected 4 echoes in all, got %d' % len(echoes)
    assert [c['cmd'] for c in _cmds(stream)] == ['P_A', 'P_A'], [c['cmd'] for c in _cmds(stream)]
    assert len([ev for ev in stream if ev['e'] == 'say' and ev['text'] == 'ok']) == 2
    enters = [ev for ev in stream if ev['e'] == 'macro' and ev['phase'] == 'enter']
    exits = [ev for ev in stream if ev['e'] == 'macro' and ev['phase'] == 'exit']
    assert len(enters) == 4 and len(exits) == 4, 'macro events %d/%d' % (len(enters), len(exits))


def assert_stop_mid_render(stream):
    """basic_stop_mid_render: action_emergency_stop in a template shuts down but the render goes on; the very
    next line (blank, C1) raises the state message, nothing of the macro's text runs, and the console's next
    line and the later job each end in an error echo and an `ok`."""
    sd = [ev for ev in stream if ev['e'] == 'shutdown']
    assert len(sd) == 1 and sd[0]['msg'] == 'Shutdown due to test stop', sd
    assert '// Klipper state: Shutdown' in _says(stream)
    assert not _cmds(stream), 'a recorder ran: %s' % [c['cmd'] for c in _cmds(stream)]
    echoes = [t for t in _says(stream) if t == '!! Shutdown due to test stop']
    assert len(echoes) == 4, 'expected 4 echoes (2 for the macro line, 1 each for P_A and the later job), got %d' % len(echoes)
    oks = [t for t in _says(stream) if t == 'ok']
    assert len(oks) == 3, 'expected 3 ok, got %d' % len(oks)
    assert len([ev for ev in stream if ev['e'] == 'job']) == 2


def assert_snapshot(stream):
    """basic_snapshot: the first read of printer["gcode_macro SNAP"] is the snapshot, a later in-place change of
    the own variable is not in it."""
    ev = _cmds(stream, 'P_SNAP')
    assert len(ev) == 1 and _params(ev[0]) == [('N', '7'), ('L', '1'), ('OWN', '2')], ev


def assert_mutate_fail(stream):
    """basic_mutate_fail: an in-place change of an own dict survives the failed render."""
    assert '!! Error evaluating \'gcode_macro MUTATE_FAIL:gcode\': gcode.CommandError: x' in _says(stream)
    fin = stream[-1]
    assert fin['vars'].get('gcode_macro MUTATE_FAIL') == {'cache': "{'k': 1}"}, fin['vars']
    ch = [ev for ev in stream if ev['e'] == 'vars']
    assert len(ch) == 1 and ch[0]['changed'] == {'cache': "{'k': 1}"}, ch


def assert_rename_chain(stream):
    """rename_chain: the second section took CHAIN_CMD over from the first, which moved to CHAIN_CMD_TWO, which
    called the original recorder under CHAIN_CMD_ONE."""
    assert [c['cmd'] for c in _cmds(stream)] == ['P_B', 'P_A', 'CHAIN_CMD_ONE'], [c['cmd'] for c in _cmds(stream)]


def assert_effects_to_render(stream):
    """basic_effects_to_render: the template reads the status as it is when the render starts."""
    a, b = _cmds(stream, 'P_OWN'), _cmds(stream, 'P_CHK')
    assert len(a) == 1 and _params(a[0]) == [('HOMED', '')], a
    assert len(b) == 1 and _params(b[0]) == [('HOMED', 'xy')], b


def assert_view_mutation(stream):
    """basic_view_mutation: a change made through printer["gcode_macro X"] is not stored."""
    ev = _cmds(stream, 'P_V')
    assert len(ev) == 2 and all(_params(e) == [('D', '1')] for e in ev), ev
    assert not [e for e in stream if e['e'] == 'vars'], 'a variable changed'


def assert_ctx_patch(stream):
    ev = _cmds(stream, 'P_CTX')
    assert len(ev) == 1 and _params(ev[0]) == [('H', 'xyz'), ('T', '215.0')], ev


def assert_set_var(stream):
    """basic_set_var: the case-sensitive MACRO key, the unknown variable, the literal errors and the success cases."""
    says = _says(stream)
    assert "!! The value 'vars' is not valid for MACRO" in says, says
    assert "!! Unknown gcode_macro variable 'zz'" in says, says
    assert any(t.startswith("!! Unable to parse '1+' as a literal: ") for t in says), says
    assert any('missing VALUE' in t and t.startswith('!!') for t in says), says
    assert any('missing MACRO' in t and t.startswith('!!') for t in says), says
    shows = _cmds(stream, 'P_SHOW')
    assert len(shows) == 1 and _params(shows[0])[0] == ('COUNT', '5'), shows


def _timer_events(stream, op, section):
    return [ev for ev in stream if ev['e'] == 'timer' and ev['op'] == op and ev['timer'] == section]


START = 1000.0


def assert_timers(stream, name=None):
    """The timer scenarios, looking at the `register`, `update` and `fired` events of the named timers.  A `fired`
    event's `at` is the NEXT wake time, so a fire time is `at` minus the duration the timer had after the run."""
    ids = {ev['timer'] for ev in stream if ev['e'] == 'timer'}
    assert ids == {'delayed_gcode T_ONCE', 'delayed_gcode T_REPEAT', 'delayed_gcode T_SLIDE', 'delayed_gcode T_BAD'}, ids
    regs = {ev['timer']: ev['at'] for ev in stream if ev['e'] == 'timer' and ev['op'] == 'register'}
    assert regs == {'delayed_gcode T_ONCE': START + 5, 'delayed_gcode T_REPEAT': None,
                    'delayed_gcode T_SLIDE': START + 1, 'delayed_gcode T_BAD': START + 1}, regs


def _fired_at(stream, section):
    return [ev['at'] for ev in _timer_events(stream, 'fired', section)]


def assert_timers_once(stream):
    assert_timers(stream)
    assert _fired_at(stream, 'delayed_gcode T_ONCE') == [None], _fired_at(stream, 'delayed_gcode T_ONCE')
    assert [c['cmd'] for c in _cmds(stream, 'P_TIMER_ONCE')] == ['P_TIMER_ONCE']
    assert not _timer_events(stream, 'fired', 'delayed_gcode T_REPEAT')


def assert_timers_repeat(stream):
    """T_REPEAT is armed by ARM at START (+2) and fires at +2, +4, +6; each fire re-arms inside the timer (the next
    wake is the fire time plus 2); DISARM at +7 stops it for good."""
    assert_timers(stream)
    at = _fired_at(stream, 'delayed_gcode T_REPEAT')
    assert at == [START + 4, START + 6, START + 8], at
    ups = [(ev['at']) for ev in _timer_events(stream, 'update', 'delayed_gcode T_REPEAT')]
    assert ups == [START + 2, None], ups
    assert len(_cmds(stream, 'P_TIMER_REPEAT')) == 3


def assert_timers_slide(stream):
    """T_SLIDE has duration 1 at the start and sets 3 inside the timer, so it fires at +1, +4, +7 and the next wake
    after each fire is the fire time plus 3 (the duration after the run)."""
    assert_timers(stream)
    at = _fired_at(stream, 'delayed_gcode T_SLIDE')
    assert at == [START + 4, START + 7, START + 10], at
    slides = _cmds(stream, 'P_SLIDE')
    assert len(slides) == 3 and all(_params(c) == [('V', 'novar')] for c in slides), slides
    assert _fired_at(stream, 'delayed_gcode T_ONCE') == [None]


def assert_timers_bad(stream):
    """T_BAD's render fails (a timer has no `params`): its `fired` event carries an error, the wake time goes back to
    NEVER, no script runs (no job event, no say between the previous fired event and this one) and nothing is echoed."""
    assert_timers(stream)
    idx = [i for i, ev in enumerate(stream) if ev['e'] == 'timer' and ev['op'] == 'fired' and ev['timer'] == 'delayed_gcode T_BAD']
    assert len(idx) == 1, idx
    ev = stream[idx[0]]
    assert ev['at'] is None and ev['error'] and ev['error'].startswith("Error evaluating 'delayed_gcode T_BAD:gcode': "), ev
    assert stream[idx[0] - 1]['e'] == 'timer', stream[idx[0] - 1]
    assert not [t for t in _says(stream) if t.startswith('!!')], _says(stream)
    assert not _cmds(stream, 'P_A')


def assert_timers_between_jobs(stream):
    """A timer never interrupts a job: P_A runs first, the timers of the advance after it, then P_B."""
    assert_timers(stream)
    order = [c['cmd'] for c in _cmds(stream)]
    assert order[0] == 'P_A' and order[-1] == 'P_B' and 'P_TIMER_ONCE' in order[1:-1], order


def assert_timers_fire(stream):
    """`fire` runs T_ONCE at the clock (START): its script runs and the next wake is NEVER."""
    assert_timers(stream)
    assert [c['cmd'] for c in _cmds(stream)] == ['P_TIMER_ONCE']
    assert _fired_at(stream, 'delayed_gcode T_ONCE') == [None]
    assert len([ev for ev in stream if ev['e'] == 'job']) == 1


def assert_timers_update_errors(stream):
    says = _says(stream)
    assert 'Error on \'UPDATE_DELAYED_GCODE ID=T_ONCE DURATION=-1\': DURATION must have minimum of 0.0' in [t[3:] for t in says], says
    assert "!! The value 'NOPE' is not valid for ID" in says, says
    assert any(t.startswith('!!') and 'missing DURATION' in t for t in says), says
    assert not _timer_events(stream, 'update', 'delayed_gcode T_ONCE')
    assert not [ev for ev in stream if ev['e'] == 'timer' and ev['op'] in ('update', 'fired')]


CONFIG_EXPECT = collections.OrderedDict([
    ('rename_missing_base', ('connect', "Existing command 'NOPE_CMD' not found in gcode_macro rename")),
    ('rename_different_types', ('load', "G-Code macro rename of different types ('G1' vs 'SOME_OLD')")),
    ('recorder_name_taken', ('load', 'gcode command P_A already registered')),
    ('section_name_with_space', ('load', "Name of section 'gcode_macro A B' contains illegal whitespace")),
    ('invalid_alias', ('load', "Can't register '1BAD' as it is an invalid name")),
    ('variable_syntax_error', ('load', "Option 'variable_x' in section 'gcode_macro T' is not a valid literal: ")),
    ('variable_set_literal', ('load', "Option 'variable_x' in section 'gcode_macro T' is not a valid literal: ")),
    ('template_syntax_error', ('load', "Error loading template 'gcode_macro T:gcode': ")),
])


def assert_config_errors(cases):
    """expected/config_errors.json: every case raised the real class's error at the stage listed above (the three
    texts with a Python-specific reason are stored cut after the colon and space)."""
    got = {c['id']: c for c in cases}
    assert list(got) == list(CONFIG_EXPECT), 'cases %s' % list(got)
    for cid, (stage, text) in CONFIG_EXPECT.items():
        assert got[cid]['stage'] == stage, '%s: stage %s' % (cid, got[cid]['stage'])
        assert got[cid]['error'] == text, '%s: error %r' % (cid, got[cid]['error'])


ASSERTIONS = {
    'bare_nested_prim_fail': [assert_nested_prim_fail],
    'basic_nested_render_fail': [assert_nested_render_fail],
    'basic_prim_fail': [assert_basic_prim_fail],
    'basic_recursion': [assert_recursion],
    'basic_stop_mid_render': [assert_stop_mid_render],
    'basic_snapshot': [assert_snapshot],
    'basic_mutate_fail': [assert_mutate_fail],
    'rename_chain': [assert_rename_chain],
    'basic_effects_to_render': [assert_effects_to_render],
    'basic_view_mutation': [assert_view_mutation],
    'basic_ctx_patch': [assert_ctx_patch],
    'basic_set_var': [assert_set_var],
    'timer_once': [assert_timers_once],
    'timer_repeat': [assert_timers_repeat],
    'timer_slide': [assert_timers_slide],
    'timer_bad': [assert_timers_bad],
    'timer_between_jobs': [assert_timers_between_jobs],
    'timer_fire': [assert_timers_fire],
    'timer_update_errors': [assert_timers_update_errors],
}
GLOBAL_ASSERTIONS = [assert_post_state]


import oracle        # the Jinja oracle: load_klipper(), StatusObject, read of the pinned Klipper modules
import contexts
import effects as fx_mod

_MODS = None


def klipper():
    global _MODS
    if _MODS is None:
        _MODS = oracle.load_klipper()
    return _MODS


def jdump(obj):
    return json.dumps(contexts.tag_tuples(obj), ensure_ascii=False, separators=(',', ':'))


def is_never(t, reactor):
    return t >= reactor.NEVER


# ----------------------------------------------------------------------------------------------
# Mock reactor with a virtual clock, and the mutex
# ----------------------------------------------------------------------------------------------

class RtTimer:
    def __init__(self, callback, waketime, index):
        self.callback = callback
        self.waketime = waketime
        self.index = index


class RtMutex:
    """Records acquire and release; raises when contended (the model never parks a holder)."""
    def __init__(self, rec):
        self.rec = rec
        self.locked = False
    def test(self):
        return self.locked
    def __enter__(self):
        if self.locked:
            raise RuntimeError('mutex contended: the Phase 1 model never parks a holder')
        self.locked = True
        self.rec.emit('mutex', op='acquire')
        return self
    def __exit__(self, *exc):
        self.locked = False
        self.rec.emit('mutex', op='release')
        return False


class RtReactor:
    NOW = 0.
    NEVER = 9999999999999999.
    def __init__(self, rec, start):
        self.rec = rec
        self.clock = float(start)
        self.timers = []
        self.namer = lambda callback: None
    def monotonic(self):
        return self.clock
    def mutex(self):
        return RtMutex(self.rec)
    def _at(self, waketime):
        return None if waketime >= self.NEVER else waketime
    def register_timer(self, callback, waketime=NEVER):
        t = RtTimer(callback, waketime, len(self.timers))
        self.timers.append(t)
        self.rec.emit('timer', op='register', timer=self.namer(callback), at=self._at(waketime), error=None)
        return t
    def update_timer(self, t, waketime):
        t.waketime = waketime
        self.rec.emit('timer', op='update', timer=self.namer(t.callback), at=self._at(waketime), error=None)


class Recorder:
    """The event stream of one scenario."""
    def __init__(self):
        self.events = []
    def emit(self, etype, /, **kw):
        ev = {"e": etype}
        ev.update(kw)
        self.events.append(ev)


# ----------------------------------------------------------------------------------------------
# The printer
# ----------------------------------------------------------------------------------------------

class RtStatusWebhooks:
    def __init__(self, world, status=None):
        self.world = world
        if status is not None:
            self.get_status = lambda eventtime=None: status
    def call_remote_method(self, method, **kwargs):
        self.world.rec.emit('remote', method=method, kwargs=kwargs)


def make_classes(mods):
    configfile, gcode_mod, gcode_macro_mod, delayed_mod = mods

    class RtDispatch(gcode_mod.GCodeDispatch):
        """The real dispatcher; only request_restart (needs a toolhead), run_script (the job event) and
        cmd_default (the --list-unknown bookkeeping) are wrapped."""
        def request_restart(self, result):
            self.printer.rec.emit('restart', kind=result)
        def run_script(self, script):
            world = self.printer.world
            try:
                super().run_script(script)
            except Exception as e:
                world.swallowed = str(e)
                self.printer.rec.emit('job', kind='script', ok=False, error=str(e))
                raise
            self.printer.rec.emit('job', kind='script', ok=True, error=None)
        def cmd_default(self, gcmd):
            cmd = gcmd.get_command()
            if (self.is_printer_ready and cmd and cmd not in ('M105', 'M21')
                and not (' ' in cmd and cmd.split()[0] in ('M117', 'M118', 'M23')
                         and self.gcode_handlers.get(cmd.split()[0]) is not None)):
                self.printer.world.unknown.add(cmd)
            return super().cmd_default(gcmd)

    class RtMacro(gcode_macro_mod.GCodeMacro):
        def cmd(self, gcmd):
            world = self.printer.world
            world.rec.emit('macro', phase='enter', name=self.alias)
            world.depth += 1
            try:
                super().cmd(gcmd)
            finally:
                world.depth -= 1
                world.rec.emit('macro', phase='exit', name=self.alias)
        def cmd_SET_GCODE_VARIABLE(self, gcmd):
            try:
                super().cmd_SET_GCODE_VARIABLE(gcmd)
            finally:
                self.printer.world.snapshot_vars(self)

    return RtDispatch, RtMacro


class RtPrinter:
    def __init__(self, world, mods, constants):
        self.world = world
        self.rec = world.rec
        self.constants = constants
        self.configfile, self.gcode_mod, self.gcode_macro_mod, self.delayed_mod = mods
        self.config_error = self.configfile.error
        self.command_error = self.gcode_mod.CommandError
        self.reactor = world.reactor
        self.objects = collections.OrderedDict()
        self.event_handlers = {}
        self.state_message = constants['not_ready_message']
        self.in_shutdown_state = False
        self.exit_result = None
        dispatch_cls, _ = world.classes
        self.gcode = dispatch_cls(self)
        self.objects['gcode'] = self.gcode
        self.gcode.register_output_handler(lambda msg: self.rec.emit('say', text=msg))
    # --- the parts of klippy.Printer that the real modules call
    def get_start_args(self):
        return {'software_version': self.constants['software_version']}
    def get_reactor(self):
        return self.reactor
    def get_state_message(self):
        if self.state_message == 'Printer is ready':
            category = 'ready'
        elif self.state_message == self.constants['not_ready_message']:
            category = 'startup'
        elif self.in_shutdown_state:
            category = 'shutdown'
        else:
            category = 'error'
        return self.state_message, category
    def is_shutdown(self):
        return self.in_shutdown_state
    def request_exit(self, result):
        if self.exit_result is None:
            self.exit_result = result
    def register_event_handler(self, event, callback):
        self.event_handlers.setdefault(event, []).append(callback)
    def send_event(self, event, *params):
        if event == 'gcode:command_error':
            self.rec.emit('event', name=event)
        return [cb(*params) for cb in self.event_handlers.get(event, [])]
    def lookup_object(self, name, default=oracle._SENTINEL):
        if name in self.objects:
            return self.objects[name]
        if default is not oracle._SENTINEL:
            return default
        raise self.config_error("Unknown config object '%s'" % (name,))
    def lookup_objects(self, module=None):
        return list(self.objects.items())
    def load_object(self, config, section, default=oracle._SENTINEL):
        return self.lookup_object(section, default)
    def _set_state(self, msg):
        # klippy.py:57-61: the message is only replaced while it is still the ready or startup text
        if self.state_message in ('Printer is ready', self.constants['not_ready_message']):
            self.state_message = msg
    def invoke_shutdown(self, msg, details={}):
        # klippy.py:203-216
        if self.in_shutdown_state:
            return
        self.in_shutdown_state = True
        self.rec.emit('shutdown', msg=msg)
        self._set_state(msg + self.constants['shutdown_suffix'])
        self.rec.emit('event', name='klippy:shutdown')
        for cb in self.event_handlers.get('klippy:shutdown', []):
            try:
                cb()
            except Exception:
                pass


# ----------------------------------------------------------------------------------------------
# The world
# ----------------------------------------------------------------------------------------------

def read_world_config(configfile, cfg_path):
    reader = configfile.ConfigFileReader()
    if cfg_path is None:
        return reader._create_fileconfig()
    return reader.build_fileconfig_with_includes(reader.read_config_file(cfg_path), cfg_path)


def flatten(obj, prefix=''):
    out = {}
    if isinstance(obj, dict) and obj:
        for k, v in obj.items():
            out.update(flatten(v, prefix + '/' + k if prefix else k))
    else:
        out[prefix] = obj
    return out


class World:
    def __init__(self, world_spec, sc, effects_base, scen_dir=SCEN_DIR, cfg_path=None, stage_out=None):
        """cfg_path overrides the world's cfg (the config-error cases); stage_out, a dict, receives
        'stage' = 'load' while the sections are built and 'connect' once klippy:connect is sent."""
        if stage_out is not None:
            stage_out['stage'] = 'load'
        mods = klipper()
        self.mods = mods
        self.configfile, self.gcode_mod, self.gcode_macro_mod, self.delayed_mod = mods
        self.classes = make_classes(mods)
        self.sc = sc
        self.rec = Recorder()
        self.reactor = RtReactor(self.rec, sc.get('start', 1000.0))
        self.depth = 0
        self.swallowed = None
        self.unknown = set()
        self.counts = collections.Counter()
        self.fired_injections = set()
        constants = effects_base.constants
        self.printer = RtPrinter(self, mods, constants)
        self.printer.world = self
        printer = self.printer
        # status tree: the ctx, patched, served live to templates and mutated by the recorders
        with open(os.path.join(scen_dir, world_spec['ctx']), encoding='utf-8') as f:
            ctx = json.load(f)['printer']
        for path, value in sc.get('ctx_patch', {}).items():
            fx_mod.set_path(ctx, path, copy.deepcopy(value))
        self.state = fx_mod.EffectsState(ctx)
        self.initial_status = flatten(copy.deepcopy(ctx))
        # the real macro machinery
        if cfg_path is None and world_spec.get('cfg'):
            cfg_path = os.path.join(scen_dir, world_spec['cfg'])
        self.fileconfig = read_world_config(self.configfile, cfg_path)
        self.access = {}
        root = self.configfile.ConfigWrapper(printer, self.fileconfig, self.access, 'printer')
        self.gm = self.gcode_macro_mod.load_config(root)
        printer.objects['gcode_macro'] = self.gm
        for name, status in ctx.items():
            if name not in printer.objects and name != 'webhooks':
                printer.objects[name] = oracle.StatusObject(status)
        printer.objects['webhooks'] = RtStatusWebhooks(self, ctx.get('webhooks'))
        # recorders: every command of the effects table and of the world, minus the rename targets
        extra = world_spec.get('effects_extra', {})
        self.effects = effects_base.with_commands(extra, world_spec.get('skip_global', False))
        rename_targets = set()
        for section in self.fileconfig.sections():
            if section.split()[0] == 'gcode_macro' and self.fileconfig.has_option(section, 'rename_existing'):
                rename_targets.add(self.fileconfig.get(section, 'rename_existing'))
        names = list(self.effects.commands.keys())
        for n in world_spec.get('recorders', []):
            if n not in names:
                names.append(n)
        for name in names:
            if name in rename_targets:
                continue
            printer.gcode.register_command(name, self._make_recorder(name))
        # one real GCodeMacro / DelayedGcode per section, in config order
        _, macro_cls = self.classes
        self.macros = collections.OrderedDict()
        self.delayed = collections.OrderedDict()
        self.timer_names = {}
        for section in self.fileconfig.sections():
            prefix = section.split()[0]
            cw = self.configfile.ConfigWrapper(printer, self.fileconfig, self.access, section)
            if prefix == 'gcode_macro':
                m = macro_cls(cw)
                self.macros[section] = m
                printer.objects[section] = m
                self._wrap_render(m, section)
            elif prefix == 'delayed_gcode':
                d = self.delayed_mod.DelayedGcode(cw)
                self.delayed[section] = d
                self.timer_names[d._gcode_timer_event] = section
                self._wrap_delayed(d)
        self.reactor.namer = lambda cb: self.timer_names.get(cb)
        for section, vars_ in sc.get('overrides', {}).items():
            m = self.macros[section]
            v = dict(m.variables)
            for var, text in vars_.items():
                v[var] = ast.literal_eval(text)
            m.variables = v
        self.var_last = {s: {k: repr(v) for k, v in m.variables.items()} for s, m in self.macros.items()}
        self.var_initial = copy.deepcopy(self.var_last)
        # connect, then ready
        if stage_out is not None:
            stage_out['stage'] = 'connect'
        printer.send_event('klippy:connect')
        if sc.get('ready', True):
            printer.state_message = 'Printer is ready'
            printer.send_event('klippy:ready')

    # --- recorder
    def _make_recorder(self, registered):
        world = self
        def recorder(gcmd):
            name = gcmd.get_command()
            world.counts[name] += 1
            world.counts['*'] += 1
            for i, inj in enumerate(world.sc.get('injections', [])):
                if i in world.fired_injections:
                    continue
                n = world.counts['*'] if inj['cmd'] == '*' else world.counts[name]
                if inj['cmd'] in ('*', name) and n == inj['nth']:
                    world.fired_injections.add(i)
                    world.rec.emit('inject', cmd=name, nth=inj['nth'])
                    if inj.get('kind', 'command') == 'internal':
                        raise RuntimeError(inj.get('message', 'injected internal error'))
                    raise gcmd.error(inj['message'])
            fx, pending = world.effects.apply(name, gcmd, world.state)
            world.rec.emit('cmd', cmd=name, line=gcmd.get_commandline(),
                           raw=gcmd.get_raw_command_parameters(),
                           params=[[k, v] for k, v in gcmd.get_command_parameters().items()],
                           depth=world.depth, fx=fx)
            script = pending['script']
            if script is not None:
                if script['catch']:
                    try:
                        world.printer.gcode.run_script_from_command(script['text'])
                    except world.gcode_mod.CommandError as e:
                        world.rec.emit('caught', error=str(e))
                else:
                    world.printer.gcode.run_script_from_command(script['text'])
        return recorder

    # --- macro variables
    def snapshot_vars(self, macro):
        section = macro.printer_section
        cur = {k: repr(v) for k, v in macro.variables.items()}
        last = self.var_last[section]
        changed = {k: r for k, r in cur.items() if last.get(k) != r}
        self.var_last[section] = cur
        if changed:
            self.rec.emit('vars', macro=section, changed=changed)

    def _wrap_render(self, macro, section):
        macro.printer_section = section
        orig = macro.template.render
        def render(context=None):
            try:
                return orig(context)
            finally:
                self.snapshot_vars(macro)
        macro.template.render = render

    def _wrap_delayed(self, d):
        orig = d.timer_gcode.render
        def render(context=None):
            try:
                return orig(context)
            except Exception as e:
                self.swallowed = str(e)
                raise
        d.timer_gcode.render = render

    # --- jobs
    def run_console(self, text):
        gcode = self.printer.gcode
        with gcode.mutex:
            gcode._process_commands(text.split('\n'))
        self.rec.emit('job', kind='console', ok=True, error=None)

    def run_script(self, text):
        try:
            self.printer.gcode.run_script(text)
        except Exception:
            pass          # the job event already carries the error

    def _fire(self, t, eventtime):
        self.swallowed = None
        section = self.timer_names.get(t.callback)
        nextwake = t.callback(eventtime)
        t.waketime = nextwake
        self.rec.emit('timer', op='fired', timer=section, at=self.reactor._at(nextwake), error=self.swallowed)

    def advance(self, to):
        reactor = self.reactor
        orig_clock = reactor.clock
        for _ in range(100000):
            due = [t for t in reactor.timers if t.waketime <= to and t.waketime < reactor.NEVER]
            if not due:
                break
            t = min(due, key=lambda t: (t.waketime, t.index))
            wake = t.waketime
            reactor.clock = wake
            t.waketime = reactor.NEVER
            self._fire(t, wake)
        else:
            fail('advance: a timer keeps re-arming')
        reactor.clock = max(orig_clock, to)

    def fire(self, section):
        for t in self.reactor.timers:
            if self.timer_names.get(t.callback) == section:
                self._fire(t, self.reactor.clock)
                return
        fail('fire: no timer %r' % (section,))

    def run_job(self, job):
        kind = job['kind']
        if kind == 'console':
            self.run_console(job['text'])
        elif kind == 'script':
            self.run_script(job['text'])
        elif kind == 'advance':
            self.advance(job['to'])
        elif kind == 'fire':
            self.fire(job['timer'])
        else:
            fail('unknown job kind %r' % (kind,))

    def final_event(self):
        vars_ = collections.OrderedDict()
        for section in sorted(self.macros):
            cur = {k: repr(v) for k, v in self.macros[section].variables.items()}
            diff = {k: r for k, r in sorted(cur.items()) if self.var_initial[section].get(k) != r}
            if diff:
                vars_[section] = diff
        now = flatten(copy.deepcopy(self.state.status))
        status = collections.OrderedDict((p, now[p]) for p in sorted(now) if self.initial_status.get(p, object()) != now[p])
        in_script = sorted(s for s, m in self.macros.items() if m.in_script)
        self.rec.emit('final', vars=vars_, status=status,
                      idle={'mutex_held': self.printer.gcode.mutex.test(), 'in_script': in_script})


def load_json(path):
    with open(path, encoding='utf-8') as f:
        return json.load(f)


def load_inputs():
    worlds = load_json(os.path.join(SCEN_DIR, 'worlds.json'))
    scenarios = load_json(os.path.join(SCEN_DIR, 'scenarios.json'))
    effects_base = fx_mod.Effects.load(os.path.join(HERE, 'effects.json'))
    ids = [s['id'] for s in scenarios]
    if len(set(ids)) != len(ids):
        fail('duplicate scenario ids')
    for s in scenarios:
        if s['world'] not in worlds:
            fail('scenario %s: unknown world %s' % (s['id'], s['world']))
    return worlds, scenarios, effects_base


def run_scenario(sc, worlds, effects_base):
    """Returns (stream, world)."""
    world = World(worlds[sc['world']], sc, effects_base)
    for job in sc['jobs']:
        world.run_job(job)
    world.final_event()
    return world.rec.events, world


def stream_text(stream):
    return ''.join(jdump(ev) + '\n' for ev in stream)


# ----------------------------------------------------------------------------------------------
# macros_raw.json export, used by the C++ side instead of a config loader (Decision 4)
# ----------------------------------------------------------------------------------------------

def macros_raw_dict(cfg_path):
    """The macros_raw structure of a cfg file, read with the real config reader."""
    configfile = klipper()[0]
    fileconfig = read_world_config(configfile, cfg_path)
    macros, delayed = [], []
    for section in fileconfig.sections():
        prefix = section.split()[0]
        if prefix == 'gcode_macro':
            opts = fileconfig.options(section)
            macros.append(collections.OrderedDict([
                ('section', section),
                ('gcode', fileconfig.get(section, 'gcode', raw=True)),
                ('variables', [[o[len('variable_'):], fileconfig.get(section, o, raw=True)]
                               for o in opts if o.startswith('variable_')]),
                ('rename_existing', fileconfig.get(section, 'rename_existing', raw=True)
                 if fileconfig.has_option(section, 'rename_existing') else None),
                ('description', fileconfig.get(section, 'description', raw=True)
                 if fileconfig.has_option(section, 'description') else 'G-Code macro')]))
        elif prefix == 'delayed_gcode':
            delayed.append(collections.OrderedDict([
                ('section', section),
                ('gcode', fileconfig.get(section, 'gcode', raw=True)),
                ('initial_duration', float(fileconfig.get(section, 'initial_duration', raw=True))
                 if fileconfig.has_option(section, 'initial_duration') else 0.0)]))
    return collections.OrderedDict([('macros', macros), ('delayed', delayed)])


def macros_raw_text(raw):
    return json.dumps(raw, ensure_ascii=False, indent=1) + '\n'


def export_macros(world_name):
    worlds, scenarios, effects_base = load_inputs()
    if world_name not in worlds:
        fail('unknown world %s' % world_name)
    spec = worlds[world_name]
    if not spec.get('cfg'):
        fail('world %s has no cfg' % world_name)
    return macros_raw_text(macros_raw_dict(os.path.join(SCEN_DIR, spec['cfg'])))


# ----------------------------------------------------------------------------------------------
# Config-error cases (scenarios/config_errors.json -> expected/config_errors.json)
# ----------------------------------------------------------------------------------------------

CONFIG_ERRORS_IN = os.path.join(SCEN_DIR, 'config_errors.json')
CONFIG_ERRORS_OUT = os.path.join(EXPECTED_DIR, 'config_errors.json')
# The reason text after these markers is Python's own (an address, a parser message) and is not reproduced by
# the C++ side, so the expected text is stored cut right after the marker (Decision 6d).
_CUT_MARKERS = ('is not a valid literal: ',)
_CUT_PREFIX = "Error loading template '"


def cut_reason(text):
    for m in _CUT_MARKERS:
        i = text.find(m)
        if i >= 0:
            return text[:i + len(m)]
    if text.startswith(_CUT_PREFIX):
        i = text.find("': ")
        return text[:i + 3]
    return text


def run_config_case(case, worlds, effects_base):
    """Loads the cfg text of the case into the world `bare` with the real classes; returns the stored record."""
    import tempfile
    configfile = klipper()[0]
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, 'case.cfg')
        with open(path, 'w', encoding='utf-8', newline='\n') as f:
            f.write(case['cfg'])
        stage = {}
        try:
            World(worlds['bare'], {'jobs': [], 'start': 1000.0}, effects_base, cfg_path=path, stage_out=stage)
        except configfile.error as e:
            return collections.OrderedDict([('id', case['id']), ('stage', stage['stage']),
                                            ('error', cut_reason(str(e))),
                                            ('raw', macros_raw_dict(path))])
    fail('config case %s raised no config error' % case['id'])


def generate_config_errors():
    worlds, scenarios, effects_base = load_inputs()
    cases = load_json(CONFIG_ERRORS_IN)
    return [run_config_case(c, worlds, effects_base) for c in cases]


def config_errors_text(records):
    return json.dumps(records, ensure_ascii=False, indent=1) + '\n'


# ----------------------------------------------------------------------------------------------
# --synthetic
# ----------------------------------------------------------------------------------------------

def generate(world_filter=None):
    """{scenario id: (stream, text)} for the selected worlds."""
    worlds, scenarios, effects_base = load_inputs()
    out = collections.OrderedDict()
    for sc in scenarios:
        if world_filter and sc['world'] != world_filter:
            continue
        stream, _ = run_scenario(sc, worlds, effects_base)
        out[sc['id']] = (stream, stream_text(stream))
    if world_filter and not out:
        fail('no scenarios for world %s' % world_filter)
    return out


def generate_artifacts(world_filter=None):
    """{file name in expected/: text} of the generated files that are not streams: macros_raw.json of every world
    with a cfg (read by the C++ side instead of a config loader) and config_errors.json."""
    worlds, _, _ = load_inputs()
    out = collections.OrderedDict()
    for name, spec in worlds.items():
        if spec.get('cfg') and (not world_filter or world_filter == name):
            out[name + '.macros_raw.json'] = macros_raw_text(macros_raw_dict(os.path.join(SCEN_DIR, spec['cfg'])))
    if not world_filter or world_filter == 'bare':
        out['config_errors.json'] = config_errors_text(generate_config_errors())
    return out


def sha256_file(path):
    with open(path, 'rb') as f:
        return hashlib.sha256(f.read()).hexdigest()


def write_manifest():
    lines = ['# python %s' % PYVER]
    for name in sorted(os.listdir(EXPECTED_DIR)):
        if name.endswith('.jsonl') or name.endswith('.json'):
            rel = os.path.join('test', 'gcode_rt', 'scenarios', 'expected', name)
            lines.append('%s  %s' % (sha256_file(os.path.join(EXPECTED_DIR, name)), rel))
    with open(MANIFEST, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')


def read_manifest():
    if not os.path.exists(MANIFEST):
        return None, {}
    with open(MANIFEST, encoding='utf-8') as f:
        lines = f.read().splitlines()
    ver = lines[0][len('# python '):] if lines and lines[0].startswith('# python ') else None
    entries = {}
    for line in lines[1:]:
        if line.strip():
            h, rel = line.split('  ', 1)
            entries[os.path.basename(rel)] = h
    return ver, entries


def check_constants():
    """effects.json's not-ready text must be the literal of the pinned klippy.py (read with ast)."""
    path = os.path.join(oracle.REF_DIR, 'klippy', 'klippy.py')
    with open(path, encoding='utf-8') as f:
        tree = ast.parse(f.read())
    literal = {}
    for node in tree.body:
        if isinstance(node, ast.Assign) and len(node.targets) == 1 and isinstance(node.targets[0], ast.Name):
            if isinstance(node.value, ast.Constant) and isinstance(node.value.value, str):
                literal[node.targets[0].id] = node.value.value
    effects_base = fx_mod.Effects.load(os.path.join(HERE, 'effects.json'))
    if effects_base.constants['not_ready_message'] != literal.get('message_startup'):
        fail('effects.json not_ready_message differs from klippy.py message_startup')
    print('ok  constants: not_ready_message == klippy.py message_startup')


def do_synthetic(args):
    ver, entries = read_manifest()
    if args.check and ver is not None and ver.split('.')[:2] != PYVER.split('.')[:2]:
        fail('python %s != %s' % (PYVER, ver))
    gen = generate(args.world)
    art = generate_artifacts(args.world)
    if args.update:
        os.makedirs(EXPECTED_DIR, exist_ok=True)
        for sid, (stream, text) in gen.items():
            with open(os.path.join(EXPECTED_DIR, sid + '.jsonl'), 'w', encoding='utf-8', newline='\n') as f:
                f.write(text)
        for name, text in art.items():
            with open(os.path.join(EXPECTED_DIR, name), 'w', encoding='utf-8', newline='\n') as f:
                f.write(text)
        write_manifest()
        print('wrote %d scenarios and %d other files, manifest updated' % (len(gen), len(art)))
    if not args.check:
        return
    check_constants()
    bad = 0
    # determinism: a second generation is byte-identical
    gen2 = generate(args.world)
    for sid, (stream, text) in gen.items():
        if gen2[sid][1] != text:
            print('FAILED: %s is not deterministic' % sid)
            bad += 1
        else:
            print('ok  %s: deterministic' % sid)
    art2 = generate_artifacts(args.world)
    for name, text in art.items():
        if art2[name] != text:
            print('FAILED: %s is not deterministic' % name)
            bad += 1
        else:
            print('ok  %s: deterministic' % name)
    if 'config_errors.json' in art:
        try:
            assert_config_errors(json.loads(art['config_errors.json']))
        except AssertionError as e:
            print('FAILED: config_errors.json assert_config_errors: %s' % e)
            bad += 1
        else:
            print('ok  config_errors.json assert_config_errors')
    # assertions
    for sid, (stream, text) in gen.items():
        for fn in GLOBAL_ASSERTIONS + ASSERTIONS.get(sid, []):
            try:
                fn(stream)
            except AssertionError as e:
                print('FAILED: %s %s: %s' % (sid, fn.__name__, e))
                bad += 1
            else:
                print('ok  %s %s' % (sid, fn.__name__))
    # disk and manifest
    manifest_ver, entries = read_manifest()
    if manifest_ver is None:
        fail('scenarios.sha256 is missing: run --synthetic --update')
    for sid, (stream, text) in gen.items():
        path = os.path.join(EXPECTED_DIR, sid + '.jsonl')
        if not os.path.exists(path):
            print('FAILED: %s: no golden on disk' % sid)
            bad += 1
            continue
        with open(path, encoding='utf-8') as f:
            disk = f.read()
        if disk != text:
            print('FAILED: %s: golden on disk differs from the oracle' % sid)
            bad += 1
        elif entries.get(sid + '.jsonl') != sha256_file(path):
            print('FAILED: %s: hash differs from scenarios.sha256' % sid)
            bad += 1
        else:
            print('ok  %s: golden matches disk and manifest' % sid)
    for name, text in art.items():
        path = os.path.join(EXPECTED_DIR, name)
        if not os.path.exists(path):
            print('FAILED: %s: not on disk' % name)
            bad += 1
            continue
        with open(path, encoding='utf-8') as f:
            disk = f.read()
        if disk != text:
            print('FAILED: %s: file on disk differs from the oracle' % name)
            bad += 1
        elif entries.get(name) != sha256_file(path):
            print('FAILED: %s: hash differs from scenarios.sha256' % name)
            bad += 1
        else:
            print('ok  %s: matches disk and manifest' % name)
    if not args.world:
        all_arts = set(generate_artifacts(None))
        for extra in sorted(n for n in os.listdir(EXPECTED_DIR) if n.endswith('.json') and n not in all_arts):
            print('FAILED: expected/%s is not generated by anything' % extra)
            bad += 1
        all_ids = {s['id'] for s in load_json(os.path.join(SCEN_DIR, 'scenarios.json'))}
        on_disk = {n[:-len('.jsonl')] for n in os.listdir(EXPECTED_DIR) if n.endswith('.jsonl')}
        for extra in sorted(on_disk - all_ids):
            print('FAILED: expected/%s.jsonl has no scenario' % extra)
            bad += 1
        for extra in sorted(set(n[:-len('.jsonl')] for n in entries if n.endswith('.jsonl')) - on_disk):
            print('FAILED: manifest lists %s.jsonl, not on disk' % extra)
            bad += 1
    if bad:
        fail('%d check(s) failed' % bad)
    print('check: ok')


def do_list_unknown(world_name):
    worlds, scenarios, effects_base = load_inputs()
    if world_name not in worlds:
        fail('unknown world %s' % world_name)
    names = set()
    for sc in scenarios:
        if sc['world'] == world_name:
            _, world = run_scenario(sc, worlds, effects_base)
            names |= world.unknown
    for n in sorted(names):
        print(n)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--synthetic', action='store_true')
    ap.add_argument('--world')
    ap.add_argument('--update', action='store_true')
    ap.add_argument('--check', action='store_true')
    ap.add_argument('--list-unknown', metavar='WORLD')
    ap.add_argument('--export-macros', metavar='WORLD')
    ap.add_argument('--out')
    args = ap.parse_args()
    if args.list_unknown:
        do_list_unknown(args.list_unknown)
    elif args.export_macros:
        text = export_macros(args.export_macros)
        if args.out:
            with open(args.out, 'w', encoding='utf-8') as f:
                f.write(text)
        else:
            sys.stdout.write(text)
    elif args.synthetic:
        if args.update == args.check:
            fail('--synthetic needs exactly one of --update and --check')
        do_synthetic(args)
    else:
        ap.error('nothing to do')


if __name__ == '__main__':
    main()
