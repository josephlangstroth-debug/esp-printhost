#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Runtime oracle: drives Klipper's real gcode.py, gcode_macro.py and delayed_gcode.py.

Every non-macro command of a world is replaced by a recorder that applies the ops of effects.json;
the event stream (commands, console messages, macro enter/exit, variable changes, timers, final state)
is the golden that the C++ runtime must reproduce.  See README.md, section "Runtime oracle".

  runtime_oracle.py --synthetic [--world W] [--update | --check]
  runtime_oracle.py --probe DIR                   (a scratch scenario directory, see README.md "Probe mode")
  runtime_oracle.py --list-unknown WORLD          (WORLD may be `ratos`)
  runtime_oracle.py --export-macros WORLD [--out FILE]
  runtime_oracle.py --ratos --generate | --check | --sensitivity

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


class ScenarioInputError(Exception):
    """A scenario that cannot be run because of what it says (an override of a macro that does not exist, a value that
    is not a Python literal): the author's mistake, reported as FAILED: scenario X, never a traceback."""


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
    ('alias_udg_no_rename', ('load', 'gcode command UPDATE_DELAYED_GCODE already registered')),
    ('alias_udg_macro_first', ('load', 'gcode command UPDATE_DELAYED_GCODE already registered')),
    ('rename_target_native', ('connect', 'gcode command P_B already registered')),
    ('dup_delayed_ws', ('load', 'mux command UPDATE_DELAYED_GCODE ID D1 already registered (')),
    ('dup_mux_ws', ('load', 'mux command SET_GCODE_VARIABLE MACRO Foo already registered (')),
    ('dup_mux_ws_tab', ('load', 'mux command SET_GCODE_VARIABLE MACRO Foo already registered (')),
])


def assert_config_errors(cases):
    """expected/config_errors.json: every case raised the real class's error at the stage listed above (the three
    texts with a Python-specific reason are stored cut after the colon and space, the three duplicate-mux texts cut
    after " already registered (", since the rest is a dict with a bound-method repr)."""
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
        # JSON has no NaN: json.dumps would write the bare token NaN, which no JSON reader accepts. UPDATE_DELAYED_GCODE
        # DURATION=nan passes get_float's minval check (nan < 0. is false, gcode.py:66) and reaches the reactor as a
        # wake time, so the stream carries it as the tagged object that the C++ recording host writes as well
        if waketime != waketime:
            return collections.OrderedDict([('__nonfinite__', 'nan')])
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
        # The model has one client that registered every method. Klipper encodes the call for it before anything is
        # sent (webhooks.py call_remote_method -> ClientConnection.send, lines 399-410 and 270-278): a value that
        # json.dumps refuses (an Undefined, a bound method, a container that holds itself, a key that is not a str,
        # int, float, bool or None) is a shutdown, "json encoding error: ...", and nothing is sent; the macro runs on.
        try:
            json.dumps({'params': kwargs}, separators=(',', ':'))
        except (TypeError, ValueError) as e:
            self.world.printer.invoke_shutdown("json encoding error: %s" % (e,))
            return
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
        # The status tree is the model's whole world: an effect that sets a path under an object the context does not
        # hold (PAUSE_BASE setting pause_resume/is_paused) creates that object, and templates then see it, as they see
        # a value set under an object that exists. The C++ test kit's tree behaves the same; Klipper has no such
        # thing (its objects are fixed at config load), which is why the real contexts hold every object they use.
        st = self.world.state.status.get(name) if hasattr(self.world, 'state') else None
        if isinstance(st, dict) and name != 'webhooks':
            self.objects[name] = oracle.StatusObject(st)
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


def _same_value(a, b):
    """== for the final-status diff, except that a NaN equals a NaN (Python's nan != nan would list an untouched NaN
    status value as changed; the C++ side compares the tagged non-finite form, which is equal)."""
    return a == b or (isinstance(a, float) and isinstance(b, float) and a != a and b != b)


