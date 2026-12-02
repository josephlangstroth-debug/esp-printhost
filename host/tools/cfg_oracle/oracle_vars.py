# SPDX-License-Identifier: GPL-3.0-only
"""Save-variables oracle: Klipper's real SaveVariables (save_variables.py, loadVariables and cmd_SAVE_VARIABLE, unchanged and
hash-checked by common.load_klipper) over a scratch file, and CPython's real configparser.BasicInterpolation
(python3 -I -X utf8 oracle_vars.py --selftest).

Case formats (JSON lines, see gen_unit_vectors.py sections 'interp' and 'vars'):
  {"op": "set",  "value": text}                                   -> {"ok": bool}   BasicInterpolation.before_set
  {"op": "get",  "value": text, "section": {name: raw}, "defaults": {name: raw}}
                                                                  -> {"ok": bool, "value": text}   before_get over defaults+section
  {"op": "read", "text": text | {"hex": ..}}                      -> {"ok": bool, "vars": [[name, repr]]}   SaveVariables(...)
  {"op": "save", "current": [[name, python literal text]], "name", "value"}
                                                                  -> {"code": "ok|literal|set_value|reload", "file_text", "vars", "python_class"}
'read' writes the text to a file and constructs the real SaveVariables over it (its constructor runs loadVariables). 'save' constructs
it over an empty file, replaces allVariables by `current`, and runs the real cmd_SAVE_VARIABLE with a gcmd whose get() returns
`name` and `value`; the exception classes of ast.literal_eval are learned first so that a SyntaxError (an internal error and a
shutdown in Klipper, P5) is told from a ValueError (a command error)."""
import ast, configparser, io, logging, os, sys
logging.disable(logging.CRITICAL)

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common

svmod = common.load_klipper('save_variables')
_SCRATCH = []


def _file():
    if not _SCRATCH:
        _SCRATCH.append(os.path.join(common.scratch_dir(), 'vars.cfg'))
    return _SCRATCH[0]


class _Config:
    error = common.FakePrinter.config_error

    def __init__(self, filename):
        self._filename = filename
        self._printer = common.FakePrinter('printer.cfg')

    def get(self, name):
        assert name == 'filename'
        return self._filename

    def get_printer(self):
        return self._printer


def _write(path, data):
    with open(path, 'wb') as f:
        f.write(data)


def _read_file(path):
    with open(path, 'rb') as f:
        return f.read().decode('utf-8')


def _vars_json(sv):
    return [[k, repr(v)] for k, v in sv.allVariables.items()]


def run_interp(case):
    if case['op'] == 'set':
        try:
            configparser.BasicInterpolation().before_set(None, 'S', 'o', case['value'])
        except ValueError:
            return {'ok': False}
        return {'ok': True}
    # get: a real parser holds defaults and section as raw text; before_get sees d = defaults + section, as items() builds it
    for k in list(case['section']) + list(case.get('defaults', {})):
        assert k == k.lower(), 'vector keys must be lower case (optionxform ran when the file was read)'
    p = configparser.ConfigParser(interpolation=None)
    p.read_dict({'DEFAULT': case.get('defaults', {})})
    p.add_section('S')
    for k, v in case['section'].items():
        p.set('S', k, v)
    p._interpolation = configparser.BasicInterpolation()
    d = dict(p.items('S', raw=True))
    try:
        out = p._interpolation.before_get(p, 'S', 'o', case['value'], d)
    except configparser.Error:
        return {'ok': False, 'value': ''}
    return {'ok': True, 'value': out}


def run_read(case):
    path = _file()
    _write(path, common.file_bytes(case['text']))
    try:
        sv = svmod.SaveVariables(_Config(path))
    except common.FakePrinter.config_error:
        return {'ok': False, 'vars': []}
    return {'ok': True, 'vars': _vars_json(sv)}


class _GCmd:
    error = common.FakePrinter.command_error

    def __init__(self, name, value):
        self._p = {'VARIABLE': name, 'VALUE': value}

    def get(self, key):
        return self._p[key]


def run_save(case):
    path = _file()
    _write(path, b'')
    sv = svmod.SaveVariables(_Config(path))
    sv.allVariables = {k: ast.literal_eval(t) for k, t in case['current']}
    res = {}
    try:
        ast.literal_eval(case['value'])
    except ValueError:
        pass
    except Exception as e:  # SyntaxError, TypeError, RecursionError: internal errors in Klipper, the cmd would not catch them
        return {'code': 'literal', 'python_class': type(e).__name__}
    try:
        sv.cmd_SAVE_VARIABLE(_GCmd(case['name'], case['value']))
    except common.FakePrinter.command_error as e:
        msg = str(e)
        if msg == 'Unable to parse existing variable file':
            return {'code': 'reload', 'file_text': _read_file(path)}
        if msg.startswith('Unable to parse ') and msg.endswith(' as a literal'):
            return {'code': 'literal'}
        raise
    except ValueError:  # varfile.set: BasicInterpolation.before_set, raised outside the try of cmd_SAVE_VARIABLE
        return {'code': 'set_value'}
    return {'code': 'ok', 'file_text': _read_file(path), 'vars': _vars_json(sv)}


def run_case(case):
    op = case['op']
    if op in ('set', 'get'):
        return run_interp(case)
    if op == 'read':
        return run_read(case)
    if op == 'save':
        return run_save(case)
    raise ValueError(op)


def _selftest():
    assert run_case({'op': 'set', 'value': '100%'}) == {'ok': False}
    assert run_case({'op': 'set', 'value': '100%%'}) == {'ok': True}
    assert run_case({'op': 'get', 'value': '%(a)s!', 'section': {'a': 'x%%y'}}) == {'ok': True, 'value': 'x%y!'}
    assert run_case({'op': 'read', 'text': '[Variables]\na = 1\nB: [1,\n  2]\n'}) == {'ok': True, 'vars': [['a', '1'], ['b', '[1, 2]']]}
    assert run_case({'op': 'read', 'text': '[Variables]\na = abc\n'})['ok'] is False
    r = run_case({'op': 'save', 'current': [], 'name': 'a', 'value': "'100%%'"})
    assert r == {'code': 'ok', 'file_text': "[Variables]\na = '100%%'\n\n", 'vars': [['a', "'100%'"]]}, r
    assert run_case({'op': 'save', 'current': [], 'name': 'a', 'value': "'100%'"}) == {'code': 'set_value'}
    assert run_case({'op': 'save', 'current': [], 'name': 'a', 'value': "'%(x)s'"})['code'] == 'reload'
    assert run_case({'op': 'save', 'current': [], 'name': 'a', 'value': '1+'}) == {'code': 'literal', 'python_class': 'SyntaxError'}
    assert run_case({'op': 'save', 'current': [], 'name': 'a', 'value': 'abc'}) == {'code': 'literal'}
    print('selftest ok')


if __name__ == '__main__':
    if sys.argv[1:] == ['--selftest']:
        _selftest()
    else:
        sys.exit('usage: oracle_vars.py --selftest')
