#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Jinja2 oracle: renders RatOS macros through Klipper's own gcode_macro.py.

The Jinja environment, the template wrapper, GCodeMacro, DelayedGcode, the config reader (with
its include and comment rules) and the G-code parser are the real modules from the pinned
Rat-OS/klipper commit (host/test/ratos/ref/klippy/, see fetch_refs.py), imported unchanged. Only
the printer, reactor and webhooks objects are mocked, as thinly as the real modules allow.

  oracle.py --generate           write host/test/ratos/golden/ (macros.json, ctx_*.json, cases.jsonl)
  oracle.py --check              regenerate in memory, compare with the files on disk, print the counts
  oracle.py --eval TEXT --ctx ready [--param NAME=VALUE ...] [--macro NAME]
                                 render TEXT exactly as Klipper's Jinja would; prints the output
                                 (stdout) or the error (stderr, exit status 1)

Run it with host/tools/ratos_oracle/.venv/bin/python (make_golden.py creates the venv); started
with any other interpreter it re-executes itself under the venv's.
"""
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
REF_DIR = os.path.join(REPO_ROOT, 'host', 'test', 'ratos', 'ref')
GOLDEN_DIR = os.path.join(REPO_ROOT, 'host', 'test', 'ratos', 'golden')
VENV_PY = os.path.join(HERE, '.venv', 'bin', 'python')

try:
    import jinja2
except ImportError:
    if os.path.exists(VENV_PY) and not os.environ.get('RATOS_ORACLE_REEXEC'):
        os.environ['RATOS_ORACLE_REEXEC'] = '1'
        os.execv(VENV_PY, [VENV_PY, '-I', os.path.abspath(__file__)] + sys.argv[1:])
    raise SystemExit('jinja2 is not installed: run `python3 host/tools/ratos_oracle/make_golden.py` first '
                     '(it creates host/tools/ratos_oracle/.venv)')

sys.path.insert(0, HERE)     # python -I does not put the script directory on the path

import argparse, ast, collections, copy, importlib.util, json, logging, re, traceback

import contexts

logging.disable(logging.CRITICAL)      # the real modules log tracebacks for every failing render

CTX_NAMES = ('cold', 'ready', 'printing')


# ----------------------------------------------------------------------------------------------
# The real Klipper modules
# ----------------------------------------------------------------------------------------------

def load_ref_module(name, relpath):
    path = os.path.join(REF_DIR, 'klippy', relpath)
    if not os.path.exists(path):
        raise SystemExit('missing %s: run fetch_refs.py (or make_golden.py)' % path)
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod            # so that exception classes print as "gcode.CommandError"
    spec.loader.exec_module(mod)
    return mod


def load_klipper():
    configfile = load_ref_module('configfile', 'configfile.py')
    gcode = load_ref_module('gcode', 'gcode.py')
    gcode_macro = load_ref_module('gcode_macro', 'gcode_macro.py')
    delayed_gcode = load_ref_module('delayed_gcode', 'delayed_gcode.py')
    return configfile, gcode, gcode_macro, delayed_gcode


# ----------------------------------------------------------------------------------------------
# The mock printer: just enough for gcode_macro.py, delayed_gcode.py, configfile.py and gcode.py
# ----------------------------------------------------------------------------------------------

_SENTINEL = object()


class MockReactor:
    NEVER = 9999999999999999.
    def monotonic(self):
        return 0.0
    def mutex(self):
        class M:
            def __enter__(self): return self
            def __exit__(self, *a): return False
        return M()


class StatusObject:
    """A printer object whose get_status() is plain data from the context."""
    def __init__(self, status):
        self.status = status
    def get_status(self, eventtime=None):
        return self.status


class MockWebhooks:
    def __init__(self, printer, status=_SENTINEL):
        self.printer = printer
        if status is not _SENTINEL:
            self.status = status
            self.get_status = self._get_status
    def _get_status(self, eventtime=None):
        return self.status
    def call_remote_method(self, method, **kwargs):
        self.printer.actions.append(['action_call_remote_method', {'method': method, 'kwargs': kwargs}])


def make_mock_classes(gcode_mod):
    """Subclass the real GCodeDispatch and CommandError."""

    class RaisedCommandError(gcode_mod.CommandError):
        """What printer.command_error constructs: action_raise_error(msg) does `raise printer.command_error(msg)`.
        Recording it here keeps the real _action_raise_error untouched."""
        printer = None
        def __init__(self, *args):
            super().__init__(*args)
            if RaisedCommandError.printer is not None:
                RaisedCommandError.printer.actions.append(['action_raise_error', str(args[0]) if args else ''])
    RaisedCommandError.__name__ = RaisedCommandError.__qualname__ = 'CommandError'
    RaisedCommandError.__module__ = 'gcode'

    class Dispatch(gcode_mod.GCodeDispatch):
        """The real dispatcher (command registry, is_traditional_gcode, G-code line parsing), except that
        the G-code a macro renders is recorded instead of being executed, and respond_info is recorded."""
        last_script = None
        def __init__(self, printer):
            super().__init__(printer)
        def run_script_from_command(self, script):
            self.last_script = script
        def run_script(self, script):
            self.last_script = script
        def respond_info(self, msg, log=True):
            self.printer.actions.append(['action_respond_info', msg])
        # The real GCodeDispatch has a get_status ({'commands': ...}); ctx files must be the only source of
        # status data, so hide it from GetStatusWrapper.
        @property
        def get_status(self):
            raise AttributeError('get_status')

    return RaisedCommandError, Dispatch


class MockPrinter:
    def __init__(self, mods):
        self.configfile, self.gcode_mod, self.gcode_macro_mod, self.delayed_mod = mods
        self.config_error = self.configfile.error
        self.command_error, dispatch_cls = make_mock_classes(self.gcode_mod)
        self.command_error.printer = self
        self.actions = []
        self.reactor = MockReactor()
        self.objects = {}
        self.gcode = dispatch_cls(self)
        self.objects['gcode'] = self.gcode
    # --- the parts of klippy/printer.py that the real modules call
    def get_reactor(self):
        return self.reactor
    def get_start_args(self):
        return {}
    def register_event_handler(self, event, callback):
        pass
    def lookup_object(self, name, default=_SENTINEL):
        if name in self.objects:
            return self.objects[name]
        if default is not _SENTINEL:
            return default
        raise self.config_error("Unknown config object '%s'" % (name,))
    def lookup_objects(self, module=None):
        return list(self.objects.items())
    def load_object(self, config, section, default=_SENTINEL):
        return self.lookup_object(section)
    def invoke_shutdown(self, msg):
        prefix = 'Shutdown due to '
        self.actions.append(['action_emergency_stop', msg[len(prefix):] if msg.startswith(prefix) else msg])


# ----------------------------------------------------------------------------------------------
# Reading the config set with Klipper's own include and comment rules
# ----------------------------------------------------------------------------------------------

def read_config_set(configfile_mod):
    """Returns (fileconfig, info). info: header counts, per-macro defining files."""
    cfgdir = os.path.join(REF_DIR, 'config')
    sectcre = configfile_mod.configparser.RawConfigParser.SECTCRE
    headers = []                      # [(section name, file relative to config dir, has gcode option)]

    class Reader(configfile_mod.ConfigFileReader):
        def append_fileconfig(self, fileconfig, data, filename):
            # data is what Klipper hands to configparser: comments already stripped, includes cut out
            cur = None
            for line in data.split('\n'):
                if line[:1] == '[':
                    mo = sectcre.match(line)
                    if mo:
                        cur = [mo.group('header'), os.path.relpath(filename, cfgdir), False]
                        if cur[1] != 'RatOS.cfg':        # the synthetic root file: overlay, not part of the set
                            headers.append(cur)
                        continue
                if cur is not None and re.match(r'gcode\s*[:=]', line):
                    cur[2] = True
            return super().append_fileconfig(fileconfig, data, filename)

    root_text = contexts.root_config_text()
    fileconfig = Reader().build_fileconfig_with_includes(root_text, os.path.join(cfgdir, 'RatOS.cfg'))
    macro_headers = [h for h in headers if h[0].startswith('gcode_macro ')]
    delayed_headers = [h for h in headers if h[0].startswith('delayed_gcode ')]
    info = {
        'macro_sections': len(macro_headers),
        'macro_distinct': len([s for s in fileconfig.sections() if s.startswith('gcode_macro ')]),
        'delayed_sections': len(delayed_headers),
        'delayed_distinct': len([s for s in fileconfig.sections() if s.startswith('delayed_gcode ')]),
        'sections_total': len(fileconfig.sections()),
        'duplicates': collections.Counter(h[0] for h in macro_headers),
        'files': {},
    }
    for h in macro_headers + delayed_headers:
        info['files'].setdefault(h[0], []).append((h[1], h[2]))
    return fileconfig, info


# ----------------------------------------------------------------------------------------------
# The world: real GCodeMacro / DelayedGcode objects built from the config
# ----------------------------------------------------------------------------------------------

def find_lossy(value, path, out):
    """Python values that JSON cannot carry unchanged (namedtuples, non-str dict keys, sets...). Plain tuples are
    tagged ({"__tuple__": [...]}) and are not lossy."""
    if type(value) is tuple:
        # carried faithfully since the tuple tag (contexts.TUPLE_TAG): not lossy any more, but its items may be
        for i, v in enumerate(value):
            find_lossy(v, '%s[%d]' % (path, i), out)
    elif isinstance(value, tuple):
        out.append((path, type(value).__name__))   # a namedtuple: JSON would make it a plain list
    elif isinstance(value, list):
        for i, v in enumerate(value):
            find_lossy(v, '%s[%d]' % (path, i), out)
    elif isinstance(value, dict):
        for k, v in value.items():
            if not isinstance(k, str):
                out.append((path, 'non-string dict key %r' % (k,)))
            find_lossy(v, '%s[%r]' % (path, k), out)
    elif isinstance(value, float):
        if value != value or value in (float('inf'), float('-inf')):
            out.append((path, 'non-finite float'))
    elif value is None or isinstance(value, (bool, int, float, str)):
        pass
    else:
        out.append((path, type(value).__name__))


class World:
    def __init__(self):
        mods = load_klipper()
        self.mods = mods
        self.configfile, self.gcode_mod, self.gcode_macro_mod, self.delayed_mod = mods
        self.printer = MockPrinter(mods)
        self.fileconfig, self.info = read_config_set(self.configfile)
        self.access = {}                                  # Klipper's access tracking: (section, option) -> value
        root = self.configfile.ConfigWrapper(self.printer, self.fileconfig, self.access, 'printer')
        self.root_config = root
        # real PrinterGCodeMacro (owns the Jinja environment) ...
        self.gm = self.gcode_macro_mod.load_config(root)
        self.printer.objects['gcode_macro'] = self.gm
        # ... and one real GCodeMacro / DelayedGcode per section, in config order
        self.macros = collections.OrderedDict()           # section name -> GCodeMacro
        self.delayed = collections.OrderedDict()          # section name -> DelayedGcode
        for section in self.fileconfig.sections():
            prefix = section.split()[0]
            if prefix == 'gcode_macro':
                cw = self.configfile.ConfigWrapper(self.printer, self.fileconfig, self.access, section)
                self.macros[section] = self.gcode_macro_mod.GCodeMacro(cw)
            elif prefix == 'delayed_gcode':
                cw = self.configfile.ConfigWrapper(self.printer, self.fileconfig, self.access, section)
                self.delayed[section] = self.delayed_mod.DelayedGcode(cw)
        # Klipper's own raw-config status (PrinterConfig._build_status_config)
        pc = self.configfile.PrinterConfig(self.printer)
        pc._build_status_config(self.root_config)
        self.raw_config = pc.status_raw_config
        self.macro_defaults = collections.OrderedDict(
            (s, copy.deepcopy(m.variables)) for s, m in self.macros.items())
        self.lossy = []
        self.lossy_vars = collections.OrderedDict()       # (section, variable) -> the Python default value
        for s, vars_ in self.macro_defaults.items():
            find_lossy(vars_, s, self.lossy)
            for var, value in vars_.items():
                found = []
                find_lossy(value, var, found)
                if found:
                    self.lossy_vars[(s, var)] = value
        # contexts: built in memory, passed through JSON exactly as the files will be
        built = contexts.build_contexts(self)
        self.context_texts = collections.OrderedDict((n, contexts.dumps(built[n], indent=1)) for n in CTX_NAMES)
        self.contexts = collections.OrderedDict((n, json.loads(t)) for n, t in self.context_texts.items())

    # --- macros.json
    def macro_key(self, section):
        prefix, name = section.split(None, 1)
        return name.upper() if prefix == 'gcode_macro' else '%s %s' % (prefix, name)

    def macros_json(self):
        out = {}
        cfgdir = os.path.join(REF_DIR, 'config')
        for section, m in self.macros.items():
            key = self.macro_key(section)
            if key in out:
                raise SystemExit('two macro sections map to the same name %s' % key)
            files = self.info['files'][section]
            defining = [f for f, has_gcode in files if has_gcode] or [f for f, _ in files]
            out[key] = {
                'gcode': self.fileconfig.get(section, 'gcode'),
                'variables': json.loads(contexts.dumps(m.variables)),
                'rename_existing': m.rename_existing,
                'file': defining[-1],
                'files': [f for f, _ in files],
            }
        for section, d in self.delayed.items():
            files = self.info['files'][section]
            out[self.macro_key(section)] = {
                'gcode': self.fileconfig.get(section, 'gcode'),
                'variables': {},
                'rename_existing': None,
                'file': files[-1][0],
                'files': [f for f, _ in files],
            }
        return collections.OrderedDict(sorted(out.items()))

    # --- running one case
    def reset(self, ctx_name, faithful=False):
        """faithful=True puts the original Python values (tuples) back into macro variables that JSON turned
        into lists, wherever the context still holds the default; used only to flag cases whose output
        would differ from real Klipper because of that mapping."""
        ctx = self.contexts[ctx_name]['printer']
        p = self.printer
        p.actions = []
        p.gcode.last_script = None
        objs = {'gcode': p.gcode, 'gcode_macro': self.gm}
        for name, status in ctx.items():
            if name in self.macros:
                m = self.macros[name]
                m.variables = contexts.untag_tuples(copy.deepcopy(status))   # tagged tuples become real tuples again
                if faithful:
                    for (sec, var), orig in self.lossy_vars.items():
                        if sec == name and var in m.variables and m.variables[var] == json.loads(json.dumps(orig)):
                            m.variables[var] = copy.deepcopy(orig)
                m.in_script = False
                objs[name] = m
            elif name == 'webhooks':
                objs[name] = MockWebhooks(p, contexts.untag_tuples(copy.deepcopy(status)))
            else:
                objs[name] = StatusObject(contexts.untag_tuples(copy.deepcopy(status)))
        if 'webhooks' not in objs:
            objs['webhooks'] = MockWebhooks(p)
        p.objects = objs

    def parse_line(self, line):
        """(command, params, rawparams) exactly as the real GCodeDispatch parses a G-code line."""
        got = {}
        d = self.gcode_mod.GCodeDispatch
        shim = _Shim(self.printer)
        disp = d(shim)
        def capture(gcmd):
            got['cmd'] = gcmd.get_command()
            got['params'] = dict(gcmd.get_command_parameters())
            got['raw'] = gcmd.get_raw_command_parameters()
        cmd = re.split(r'\s', line.strip().upper(), 1)[0]
        disp.register_command(cmd, capture, when_not_ready=True)
        disp._process_commands([line], need_ack=False)
        return got['cmd'], got['params'], got['raw']

    def run(self, ctx_name, key, params, rawparams, faithful=False):
        """Run one macro (or delayed_gcode template) in a context. Returns the case result fields."""
        self.reset(ctx_name, faithful)
        p = self.printer
        try:
            if key.startswith('delayed_gcode '):
                # the real timer does gcode.run_script(self.timer_gcode.render())
                out = self.delayed[key].timer_gcode.render()
            else:
                section = next(s for s in self.macros if self.macro_key(s) == key)
                alias = key
                cmdline = alias + (' ' + rawparams if rawparams else '')
                gcmd = self.gcode_mod.GCodeCommand(p.gcode, alias, cmdline, dict(params), False)
                self.macros[section].cmd(gcmd)
                out = p.gcode.last_script
            return {'ok': True, 'kind': 'ok', 'out': out, 'error': '', 'exc_type': '', 'actions': p.actions}
        except Exception as e:
            ctxe = e.__context__
            if isinstance(ctxe, p.command_error):
                kind, exc_type = 'raise_error', ''
            else:
                kind = 'exception'
                c = ctxe if ctxe is not None else e
                exc_type = '%s.%s' % (type(c).__module__, type(c).__qualname__)
            return {'ok': False, 'kind': kind, 'out': '', 'error': str(e), 'exc_type': exc_type, 'actions': p.actions}

    # --- --eval
    def eval_template(self, text, ctx_name, params, macro=None):
        self.reset(ctx_name)
        p = self.printer
        wrapper = self.gcode_macro_mod.TemplateWrapper(p, self.gm.env, 'eval', text)
        kw = {}
        if macro:
            section = next(s for s in self.macros if self.macro_key(s) == macro.upper())
            kw.update(self.macros[section].variables)
        kw.update(self.gm.create_template_context())
        kw['params'] = dict(params)
        kw['rawparams'] = ' '.join('%s=%s' % (k, v) for k, v in params.items())
        try:
            return wrapper.render(kw), None, p.actions
        except Exception as e:
            return None, str(e), p.actions


class _Shim:
    """What GCodeDispatch.__init__ needs from a printer for line parsing only."""
    def __init__(self, printer):
        self.printer = printer
        self.config_error = printer.config_error
    def get_start_args(self): return {}
    def register_event_handler(self, *a): pass
    def get_reactor(self): return MockReactor()
    def send_event(self, *a): pass
    def invoke_shutdown(self, msg): raise RuntimeError(msg)


# ----------------------------------------------------------------------------------------------
# Case generation
# ----------------------------------------------------------------------------------------------

PARAM_RE = re.compile(r'\bparams\w*\.([A-Za-z_][A-Za-z_0-9]*)|\bparams\w*\[\s*[\'"]([A-Za-z_][A-Za-z_0-9]*)[\'"]\s*\]')


# Tool numbers: the V-Minion has one toolhead, so tool 1 does not exist (printer["gcode_macro T1"] is absent).
PARAM_VALUE_OVERRIDES = {'TOOLHEAD': '0', 'T': '0', 'INITIAL_TOOL': '0'}


def mentioned_params(gcode_text):
    """[(NAME, value)] for every params.NAME the template mentions: '1' when it is passed to |int,
    '1.5' for |float, the lower-case name otherwise; tool-number parameters get '0'."""
    names = collections.OrderedDict()
    for mo in PARAM_RE.finditer(gcode_text):
        name = (mo.group(1) or mo.group(2))
        seg = gcode_text[mo.end():mo.end() + 80]
        seg = re.split(r'%\}|\}|\n', seg, 1)[0]
        mi = re.search(r'\|\s*(int|float)\b', seg)
        kind = mi.group(1) if mi else None
        if name.upper() not in names or (names[name.upper()] is None and kind):
            names[name.upper()] = kind
    out = []
    for name, kind in names.items():
        out.append((name, PARAM_VALUE_OVERRIDES.get(
            name, '1' if kind == 'int' else '1.5' if kind == 'float' else name.lower())))
    return out


HAND_CASES = [
    # (macro, label, line as a slicer or the UI would send it)
    ('START_PRINT', 'slicer-min', 'START_PRINT EXTRUDER_TEMP=215 BED_TEMP=60'),
    ('START_PRINT', 'slicer-full', 'START_PRINT EXTRUDER_TEMP=215 EXTRUDER_OTHER_LAYER_TEMP=210 BED_TEMP=60 CHAMBER_TEMP=0 '
     'INITIAL_TOOL=0 TOTAL_LAYER_COUNT=240 X0=71.5 Y0=62 X1=108.5 Y1=118 FIRST_X=90 FIRST_Y=62 MIN_X=71.5 MAX_X=108.5'),
    ('END_PRINT', 'plain', 'END_PRINT'),
    ('PAUSE', 'plain', 'PAUSE'),
    ('RESUME', 'plain', 'RESUME'),
    ('CANCEL_PRINT', 'plain', 'CANCEL_PRINT'),
    ('LOAD_FILAMENT', 'temp', 'LOAD_FILAMENT TEMP=215'),
    ('UNLOAD_FILAMENT', 'temp', 'UNLOAD_FILAMENT TEMP=215'),
    ('G28', 'plain', 'G28'),
    ('G28', 'xy', 'G28 X Y'),
    ('BED_MESH_CALIBRATE', 'plain', 'BED_MESH_CALIBRATE'),
    ('BED_MESH_CALIBRATE', 'method', 'BED_MESH_CALIBRATE PROBE_METHOD=automatic'),
    ('M104', 's-t', 'M104 S215 T0'),
    ('M104', 'off', 'M104 S0'),
    ('M109', 's-t', 'M109 S215 T0'),
    ('M140', 's', 'M140 S60'),
    ('M190', 's', 'M190 S60'),
    ('SET_HEATER_TEMPERATURE', 'extruder', 'SET_HEATER_TEMPERATURE HEATER=extruder TARGET=215'),
    ('SET_HEATER_TEMPERATURE', 'bed', 'SET_HEATER_TEMPERATURE HEATER=heater_bed TARGET=60'),
]


def generate_cases(world):
    macros = world.macros_json()
    cases = []
    skipped_hand = []

    def add(cid, key, ctx_name, line, params, rawparams):
        r = world.run(ctx_name, key, params, rawparams)
        rf = world.run(ctx_name, key, params, rawparams, faithful=True) if world.lossy_vars else r
        lossy = any(r[k] != rf[k] for k in ('kind', 'out', 'error', 'actions'))
        c = collections.OrderedDict()
        c['id'] = cid
        c['macro'] = key
        c['ctx'] = ctx_name
        c['line'] = line
        c['params'] = params
        c['rawparams'] = rawparams
        c['ok'] = r['ok']
        c['kind'] = r['kind']
        c['out'] = r['out']
        c['error'] = r['error']
        c['exc_type'] = r['exc_type']
        c['actions'] = r['actions']
        c['lossy'] = lossy
        cases.append(c)

    for key, m in macros.items():
        is_delayed = key.startswith('delayed_gcode ')
        for ctx_name in CTX_NAMES:
            add('%s|%s|noparams' % (key, ctx_name), key, ctx_name, key.split(' ', 1)[-1] if is_delayed else key, {}, '')
            if is_delayed:
                continue
            plist = mentioned_params(m['gcode'])
            if plist:
                trad = world.gcode_mod.GCodeDispatch.is_traditional_gcode(None, key)
                line = key + ' ' + ' '.join(('%s%s' if trad and len(n) == 1 else '%s=%s') % (n, v) for n, v in plist)
                _, params, raw = world.parse_line(line)
                add('%s|%s|allparams' % (key, ctx_name), key, ctx_name, line, params, raw)
    known = set(macros)
    for key, label, line in HAND_CASES:
        if key not in known:
            skipped_hand.append(key)
            continue
        _, params, raw = world.parse_line(line)
        for ctx_name in CTX_NAMES:
            add('%s|%s|hand:%s' % (key, ctx_name, label), key, ctx_name, line, params, raw)
    return macros, cases, sorted(set(skipped_hand))


def dump_cases(cases):
    return ''.join(json.dumps(contexts.tag_tuples(c), ensure_ascii=False, separators=(',', ':')) + '\n' for c in cases)


def exception_cause(c):
    """Why a Python-exception case is a genuine Klipper behaviour rather than a gap in our context.
    Returns a short cause, or None when it looks like a context gap (something the real printer would have)."""
    msg = c['error']
    if re.search(r"'dict object' has no attribute '[A-Z_][A-Z0-9_]*'", msg):
        return 'required parameter not passed (UndefinedError on params.NAME, as in Klipper)'
    if "'default_toolhead' is undefined" in msg:
        return 'template reads default_toolhead before setting it and no T parameter was passed (RatOS quirk)'
    if c['macro'] == 'delayed_gcode _CHAMBER_HEATER_CONTROL' and "'temperature_sensor chamber'" in msg:
        return 'no chamber sensor on this printer; the timer is only armed when one exists'
    if "'gcode_macro T1'" in msg or "'extruder1'" in msg:
        return 'second toolhead requested on a one-toolhead printer'
    if "filament_switch_sensor toolhead_filament_sensor_t" in msg:
        return 'no filament sensor on this printer; the macro is only called by a sensor event'
    if msg.strip().endswith("KeyError: 'key'"):
        return "KEY=key is not a key of the cache dict (Python KeyError, as in Klipper)"
    if 'list object has no element 1' in msg and c['macro'] == 'START_PRINT':
        return 'START_PRINT with placeholder parameter values (not numbers); slicer-style cases cover it'
    return None


def summarize(cases):
    s = collections.OrderedDict()
    s['cases'] = len(cases)
    s['ok'] = sum(1 for c in cases if c['kind'] == 'ok')
    s['raise_error'] = sum(1 for c in cases if c['kind'] == 'raise_error')
    s['exception'] = sum(1 for c in cases if c['kind'] == 'exception')
    s['lossy'] = sum(1 for c in cases if c['lossy'])
    ready_np = [c for c in cases if c['ctx'] == 'ready' and c['id'].endswith('|noparams')]
    s['ready_noparams'] = len(ready_np)
    s['ready_noparams_ok'] = sum(1 for c in ready_np if c['kind'] == 'ok')
    s['ready_noparams_raise_error'] = sum(1 for c in ready_np if c['kind'] == 'raise_error')
    s['ready_noparams_exception'] = sum(1 for c in ready_np if c['kind'] == 'exception')
    s['gaps'] = sum(1 for c in cases if c['kind'] == 'exception' and exception_cause(c) is None)
    s['ready_noparams_gaps'] = sum(1 for c in ready_np if c['kind'] == 'exception' and exception_cause(c) is None)
    return s


def build_all():
    world = World()
    macros, cases, skipped = generate_cases(world)
    files = collections.OrderedDict()
    files['macros.json'] = contexts.dumps(macros, indent=1)
    for n in CTX_NAMES:
        files['ctx_%s.json' % n] = world.context_texts[n]
    files['cases.jsonl'] = dump_cases(cases)
    return world, macros, cases, skipped, files


def print_report(world, macros, cases, skipped):
    i = world.info
    import jinja2 as j, markupsafe as ms
    print('jinja2 %s, markupsafe %s (%s), python %s' % (
        j.__version__, ms.__version__, ms.escape.__module__, sys.version.split()[0]))
    print('config set: %d sections; [gcode_macro] sections: %d, distinct names after merging: %d; '
          '[delayed_gcode] sections: %d (distinct %d)' % (
              i['sections_total'], i['macro_sections'], i['macro_distinct'],
              i['delayed_sections'], i['delayed_distinct']))
    dups = sorted((n, c) for n, c in i['duplicates'].items() if c > 1)
    print('sections defined more than once (merged): %s' % ', '.join('%s x%d' % d for d in dups))
    print('macros.json entries: %d (%d macros + %d delayed_gcode)' % (
        len(macros), len(world.macros), len(world.delayed)))
    if world.lossy:
        print('lossy variables (Python value that JSON changes): %d' % len(world.lossy))
        for path, what in world.lossy:
            print('  %s: %s' % (path, what))
    else:
        print('lossy variables: none (tuples are carried as {"__tuple__": [...]}, no namedtuple or non-JSON value in any variable_* default)')
    s = summarize(cases)
    print('cases: %(cases)d  ok: %(ok)d  action_raise_error: %(raise_error)d  python exceptions: %(exception)d' % s)
    print('cases whose output differs from real Klipper because JSON changed a value (lossy=true): %(lossy)d' % s)
    print('ready, no parameters: %(ready_noparams)d cases  ok: %(ready_noparams_ok)d  '
          'action_raise_error: %(ready_noparams_raise_error)d  python exceptions: %(ready_noparams_exception)d '
          '(context gaps among them: %(ready_noparams_gaps)d; all cases: %(gaps)d)' % s)
    if skipped:
        print('hand-written cases skipped (not macros in this set): %s' % ', '.join(skipped))
    return s


def write_files(files):
    os.makedirs(GOLDEN_DIR, exist_ok=True)
    for name, text in files.items():
        with open(os.path.join(GOLDEN_DIR, name), 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--generate', action='store_true', help='write the golden files')
    ap.add_argument('--check', action='store_true', help='regenerate in memory, compare with disk, print counts')
    ap.add_argument('--eval', metavar='TEXT', help='render this template text')
    ap.add_argument('--ctx', default='ready', choices=CTX_NAMES)
    ap.add_argument('--param', action='append', default=[], metavar='NAME=VALUE')
    ap.add_argument('--macro', help='with --eval: put this macro\'s variables in scope, as inside that macro')
    ap.add_argument('--list-failures', action='store_true', help='with --generate/--check: list non-ok cases')
    args = ap.parse_args(argv)

    if args.eval is not None:
        world = World()
        params = collections.OrderedDict()
        for p in args.param:
            k, _, v = p.partition('=')
            params[k.upper()] = v
        out, err, actions = world.eval_template(args.eval, args.ctx, params, args.macro)
        for a in actions:
            sys.stderr.write('ACTION %s\n' % json.dumps(a, ensure_ascii=False))
        if err is not None:
            sys.stderr.write(err if err.endswith('\n') else err + '\n')
            return 1
        sys.stdout.write(out)
        return 0

    if not (args.generate or args.check):
        ap.error('one of --generate, --check, --eval is required')

    world, macros, cases, skipped, files = build_all()
    s = print_report(world, macros, cases, skipped)
    if args.list_failures:
        for c in cases:
            if c['kind'] != 'ok':
                print('%-10s %s | %s%s' % (c['kind'], c['id'], (c['exc_type'] + ' ' if c['exc_type'] else '') +
                                             c['error'].strip()[:160],
                                             ' || CAUSE: ' + (exception_cause(c) or 'UNEXPLAINED (context gap?)')
                                             if c['kind'] == 'exception' else ''))
    if args.generate:
        write_files(files)
        print('wrote %d files to %s' % (len(files), os.path.relpath(GOLDEN_DIR, REPO_ROOT)))
        return 0
    # --check
    rc = 0
    if not os.path.isdir(GOLDEN_DIR):
        print('check: golden directory absent (run --generate)')
        rc = 1
    else:
        for name, text in files.items():
            p = os.path.join(GOLDEN_DIR, name)
            same = os.path.exists(p) and open(p, encoding='utf-8', newline='').read() == text
            print('check: %-16s %s' % (name, 'identical to a fresh render' if same else 'DIFFERS from a fresh render'))
            rc |= 0 if same else 1
    if s['ready_noparams_gaps'] or s['gaps']:
        print('check: FAILED: %d Python-exception cases with no known genuine cause (context gaps?)' % s['gaps'])
        rc = 1
    print('check: %s' % ('ok' if rc == 0 else 'FAILED'))
    return rc


if __name__ == '__main__':
    sys.exit(main())