class World:
    def __init__(self, world_spec, sc, effects_base, scen_dir=None, cfg_path=None, stage_out=None, shared=None):
        """cfg_path overrides the world's cfg (the config-error cases); stage_out, a dict, receives
        'stage' = 'load' while the sections are built and 'connect' once klippy:connect is sent.
        shared (the RatOS world) holds what is built once and reused by every scenario: 'fileconfig' (the parsed
        config set, read only), 'ctxs' ({name: untagged printer tree}, deep-copied here) and 'templates' (compiled
        Jinja templates by source text).  Everything with state (printer, dispatcher, macros, timers) is new."""
        if stage_out is not None:
            stage_out['stage'] = 'load'
        if scen_dir is None:
            scen_dir = SCEN_DIR   # looked up now, so that --probe can point it elsewhere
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
        if shared is not None:
            ctx = copy.deepcopy(shared['ctxs'][sc['ctx']])
        else:
            ctx = contexts.untag_nonfinite(load_json(os.path.join(scen_dir, world_spec['ctx']))['printer'])
        for path, value in sc.get('ctx_patch', {}).items():
            fx_mod.set_path(ctx, path, contexts.untag_nonfinite(copy.deepcopy(value)))
        self.state = fx_mod.EffectsState(ctx)
        self.initial_status = flatten(copy.deepcopy(ctx))
        # the real macro machinery
        if shared is not None:
            self.fileconfig = shared['fileconfig']
        else:
            if cfg_path is None and world_spec.get('cfg'):
                cfg_path = os.path.join(scen_dir, world_spec['cfg'])
            self.fileconfig = read_world_config(self.configfile, cfg_path)
        self.access = {}
        root = self.configfile.ConfigWrapper(printer, self.fileconfig, self.access, 'printer')
        self.gm = self.gcode_macro_mod.load_config(root)
        if shared is not None:
            orig_from_string, cache = self.gm.env.from_string, shared['templates']
            def from_string(source, *a, **kw):
                t = cache.get(source)
                if t is None:
                    t = cache[source] = orig_from_string(source, *a, **kw)
                return t
            self.gm.env.from_string = from_string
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
        # `natives` (config-error cases only): names that stay registered although a macro renames onto them, so that
        # "rename target already exists as a native command" can be said (Klipper: 'gcode command X already registered')
        natives = set(world_spec.get('natives', []))
        for n in natives:
            if n not in names:
                names.append(n)
        for name in names:
            if name in rename_targets and name not in natives:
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
            if section not in self.macros:
                raise ScenarioInputError("overrides names '%s', which is not a gcode_macro section of world %s"
                                         % (section, sc['world']))
            m = self.macros[section]
            v = dict(m.variables)
            for var, text in vars_.items():
                try:
                    v[var] = ast.literal_eval(text)
                except (ValueError, SyntaxError, TypeError, MemoryError, RecursionError) as e:
                    raise ScenarioInputError("overrides of '%s' variable '%s': %r is not a Python literal (%s: %s)"
                                             % (section, var, text, type(e).__name__, e))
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
        # a timer exists only once klippy:ready came, so a scenario with ready false has nothing to fire; the author's
        # mistake, named by scenario like every other (generate() prints FAILED: scenario X: ...)
        raise ScenarioInputError('fire: no timer %r (timers are registered by klippy:ready: a fire job needs "ready": true '
                                 'and a delayed_gcode section of that name)' % (section,))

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
        status = collections.OrderedDict((p, now[p]) for p in sorted(now) if not _same_value(self.initial_status.get(p, object()), now[p]))
        in_script = sorted(s for s, m in self.macros.items() if m.in_script)
        self.rec.emit('final', vars=vars_, status=status,
                      idle={'mutex_held': self.printer.gcode.mutex.test(), 'in_script': in_script})


def _bare_constant(token):
    # Python's json accepts NaN, Infinity and -Infinity, which no other JSON reader does (the C++ loader refuses the
    # whole file): a non-finite number is written as the tagged object of contexts.py
    raise ValueError('the bare token %s is not JSON; write {"__nonfinite__": "nan" | "inf" | "-inf"}' % token)


def load_json(path):
    with open(path, encoding='utf-8') as f:
        try:
            return json.load(f, parse_constant=_bare_constant)
        except ValueError as e:
            fail('%s: %s' % (path, e))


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

def macros_raw_dict(cfg_path, with_order=True):
    """The macros_raw structure of a cfg file, read with the real config reader. `order` (not in the RatOS file) lists
    the section names of both kinds in config order, as Klipper loads them (a delayed_gcode section registers its
    UPDATE_DELAYED_GCODE command before a gcode_macro section that follows it, and the other way round)."""
    configfile = klipper()[0]
    fileconfig = read_world_config(configfile, cfg_path)
    out = ratos_macros_raw(fileconfig)
    if with_order:
        out['order'] = [s for s in fileconfig.sections() if s.split()[0] in ('gcode_macro', 'delayed_gcode')]
    return out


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
_CUT_MARKERS = ('is not a valid literal: ', ' already registered (')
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
        natives = case.get('natives', [])
        spec = dict(worlds['bare'], natives=natives) if natives else worlds['bare']
        try:
            World(spec, {'jobs': [], 'start': 1000.0}, effects_base, cfg_path=path, stage_out=stage)
        except configfile.error as e:
            rec = collections.OrderedDict([('id', case['id']), ('stage', stage['stage']),
                                           ('error', cut_reason(str(e))),
                                           ('raw', macros_raw_dict(path))])
            if natives:
                rec['natives'] = natives
            return rec
    fail('config case %s raised no config error (every case of config_errors.json must fail to load; a cfg that '
         'loads belongs to a world of worlds.json)' % case['id'])


