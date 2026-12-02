# SPDX-License-Identifier: GPL-3.0-only
"""Wrapper oracle: Klipper's real ConfigWrapper, ConfigValidate.check_unused and PrinterConfig.deprecate over one config file
(python3 -I -X utf8 oracle_wrapper.py --selftest).

Case: {"id", "cfg": <text of the main file>, "autosave": <plain block text or "">, "objects": [names], "calls": [...]}.
The file given to ConfigAutoSave.load_main_config is cfg + the autosave header + the block lines prefixed '#*# ' (see file_text).
Values are tagged JSON: {"none":true} {"bool":true} {"int":"-12"} {"float":"0.0"} {"str":".."} {"tuple":[..]}."""
import logging, os, sys
logging.disable(logging.CRITICAL)

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common

cf = common.load_klipper('configfile')
SENTINEL = cf.sentinel


def file_text(cfg, auto):
    """The main file of a case: cfg, then (when the block is not empty) the header and every block line behind '#*# '."""
    if not auto:
        return cfg
    lines = auto.split('\n')
    if lines and lines[-1] == '':
        lines.pop()
    return cfg + cf.AUTOSAVE_HEADER + ''.join(('#*# ' + l if l else '#*#') + '\n' for l in lines)


def to_json(v):
    if v is None:
        return {'none': True}
    if isinstance(v, bool):
        return {'bool': v}
    if isinstance(v, int):
        return {'int': str(v)}
    if isinstance(v, float):
        return {'float': repr(v)}
    if isinstance(v, str):
        return {'str': v}
    if isinstance(v, tuple):
        return {'tuple': [to_json(x) for x in v]}
    raise TypeError(type(v))


def from_json(j):
    if 'none' in j:
        return None
    if 'bool' in j:
        return j['bool']
    if 'int' in j:
        return int(j['int'])
    if 'float' in j:
        return float(j['float'])
    if 'str' in j:
        return j['str']
    if 'tuple' in j:
        return tuple(from_json(x) for x in j['tuple'])
    raise ValueError(j)


def num_from_json(j):
    return None if j is None else from_json(j)


class Printer(common.FakePrinter):
    def __init__(self, path, objects):
        common.FakePrinter.__init__(self, path)
        self.objects = objects
        self.pconfig = cf.PrinterConfig(self)

    def lookup_object(self, name, default=None):
        if name == 'configfile':
            return self.pconfig
        return self.gcode

    def lookup_objects(self):
        return [(n, None) for n in self.objects]


def _call(w, pconfig, c):
    op = c['op']
    opt = c.get('option', '')
    d = SENTINEL if 'default' not in c or 'required' in c['default'] else from_json(c['default'])
    note = c.get('note', True)
    if op == 'get':
        return w.get(opt, d, note_valid=note)
    if op == 'getint':
        return w.getint(opt, d, num_from_json(c.get('minval')), num_from_json(c.get('maxval')), note_valid=note)
    if op == 'getfloat':
        return w.getfloat(opt, d, num_from_json(c.get('minval')), num_from_json(c.get('maxval')),
                          num_from_json(c.get('above')), num_from_json(c.get('below')), note_valid=note)
    if op == 'getboolean':
        return w.getboolean(opt, d, note_valid=note)
    if op == 'getchoice':
        choices = {}
        for k, v in c['choices']:
            choices[from_json(k)] = from_json(v)
        return w.getchoice(opt, choices, d, note_valid=note)
    if op == 'getlists':
        parser = {'str': str, 'int': int, 'float': float}[c.get('elem', 'str')]
        return w.getlists(opt, d, seps=tuple(c['seps']), count=c.get('count'), parser=parser, note_valid=note)
    if op == 'has_section':
        return w.has_section(opt)
    if op == 'prefix_options':
        return tuple(w.get_prefix_options(opt))
    if op == 'prefix_sections':
        return tuple(s.get_name() for s in w.get_prefix_sections(opt))
    if op == 'deprecate':
        w.deprecate(opt, c.get('value'))
        return None
    if op == 'runtime_warning':
        pconfig.runtime_warning(c['message'])
        return None
    raise ValueError(op)


def _warning_json(w):
    # key order of PrinterConfig.deprecate / runtime_warning
    return dict(w)


def run_case(case):
    with common.VRoot({'/v/printer.cfg': file_text(case['cfg'], case.get('autosave', ''))}) as vr:
        path = vr.real('/v/printer.cfg')
        printer = Printer(path, case.get('objects', []))
        auto = cf.ConfigAutoSave(printer)
        fileconfig, autosave_fc = auto.load_main_config()
        validate = cf.ConfigValidate(printer)
        tracking = validate.start_access_tracking(autosave_fc)
        base = cf.ConfigWrapper(printer, fileconfig, tracking, 'printer')
        results = []
        for c in case['calls']:
            w = base.getsection(c['section'])
            try:
                v = _call(w, printer.pconfig, c)
                results.append({'ok': True, 'value': to_json(v)})
            except Exception as e:
                results.append({'ok': False, 'error': str(e)})
        tracker = [[s, o, to_json(v)] for (s, o), v in tracking.items()]
        check = {'ok': True, 'error': None, 'settings': []}
        try:
            validate.check_unused(fileconfig)
            for s, opts in validate.status_settings.items():
                for o, v in opts.items():
                    check['settings'].append([s, o, to_json(v)])
        except Exception as e:
            check = {'ok': False, 'error': str(e), 'settings': []}
        warnings = [_warning_json(w) for w in printer.pconfig.status_warnings]
        return {'results': results, 'tracker': tracker, 'warnings': warnings, 'check': check}


def _selftest():
    r = run_case({'cfg': '[a]\nx = 1\ny = 2.5\n', 'autosave': '', 'objects': ['a'], 'calls': [
        {'section': 'a', 'op': 'getfloat', 'option': 'z', 'default': {'int': '0'}},
        {'section': 'a', 'op': 'getint', 'option': 'x', 'default': {'required': True}},
        {'section': 'a', 'op': 'getint', 'option': 'y', 'default': {'required': True}}]})
    assert r['results'][0] == {'ok': True, 'value': {'int': '0'}}, r
    assert r['results'][1] == {'ok': True, 'value': {'int': '1'}}, r
    assert r['results'][2] == {'ok': False, 'error': "Unable to parse option 'y' in section 'a'"}, r
    assert r['tracker'] == [['a', 'z', {'int': '0'}], ['a', 'x', {'int': '1'}]], r
    assert not r['check']['ok'] and r['check']['error'] == "Option 'y' is not valid in section 'a'", r
    print('selftest ok')


if __name__ == '__main__':
    if sys.argv[1:] == ['--selftest']:
        _selftest()
    else:
        sys.exit('usage: oracle_wrapper.py --selftest')
