# SPDX-License-Identifier: GPL-3.0-only
"""Reader oracle: the real ConfigAutoSave.load_main_config over a scratch tree (python3 -I -X utf8 oracle_reader.py --selftest)."""
import logging, os, shutil, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common

cf = common.load_klipper('configfile')
_orig_read = cf.ConfigFileReader.read_config_file
_orig_find = cf.ConfigAutoSave._find_autosave_data
_state = {'files': None, 'found': None}


def _read_config_file(self, filename):
    if _state['files'] is not None:
        _state['files'].append(filename)
    return _orig_read(self, filename)


def _find_autosave_data(self, data):
    res = _orig_find(self, data)
    _state['found'] = bool(res[1])
    return res


# Recording only: both wrappers call the unchanged originals and return their results unchanged. load_main_config
# instantiates ConfigFileReader() itself (configfile.py:301-303), so a subclass would never be used.
cf.ConfigFileReader.read_config_file = _read_config_file
cf.ConfigAutoSave._find_autosave_data = _find_autosave_data


class _Capture(logging.Handler):
    def __init__(self):
        logging.Handler.__init__(self, logging.WARNING)
        self.msgs = []

    def emit(self, record):
        if record.levelno == logging.WARNING:
            self.msgs.append(record.getMessage())


def _sections(parser):
    return [{'name': s, 'options': [[k, v] for k, v in parser._sections[s].items()]} for s in parser.sections()]


def _defaults(parser):
    return [[k, v] for k, v in parser._defaults.items()]


def _raw_config(printer, regular):
    pc = cf.PrinterConfig(printer)
    wrapper = cf.ConfigWrapper(printer, regular, {}, 'printer')
    pc._build_status_config(wrapper)
    return [[sec, [[o, v] for o, v in opts.items()]] for sec, opts in pc.status_raw_config.items()]


def load_real(main_real, to_v):
    """Load main_real with Klipper's code; return the result object (field order fixed)."""
    printer = common.FakePrinter(main_real)
    cap = _Capture()
    root = logging.getLogger()
    old_level = root.level
    # Several oracle modules call logging.disable(CRITICAL) at import (to keep Klipper's logging.exception quiet), which also stops
    # every record from reaching this handler; the real warnings must be captured whichever module was imported first.
    old_disable = logging.root.manager.disable
    logging.disable(logging.NOTSET)
    root.addHandler(cap)
    root.setLevel(logging.DEBUG)
    _state['files'] = []
    _state['found'] = False
    res = {'ok': True, 'error': None, 'files': [], 'sections': [], 'defaults': [],
           'autosave': {'found': False, 'sections': [], 'defaults': []}, 'warnings': [], 'raw_config': []}
    try:
        try:
            auto = cf.ConfigAutoSave(printer)
            regular, autosave = auto.load_main_config()
            res['sections'] = _sections(regular)
            res['defaults'] = _defaults(regular)
            res['autosave'] = {'found': _state['found'], 'sections': _sections(autosave),
                               'defaults': _defaults(autosave)}
            res['raw_config'] = _raw_config(printer, regular)
        except Exception as e:
            res['ok'] = False
            res['error'] = {'class': type(e).__name__, 'text': to_v(str(e))}
            res['sections'], res['defaults'], res['raw_config'] = [], [], []
            res['autosave'] = {'found': False, 'sections': [], 'defaults': []}
        res['files'] = [to_v(f) for f in _state['files']]
        res['warnings'] = [to_v(m) for m in cap.msgs]
    finally:
        root.removeHandler(cap)
        root.setLevel(old_level)
        logging.disable(old_disable)
        _state['files'] = None
    return res


def run_case(case):
    with common.VRoot(case['files']) as vr:
        return load_real(vr.real(case['main']), vr.to_v)


_edit = {'dir': None, 'root': None}


def run_edit_case(chain_dir, target, new_bytes, main='printer.cfg'):
    """Real-chain variant: one persistent scratch copy of chain_dir per process; only `target` (relative path) is
    rewritten and it is restored in a finally before the next case. Texts map the scratch path to /v."""
    if _edit['dir'] != chain_dir:
        if _edit['root']:
            shutil.rmtree(_edit['root'], ignore_errors=True)
        _edit['root'] = common.scratch_dir()
        shutil.copytree(chain_dir, os.path.join(_edit['root'], 'c'), dirs_exist_ok=True)
        _edit['dir'] = chain_dir
    base = os.path.join(_edit['root'], 'c')
    path = os.path.join(base, target)
    with open(path, 'rb') as f:
        saved = f.read()
    try:
        with open(path, 'wb') as f:
            f.write(new_bytes)
        return load_real(os.path.join(base, main), lambda t: t.replace(base, '/v'))
    finally:
        with open(path, 'wb') as f:
            f.write(saved)


def _selftest():
    cases = [
        {'id': 'plain', 'files': {'/v/p.cfg': '[a]\nx: 1\ny = 2\n'}, 'main': '/v/p.cfg'},
        {'id': 'inc', 'files': {'/v/p.cfg': '[include i.cfg]\n[a]\nx: 1\n', '/v/i.cfg': '[a]\nx: 0\nz: 5\n'},
         'main': '/v/p.cfg'},
        {'id': 'auto', 'files': {'/v/p.cfg': '[a]\nx: 1\n\n#*# <---------------------- SAVE_CONFIG ---------------------->\n'
                                 '#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.\n#*#\n'
                                 '#*# [b]\n#*# q = 3\n'}, 'main': '/v/p.cfg'},
    ]
    # a module that disables logging at import (oracle_pins does) must not blind the capture: the corruption warning is still seen
    import oracle_pins  # noqa: F401
    assert logging.root.manager.disable == logging.CRITICAL
    corrupt = {'id': 'corrupt', 'files': {'/v/p.cfg': '[a]\nx: 1\n#*# stray autosave line\n'}, 'main': '/v/p.cfg'}
    rc = run_case(corrupt)
    assert rc['warnings'] == ["Can't read autosave from config file - autosave state corrupted"], rc
    assert logging.root.manager.disable == logging.CRITICAL   # restored after the capture
    r = [run_case(c) for c in cases]
    assert r[0]['ok'] and r[0]['sections'] == [{'name': 'a', 'options': [['x', '1'], ['y', '2']]}], r[0]
    assert r[1]['files'] == ['/v/p.cfg', '/v/i.cfg'] and r[1]['sections'][0]['options'] == [['x', '1'], ['z', '5']], r[1]
    assert r[2]['autosave']['found'] and r[2]['autosave']['sections'][0]['name'] == 'b', r[2]
    assert [s['name'] for s in r[2]['sections']] == ['a', 'b'], r[2]
    print('selftest ok')


if __name__ == '__main__':
    if sys.argv[1:] == ['--selftest']:
        _selftest()
    else:
        sys.exit('usage: oracle_reader.py --selftest')