def generate_config_errors():
    worlds, scenarios, effects_base = load_inputs()
    cases = load_json(CONFIG_ERRORS_IN)
    return [run_config_case(c, worlds, effects_base) for c in cases]


def config_errors_text(records):
    return json.dumps(records, ensure_ascii=False, indent=1) + '\n'


# ----------------------------------------------------------------------------------------------
# --ratos: the RatOS world and the goldens for all 193 templates (Task 18)
# ----------------------------------------------------------------------------------------------

RATOS_GOLDEN = oracle.GOLDEN_DIR
RATOS_FILES = ('macros_raw.json', 'scenarios.json', 'streams.jsonl', 'streams_noeffects.jsonl')
GOLDEN_MANIFEST = os.path.join(HERE, 'golden.sha256')
RATOS_CTXS = ('cold', 'ready', 'printing')
RATOS_SPEC = {'cfg': None, 'ctx': None, 'recorders': [], 'effects_extra': {}, 'skip_global': False}
RATOS_START = 1000.0

# notes N3 (docs/dev/macro-runtime-reference-notes.md): the 15 rename_existing lines of the pinned config, in
# config order.  --ratos --check compares them with what the raw config says.
N3_RENAME_BASES = ['PAUSE', 'RESUME', 'CANCEL_PRINT', 'M84', 'M104', 'M109', 'SET_HEATER_TEMPERATURE',
                   'TEMPERATURE_WAIT', 'SDCARD_PRINT_FILE', 'SKEW_PROFILE', 'SET_SKEW', 'SET_VELOCITY_LIMIT',
                   'BED_MESH_CALIBRATE', 'SET_GCODE_OFFSET', 'SCREWS_TILT_CALCULATE']
N3_RENAME_TARGETS = ['PAUSE_BASE', 'RESUME_BASE', 'CANCEL_PRINT_BASE', 'M84.1', 'M104.1', 'M109.1',
                     'SET_HEATER_TEMPERATURE_BASE', 'TEMPERATURE_WAIT_BASE', 'SDCARD_PRINT_FILE_BASE',
                     'SKEW_PROFILE_BASE', 'SET_SKEW_BASE', 'SET_VELOCITY_LIMIT_BASE', '_BED_MESH_CALIBRATE_BASE',
                     'SET_GCODE_OFFSET_BASE', 'SCREWS_TILT_CALCULATE_ORIG']

# the fault family: (macro, hand-case label, contexts)
FAULT_TARGETS = (('START_PRINT', 'slicer-full', ('ready',)), ('END_PRINT', 'plain', ('ready',)),
                 ('PAUSE', 'plain', ('ready', 'printing')), ('RESUME', 'plain', ('ready', 'printing')),
                 ('CANCEL_PRINT', 'plain', ('ready', 'printing')))
PERTURB_CTXS = ('ready', 'printing')
PERTURB_SEEDS = (1, 2, 3)
POOL_VALUES = ('0', '1', '-1', '7', '0.5', '215', 'abc', 'yes')
POOL_INTS = (0, 1, 2, 100)
POOL_FACTORS = (0.0, 0.5, 2.0, 10.0)
MAX_CHAIN_DEPTH = 16        # margin to kMaxFrames = 32
RATOS_SENSITIVITY_FAMILIES = ('case', 'fault', 'perturb')


def _xorshift():
    import gen_vectors
    return gen_vectors.XorShift32


def jimage(value):
    """The JSON image (tuples tagged) of a value, as the contexts and macros.json carry it."""
    return json.loads(contexts.dumps(value))


def ratos_inputs():
    """Reads the template oracle's golden files: macros.json, cases.jsonl, ctx_*.json (tuples untagged)."""
    need = ['macros.json', 'cases.jsonl'] + ['ctx_%s.json' % c for c in RATOS_CTXS]
    for n in need:
        if not os.path.exists(os.path.join(oracle.GOLDEN_DIR, n)):
            fail('%s is missing: run python3 host/tools/ratos_oracle/make_golden.py first' % n)
    macros = load_json(os.path.join(oracle.GOLDEN_DIR, 'macros.json'))
    with open(os.path.join(oracle.GOLDEN_DIR, 'cases.jsonl'), encoding='utf-8') as f:
        cases = [json.loads(line) for line in f if line.strip()]
    ctxs = {}
    for c in RATOS_CTXS:
        ctxs[c] = contexts.untag_tuples(load_json(os.path.join(oracle.GOLDEN_DIR, 'ctx_%s.json' % c))['printer'])
    return macros, cases, ctxs


