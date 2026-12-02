# SPDX-License-Identifier: GPL-3.0-only
"""Shared pieces of the cfg_oracle scripts (stdlib only; run as `python3 -I -X utf8 <script>`).

Klipper's own files are loaded unchanged from host/test/ratos/ref/klippy/ and checked against
host/tools/ratos_oracle/refs.sha256 first.
"""
import hashlib, importlib.util, json, os, shutil, sys, tempfile

PYVER = '3.12.3'
HERE = os.path.dirname(os.path.abspath(__file__))
HOST = os.path.dirname(os.path.dirname(HERE))
REF_DIR = os.path.join(HOST, 'test', 'ratos', 'ref', 'klippy')
REFS_SHA = os.path.join(HOST, 'tools', 'ratos_oracle', 'refs.sha256')

_FILES = {'configfile': 'configfile.py', 'pins': 'pins.py', 'board_pins': 'board_pins.py',
          'save_variables': 'save_variables.py', 'gcode_macro': 'gcode_macro.py', 'delayed_gcode': 'delayed_gcode.py'}


def _pinned_sha(fname):
    with open(REFS_SHA, encoding='utf-8') as f:
        for line in f:
            if line.startswith('#') or not line.strip():
                continue
            sha, path = line.split(None, 1)
            if path.strip() == 'klippy/' + fname:
                return sha
    raise SystemExit('%s is not listed in refs.sha256' % fname)


def load_klipper(name):
    """Return the module `name` (configfile, pins, board_pins, save_variables, gcode_macro, delayed_gcode) loaded unchanged and
    verified. gcode_macro imports jinja2, so it loads only under host/tools/ratos_oracle/.venv/bin/python."""
    fname = _FILES[name]
    path = os.path.join(REF_DIR, fname)
    try:
        with open(path, 'rb') as f:
            raw = f.read()
    except OSError:
        raise SystemExit('%s is missing; run host/tools/ratos_oracle/fetch_refs.py' % path)
    if hashlib.sha256(raw).hexdigest() != _pinned_sha(fname):
        raise SystemExit('%s sha256 differs from refs.sha256' % fname)
    if name in sys.modules:
        return sys.modules[name]
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


class _Reactor:
    NEVER = 9999999999999999.

    def monotonic(self):
        return 0.0

    def register_timer(self, callback, waketime=None):
        return None


_REACTOR = _Reactor()


class _Gcode:
    def register_command(self, *a, **k):
        pass

    def register_mux_command(self, *a, **k):
        pass

    def register_event_handler(self, *a, **k):
        pass

    def is_traditional_gcode(self, cmd):
        # Constant False: the "rename of different types" check belongs to MacroStore::load_macro (design 9.1), not to the
        # getter sequence the specs oracle compares.
        return False

    def get_reactor(self):
        return _REACTOR

    def request_restart(self, kind):
        self.restart = kind


class FakePrinter:
    class command_error(Exception):
        pass

    def __init__(self, config_file):
        self.config_file = config_file
        self.gcode = _Gcode()

    def get_start_args(self):
        return {'config_file': self.config_file}

    def lookup_object(self, name, default=None):
        return self.gcode

    def load_object(self, config, section, default=None):
        return self.lookup_object(section, default)

    def get_reactor(self):
        return _REACTOR

    def register_event_handler(self, *a, **k):
        pass

    class config_error(Exception):
        pass


def scratch_dir():
    """A fresh scratch directory under /dev/shm (RAM), $TMPDIR only if /dev/shm is missing."""
    if os.path.isdir('/dev/shm') and os.access('/dev/shm', os.W_OK):
        return tempfile.mkdtemp(prefix='cfgo-', dir='/dev/shm')
    sys.stderr.write('warning: /dev/shm missing, scratch files go to the temp directory\n')
    return tempfile.mkdtemp(prefix='cfgo-')


def canon(obj):
    return json.dumps(obj, ensure_ascii=True, separators=(',', ':'))


def file_bytes(value):
    """A case file value: text, or {"hex": ...} for bytes that are not UTF-8."""
    if isinstance(value, dict):
        return bytes.fromhex(value['hex'])
    return value.encode('utf-8')


class VRoot:
    """Writes a case's files under a scratch directory and maps that path to /v in every text.

    A key ending in '/' makes an empty directory. In UTF-8 file TEXT the literal '/v/' is replaced by the scratch path
    (so an absolute include in a vector reads `/v/x.cfg` and works for Klipper too); {"hex"} files are written as they are.
    """
    def __init__(self, files):
        self.files = files
        self.root = None

    def __enter__(self):
        self.root = scratch_dir()
        for vpath, value in self.files.items():
            if not vpath.startswith('/v/'):
                raise ValueError('case path outside /v: %r' % vpath)
            real = os.path.join(self.root, vpath[3:])
            if vpath.endswith('/'):
                os.makedirs(real, exist_ok=True)
                continue
            os.makedirs(os.path.dirname(real), exist_ok=True)
            if isinstance(value, dict):
                data = bytes.fromhex(value['hex'])
            else:
                data = value.replace('/v/', self.root + '/').encode('utf-8')
            with open(real, 'wb') as f:
                f.write(data)
        return self

    def __exit__(self, *exc):
        shutil.rmtree(self.root, ignore_errors=True)
        return False

    def real(self, vpath):
        return os.path.join(self.root, vpath[3:])

    def to_v(self, text):
        return text.replace(self.root, '/v')


def real_save(main_path, sets, removes):
    """Run the REAL ConfigAutoSave.set / remove_section / cmd_SAVE_CONFIG over main_path and return the new text of the file.

    sets: [(section, option, value)], removes: [section]. Gcode errors propagate as FakePrinter.command_error."""
    cf = load_klipper('configfile')
    printer = FakePrinter(main_path)
    auto = cf.ConfigAutoSave(printer)
    auto.load_main_config()
    for s, o, v in sets:
        auto.set(s, o, v)
    for s in removes:
        auto.remove_section(s)

    class GCmd:
        error = FakePrinter.command_error
    auto.cmd_SAVE_CONFIG(GCmd())
    with open(main_path, encoding='utf-8') as f:
        return f.read()