def _assert_no_slash_keys(tree, where):
    def walk(o, path):
        if isinstance(o, dict):
            for k, v in o.items():
                if '/' in k:
                    fail('ctx %s: key %r contains a slash, a ctx_patch path cannot name it' % (where, path + '/' + k))
                walk(v, path + '/' + k)
    walk(tree, '')


class RatosWorld:
    """What is built once (the config set, the compiled templates, the contexts, the default images) and the
    method that runs one scenario in a fresh World with it."""
    def __init__(self, effects_base):
        configfile = klipper()[0]
        fileconfig, self.info = oracle.read_config_set(configfile)
        self.macros_json, self.cases, self.ctxs = ratos_inputs()
        for c, tree in self.ctxs.items():
            _assert_no_slash_keys(tree, c)
        self.shared = {'fileconfig': fileconfig, 'ctxs': self.ctxs, 'templates': {}}
        self.effects_base = effects_base
        # defaults, from a throw-away World, and the raw config in macros_raw form
        probe = World(RATOS_SPEC, {'ctx': 'ready', 'jobs': []}, effects_base, shared=self.shared)
        self.sections = list(probe.macros)
        self.delayed_sections = list(probe.delayed)
        self.default_image = {s: jimage(m.variables) for s, m in probe.macros.items()}
        self.rename_targets = {probe.fileconfig.get(s, 'rename_existing'): s for s in probe.fileconfig.sections()
                               if s.split()[0] == 'gcode_macro' and probe.fileconfig.has_option(s, 'rename_existing')}
        self.raw = ratos_macros_raw(fileconfig)

    def run(self, sc, effects_base=None):
        world = World(RATOS_SPEC, sc, effects_base or self.effects_base, shared=self.shared)
        for job in sc['jobs']:
            world.run_job(job)
        world.final_event()
        return world.rec.events, world


def ratos_macros_raw(fileconfig):
    """macros_raw of the whole config set, in config order (format of macros_raw_dict)."""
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


def derive_overrides(rw, ctx):
    """{section: {variable: repr text}} for every gcode_macro object of the ctx whose variable differs from the
    default (compared as JSON images), tuples untagged first (they are real tuples here)."""
    out = collections.OrderedDict()
    for name, status in ctx.items():
        if name not in rw.default_image:
            continue
        default = rw.default_image[name]
        diff = collections.OrderedDict()
        for var, value in status.items():
            if var not in default or jimage(value) != default[var]:
                diff[var] = repr(value)
        if diff:
            out[name] = diff
    return out


def _scenario(sid, family, ctx, jobs, overrides, ctx_patch=None, injections=None):
    return collections.OrderedDict([
        ('id', sid), ('world', 'ratos'), ('family', family), ('ctx', ctx), ('ready', True), ('start', RATOS_START),
        ('ctx_patch', ctx_patch or collections.OrderedDict()), ('overrides', overrides),
        ('injections', injections or []), ('jobs', jobs)])


def case_scenarios(rw):
    out = []
    base_over = {c: derive_overrides(rw, rw.ctxs[c]) for c in RATOS_CTXS}
    for case in rw.cases:
        if case['macro'].startswith('delayed_gcode '):
            jobs = [{'kind': 'fire', 'timer': case['macro']}]
        else:
            jobs = [{'kind': 'console', 'text': case['line']}]
        out.append(_scenario(case['id'], 'case', case['ctx'], jobs, copy.deepcopy(base_over[case['ctx']])))
    return out


def perturb_scenarios(rw):
    XorShift32 = _xorshift()
    gcode_mod = klipper()[1]
    keys = sorted(k for k in rw.macros_json if not k.startswith('delayed_gcode '))
    pairs = sorted((k, c) for k in keys for c in PERTURB_CTXS)
    by_id = {c['id']: c for c in rw.cases}
    out = []
    for k_index, (key, ctx_name) in enumerate(pairs):
        allp = by_id.get('%s|%s|allparams' % (key, ctx_name))
        trad = gcode_mod.GCodeDispatch.is_traditional_gcode(None, key)
        for seed in PERTURB_SEEDS:
            rng = XorShift32(20261126 + 7919 * seed + 104729 * k_index)
            # 1. parameters, by name: a drop draw, then (kept) a value draw
            line = key
            if allp is not None:
                kept = {}
                for name in sorted(allp['params']):
                    if rng.below(3) == 0:
                        continue
                    kept[name] = POOL_VALUES[rng.below(len(POOL_VALUES))]
                parts = [('%s%s' if trad and len(n) == 1 else '%s=%s') % (n, kept[n])
                         for n in allp['params'] if n in kept]
                if parts:
                    line = key + ' ' + ' '.join(parts)
            # 2. ctx leaves, by path: a 1-in-6 draw, then the replacement draw
            ctx = rw.ctxs[ctx_name]
            patch = collections.OrderedDict()
            flat = flatten(ctx)
            for path in sorted(flat):
                v = flat[path]
                if isinstance(v, bool):
                    if rng.below(6) == 0:
                        patch[path] = not v
                elif isinstance(v, int):
                    if rng.below(6) == 0:
                        patch[path] = POOL_INTS[rng.below(len(POOL_INTS))]
                elif isinstance(v, float):
                    if rng.below(6) == 0:
                        patch[path] = v * POOL_FACTORS[rng.below(len(POOL_FACTORS))]
            patched = copy.deepcopy(ctx)
            for path, value in patch.items():
                fx_mod.set_path(patched, path, copy.deepcopy(value))
            out.append(_scenario('perturb:%s:%s:%d' % (key, ctx_name, seed), 'perturb', ctx_name,
                                 [{'kind': 'console', 'text': line}], derive_overrides(rw, patched), patch))
    return out


def fault_scenarios(rw, case_runs):
    """case_runs: {case id: world} of the uninjected runs (their recorder call counts)."""
    out = []
    by_id = {c['id']: c for c in rw.cases}
    base = {}
    for macro, label, ctxs_ in FAULT_TARGETS:
        for ctx_name in ctxs_:
            cid = '%s|%s|hand:%s' % (macro, ctx_name, label)
            if cid not in by_id:
                fail('fault family: no case %s' % cid)
            n = case_runs[cid].counts['*']
            for nth in range(1, n + 1):
                sc = _scenario('fault:%s:%s:%d' % (macro, ctx_name, nth), 'fault', ctx_name,
                               [{'kind': 'console', 'text': by_id[cid]['line']}],
                               derive_overrides(rw, rw.ctxs[ctx_name]), None,
                               [{'cmd': '*', 'nth': nth, 'message': 'inject failed', 'kind': 'command'}])
                out.append(sc)
    return out


def effects_off(effects_base):
    return fx_mod.Effects(effects_base.constants, {n: [] for n in effects_base.commands})


def ratos_generate(effects_base=None):
    """Runs everything.  Returns a dict: scenarios, streams, streams_noeffects ({id: stream}), unknown (names),
    counts ({id: recorder calls}), rw, texts ({file: text})."""
    if effects_base is None:
        effects_base = fx_mod.Effects.load(os.path.join(HERE, 'effects.json'))
    rw = RatosWorld(effects_base)
    off = effects_off(effects_base)
    scenarios = case_scenarios(rw)
    case_runs = {}
    streams, streams_off, counts = collections.OrderedDict(), collections.OrderedDict(), {}
    unknown = set()

    def run_all(scs, keep_worlds):
        for sc in scs:
            stream, world = rw.run(sc)
            streams[sc['id']] = stream
            counts[sc['id']] = world.counts['*']
            unknown.update(world.unknown)
            if keep_worlds:
                case_runs[sc['id']] = world
            stream_off, world_off = rw.run(sc, off)
            streams_off[sc['id']] = stream_off
            unknown.update(world_off.unknown)

    run_all(scenarios, True)
    faults = fault_scenarios(rw, case_runs)
    perturbs = perturb_scenarios(rw)
    run_all(faults, False)
    run_all(perturbs, False)
    scenarios = scenarios + faults + perturbs
    texts = collections.OrderedDict()
    texts['macros_raw.json'] = macros_raw_text(rw.raw)
    texts['scenarios.json'] = '[\n' + ',\n'.join(json.dumps(s, ensure_ascii=False, separators=(',', ':'))
                                                 for s in scenarios) + '\n]\n'
    texts['streams.jsonl'] = ''.join(
        json.dumps(contexts.tag_tuples({'id': sid, 'events': ev}), ensure_ascii=False, separators=(',', ':')) + '\n'
        for sid, ev in streams.items())
    texts['streams_noeffects.jsonl'] = ''.join(
        json.dumps(contexts.tag_tuples({'id': sid, 'events': ev}), ensure_ascii=False, separators=(',', ':')) + '\n'
        for sid, ev in streams_off.items())
    return {'scenarios': scenarios, 'streams': streams, 'streams_noeffects': streams_off, 'unknown': unknown,
            'counts': counts, 'rw': rw, 'texts': texts, 'effects_base': effects_base}


def write_ratos(texts):
    os.makedirs(RATOS_GOLDEN, exist_ok=True)
    for name, text in texts.items():
        with open(os.path.join(RATOS_GOLDEN, name), 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)


def _ev_macro_depth(stream):
    depth = best = 0
    for ev in stream:
        if ev['e'] == 'macro':
            depth += 1 if ev['phase'] == 'enter' else -1
            best = max(best, depth)
    return best


def check_ratos(gen):
    """The assertions of the RatOS world (plan Task 18, step 1).  Returns the number of failures."""
    rw, scenarios, streams = gen['rw'], gen['scenarios'], gen['streams']
    effects_base = gen['effects_base']
    bad = 0

    def ok(msg):
        print('ok  ratos: ' + msg)

    def no(msg):
        nonlocal bad
        bad += 1
        print('FAILED: ratos: ' + msg)

    # Python major.minor equals the manifest's
    ver, _ = read_manifest()
    if ver is not None and ver.split('.')[:2] != PYVER.split('.')[:2]:
        no('python %s != %s' % (PYVER, ver))
    else:
        ok('python %s (manifest %s)' % (PYVER, ver))
    # the macro counts, computed from the oracle's own config set
    info = rw.info
    non_delayed = [k for k in rw.macros_json if not k.startswith('delayed_gcode ')]
    dups = sum(n - 1 for n in info['duplicates'].values())
    if (len(non_delayed) == info['macro_distinct'] == len(rw.sections) and
            len(rw.delayed_sections) == info['delayed_distinct'] and len(rw.macros_json) == len(non_delayed) + len(rw.delayed_sections)):
        ok('templates: %d gcode_macro + %d delayed_gcode = %d (distinct sections of oracle.read_config_set; '
           '%d [gcode_macro headers, %d of them redefine an earlier section)'
           % (len(non_delayed), len(rw.delayed_sections), len(rw.macros_json), info['macro_sections'], dups))
    else:
        no('macro counts disagree: macros.json %d non-delayed, config set %d distinct, world %d' %
           (len(non_delayed), info['macro_distinct'], len(rw.sections)))
    # scenario counts: 936 cases + the fault matrix + 1,128
    fam = collections.Counter(s['family'] for s in scenarios)
    want_perturb = len(non_delayed) * len(PERTURB_CTXS) * len(PERTURB_SEEDS)
    want_fault = sum(gen['counts'][('%s|%s|hand:%s' % (m, c, l))] for m, l, cs in FAULT_TARGETS for c in cs)
    if fam['case'] == 936 == len(rw.cases) and fam['perturb'] == 1128 == want_perturb and fam['fault'] == want_fault:
        ok('scenarios: %d case + %d fault + %d perturb = %d' % (fam['case'], fam['fault'], fam['perturb'], len(scenarios)))
    else:
        no('scenario counts %s (want case 936, fault %d, perturb 1128)' % (dict(fam), want_fault))
    ids = [s['id'] for s in scenarios]
    if len(set(ids)) != len(ids):
        no('duplicate scenario ids')
    # the 15 rename bases, from the raw config
    bases = [m['section'].split(None, 1)[1].upper() for m in rw.raw['macros'] if m['rename_existing']]
    targets = [m['rename_existing'] for m in rw.raw['macros'] if m['rename_existing']]
    # N3 lists the 15 pairs "in config order" of the files; the order of the sections of the merged config set (the
    # order in which the renames happen at connect) is different, so the pairs are compared as a mapping.
    if dict(zip(bases, targets)) != dict(zip(N3_RENAME_BASES, N3_RENAME_TARGETS)) or len(bases) != 15:
        no('rename bases/targets of the raw config differ from notes N3: %s -> %s' % (bases, targets))
    else:
        ok('the 15 rename pairs equal the 15 + 15 of notes N3 (as a mapping; the order of the merged config set is '
           'not the order N3 lists: %s)' % ('same' if bases == N3_RENAME_BASES else 'different'))
    missing = [b for b in bases if b not in effects_base.commands]
    if missing:
        no('effects.json has no recorder for the rename bases %s' % missing)
    else:
        ok('every rename base has a recorder entry')
    clash = [t for t in targets if t in ('M110', 'M112', 'M115', 'RESTART', 'FIRMWARE_RESTART', 'ECHO', 'STATUS', 'HELP')]
    clash += [n for n in effects_base.commands if n in ('M110', 'M112', 'M115', 'RESTART', 'FIRMWARE_RESTART', 'ECHO', 'STATUS', 'HELP')]
    if clash:
        no('names that belong to the dispatcher builtins: %s' % clash)
    # assert_post_state on every stream
    n_bad = 0
    for sid, stream in streams.items():
        try:
            assert_post_state(stream)
        except AssertionError as e:
            n_bad += 1
            if n_bad <= 5:
                print('FAILED: ratos: %s assert_post_state: %s' % (sid, e))
    if n_bad:
        no('assert_post_state failed for %d streams' % n_bad)
    else:
        ok('assert_post_state holds for all %d streams (and the %d effects-off streams)' % (len(streams), len(gen['streams_noeffects'])))
        for sid, stream in gen['streams_noeffects'].items():
            try:
                assert_post_state(stream)
            except AssertionError as e:
                no('%s (effects off) assert_post_state: %s' % (sid, e))
                break
    # every override round-trips
    n_over = 0
    for sc in scenarios:
        ctx = copy.deepcopy(rw.ctxs[sc['ctx']])
        for path, value in sc['ctx_patch'].items():
            fx_mod.set_path(ctx, path, copy.deepcopy(value))
        for section, vars_ in sc['overrides'].items():
            for var, text in vars_.items():
                n_over += 1
                try:
                    back = ast.literal_eval(text)
                except Exception as e:
                    no('%s: override %s.%s does not parse: %s' % (sc['id'], section, var, e))
                    continue
                if repr(back) != text or jimage(back) != jimage(ctx[section][var]):
                    no('%s: override %s.%s does not round-trip' % (sc['id'], section, var))
    ok('%d override texts round-trip through ast.literal_eval' % n_over)
    # no unknown command in a ready-context case stream
    unknown = []
    for sc in scenarios:
        if sc['family'] == 'case' and sc['ctx'] == 'ready':
            for ev in streams[sc['id']]:
                if ev['e'] == 'say' and ev['text'].startswith('// Unknown command:'):
                    unknown.append((sc['id'], ev['text']))
    if unknown:
        no('unknown commands in ready-context case streams: %s' % unknown[:5])
    else:
        ok('no "Unknown command" in any ready-context case stream')
    # macro chain depth, and an internal error anywhere is a bug of the world, not a finding
    depth = max((_ev_macro_depth(s), sid) for sid, s in streams.items())
    cmd_depth = max((ev['depth'], sid) for sid, s in streams.items() for ev in s if ev['e'] == 'cmd')
    if depth[0] > MAX_CHAIN_DEPTH:
        no('macro chain depth %d (%s) exceeds %d' % (depth[0], depth[1], MAX_CHAIN_DEPTH))
    else:
        ok('maximum macro chain depth %d (scenario %s; deepest cmd event depth %d), limit %d, kMaxFrames 32'
           % (depth[0], depth[1], cmd_depth[0], MAX_CHAIN_DEPTH))
    # Review Focus 5: the ASCII-only deviation (upper(), strip()) must not touch the corpus.  A non-ASCII character
    # on a traditional command line matters only if Python's Unicode upper() or whitespace rules treat it
    # differently from the ASCII-only ones; the characters that occur are listed.
    gcode_mod = klipper()[1]
    affected, harmless, seen = [], 0, collections.Counter()
    for sid, stream in streams.items():
        for ev in stream:
            if ev['e'] == 'cmd' and any(ord(ch) > 127 for ch in ev['line']):
                if gcode_mod.GCodeDispatch.is_traditional_gcode(None, ev['cmd']):
                    chars = [ch for ch in ev['line'] if ord(ch) > 127]
                    seen.update('U+%04X' % ord(ch) for ch in chars)
                    if any(ch.upper() != ch or ch.lower() != ch or ch.isspace() for ch in chars):
                        affected.append((sid, ev['cmd']))
                    else:
                        harmless += 1
    if affected:
        no('traditional command lines whose non-ASCII characters change under Python upper()/strip(): %s' % affected[:5])
    else:
        ok('traditional command lines with non-ASCII characters: %d, all of them characters that Python upper() and '
           'strip() leave alone (%s)' % (harmless, ', '.join('%s x%d' % kv for kv in sorted(seen.items())) or 'none'))
    internal = [(sid, ev['text']) for sid, s in streams.items() for ev in s
                if ev['e'] == 'say' and 'Internal error' in ev['text']]
    if internal:
        no('internal errors (a bug of the world): %s' % internal[:3])
    else:
        ok('no internal error in any stream')
    return bad


def ratos_sensitivity(gen):
    """How many scenarios differ between streams.jsonl and streams_noeffects.jsonl once the `fx` of cmd events
    and the `status` of the final event (both are the effects themselves) are ignored."""
    def strip(stream):
        out = []
        for ev in stream:
            if ev['e'] == 'cmd':
                ev = {k: v for k, v in ev.items() if k != 'fx'}
            elif ev['e'] == 'final':
                ev = {k: v for k, v in ev.items() if k != 'status'}
            out.append(ev)
        return out
    diff = collections.Counter()
    total = collections.Counter()
    for sc in gen['scenarios']:
        fam = sc['family']
        total[fam] += 1
        if strip(gen['streams'][sc['id']]) != strip(gen['streams_noeffects'][sc['id']]):
            diff[fam] += 1
    return total, diff


def do_ratos(args):
    gen = ratos_generate()
    texts = gen['texts']
    if gen['unknown']:
        print('note: commands dispatched while ready that nothing registers (add them to effects.json): %s'
              % ', '.join(sorted(gen['unknown'])))
    if args.generate:
        write_ratos(texts)
        print('wrote %s (%d scenarios)' % (', '.join(texts), len(gen['scenarios'])))
    if args.check:
        bad = check_ratos(gen)
        gen2 = ratos_generate()
        for name, text in texts.items():
            if gen2['texts'][name] != text:
                print('FAILED: ratos: %s is not deterministic' % name)
                bad += 1
            else:
                print('ok  ratos: %s deterministic (%d bytes)' % (name, len(text.encode('utf-8'))))
            path = os.path.join(RATOS_GOLDEN, name)
            if not os.path.exists(path):
                print('FAILED: ratos: %s is not on disk: run --ratos --generate' % name)
                bad += 1
            elif open(path, encoding='utf-8').read() != text:
                print('FAILED: ratos: %s on disk differs from the oracle' % name)
                bad += 1
        if bad:
            fail('%d check(s) failed' % bad)
        print('check: ok')
    if args.sensitivity:
        total, diff = ratos_sensitivity(gen)
        for fam in RATOS_SENSITIVITY_FAMILIES:
            print('sensitivity %-8s %5d of %5d scenarios differ with the effects disabled' % (fam, diff[fam], total[fam]))
        print('sensitivity total    %5d of %5d' % (sum(diff.values()), sum(total.values())))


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
        try:
            stream, _ = run_scenario(sc, worlds, effects_base)
        except klipper()[0].error as e:
            # a world is a config that loads: the config-error cases are config_errors.json, one cfg per case
            fail('scenario %s: world %s does not load: %s (a config that is meant to fail goes into '
                 'config_errors.json, not into a world)' % (sc['id'], sc['world'], e))
        except ScenarioInputError as e:
            fail('scenario %s: %s' % (sc['id'], e))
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
    if (not world_filter or world_filter == 'bare') and os.path.exists(CONFIG_ERRORS_IN) and 'bare' in worlds:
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


def set_scenario_dir(path):
    """Points every input and output of the synthetic machinery at another directory laid out like
    host/test/gcode_rt/scenarios (the globals are read when a function runs, never bound earlier)."""
    global SCEN_DIR, EXPECTED_DIR, MANIFEST, CONFIG_ERRORS_IN, CONFIG_ERRORS_OUT
    SCEN_DIR = os.path.abspath(path)
    EXPECTED_DIR = os.path.join(SCEN_DIR, 'expected')
    MANIFEST = os.path.join(SCEN_DIR, 'scenarios.sha256')
    CONFIG_ERRORS_IN = os.path.join(SCEN_DIR, 'config_errors.json')
    CONFIG_ERRORS_OUT = os.path.join(EXPECTED_DIR, 'config_errors.json')


def do_probe(path):
    """--probe DIR: the --synthetic --update code path on DIR; writes DIR/expected/<id>.jsonl and
    DIR/expected/<world>.macros_raw.json (and config_errors.json when DIR has the input), no manifest."""
    if not os.path.isdir(path):
        fail('--probe: %s is not a directory' % path)
    set_scenario_dir(path)
    for name in ('worlds.json', 'scenarios.json'):
        if not os.path.exists(os.path.join(SCEN_DIR, name)):
            fail('--probe: %s has no %s' % (SCEN_DIR, name))
    _, scenarios, _ = load_inputs()
    for sc in scenarios:
        sid = sc['id']
        if not sid or sid != os.path.basename(sid) or sid.startswith('.') or '\0' in sid:
            fail('scenario id %r cannot be a file name' % sid)
    gen = generate()
    art = generate_artifacts()
    os.makedirs(EXPECTED_DIR, exist_ok=True)
    for sid, (stream, text) in gen.items():
        with open(os.path.join(EXPECTED_DIR, sid + '.jsonl'), 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
    for name, text in art.items():
        with open(os.path.join(EXPECTED_DIR, name), 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
    print('probe %s: wrote %d scenarios and %d other files to %s' % (SCEN_DIR, len(gen), len(art), EXPECTED_DIR))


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
    if world_name == 'ratos':
        for n in sorted(ratos_generate()['unknown']):
            print(n)
        return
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
    ap.add_argument('--probe', metavar='DIR')
    ap.add_argument('--world')
    ap.add_argument('--update', action='store_true')
    ap.add_argument('--check', action='store_true')
    ap.add_argument('--list-unknown', metavar='WORLD')
    ap.add_argument('--export-macros', metavar='WORLD')
    ap.add_argument('--out')
    ap.add_argument('--ratos', action='store_true')
    ap.add_argument('--generate', action='store_true')
    ap.add_argument('--sensitivity', action='store_true')
    args = ap.parse_args()
    if args.probe:
        if args.synthetic or args.ratos or args.update or args.check or args.world:
            fail('--probe DIR stands alone')
        do_probe(args.probe)
    elif args.ratos:
        if not (args.generate or args.check or args.sensitivity):
            fail('--ratos needs --generate, --check or --sensitivity')
        do_ratos(args)
    elif args.list_unknown:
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
