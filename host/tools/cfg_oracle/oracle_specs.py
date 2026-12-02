# SPDX-License-Identifier: GPL-3.0-only
"""Specs oracle: Klipper's real GCodeMacro (gcode_macro.py) and DelayedGcode (delayed_gcode.py), loaded unchanged and verified,
run over the real configfile reader and ConfigWrapper (needs jinja2: run it as
host/tools/ratos_oracle/.venv/bin/python -I -X utf8 oracle_specs.py --selftest | --chain <dir> [main]).

Case: {"id", "cfg": <text of the main file>}.  Result:
  {"specs": {"macros": [{"section", "gcode", "variables": [[name, raw text]], "rename_existing", "description"}],
             "delayed": [{"section", "gcode", "initial_duration"}]},
   "tracker": [[section, option, tagged value]]   every (section, option, value) the access tracking saw, in order,
   "errors": [text]}                              the config error of each section that failed (collect-all)
The sections are visited in sections() order as klippy.py:_read_config does (load_object, klippy.py:90-127): the module is the
first word of section.split(), `load_config_prefix` runs for sections of two or more words, a bare `[gcode_macro]` runs the
template factory (no reads) and a bare `[delayed_gcode]` has no load_config (skipped, load_object's default None). A section of
only whitespace is klippy's IndexError ('list index out of range', klippy.py:93-94).

Two substitutions keep the sequence of reads real and move the later checks where the plan puts them (design 9.1):
  * `ast.literal_eval` inside gcode_macro is replaced by the identity, so `variables` holds the RAW text of each variable_ option
    (the literal and JSON checks belong to MacroStore::load_macro);
  * FakePrinter's gcode.is_traditional_gcode is constant False, so "G-Code macro rename of different types" cannot fire.
The tracker is the real one (a default of None is not recorded, so an absent rename_existing leaves no entry); the template compile (jinja2 from_string) runs for real, so a macro with a broken template is an
error here (the vectors and the real chains have none).
"""
import logging, os, sys
logging.disable(logging.CRITICAL)

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common
import oracle_wrapper

cf = common.load_klipper('configfile')
gm = common.load_klipper('gcode_macro')
dg = common.load_klipper('delayed_gcode')
to_json = oracle_wrapper.to_json


class _RawAst:
    @staticmethod
    def literal_eval(text):
        return text


gm.ast = _RawAst


class Printer(common.FakePrinter):
    def __init__(self, path):
        common.FakePrinter.__init__(self, path)
        self.gcode_macro = None

    def get_printer(self):
        return self

    def lookup_object(self, name, default=None):
        if name == 'gcode_macro':
            return self.gcode_macro
        return self.gcode

    def load_object(self, config, section, default=None):
        if section == 'gcode_macro':
            if self.gcode_macro is None:
                self.gcode_macro = gm.load_config(config.getsection('gcode_macro'))
            return self.gcode_macro
        return self.lookup_object(section, default)


def _base(path):
    printer = Printer(path)
    auto = cf.ConfigAutoSave(printer)
    fileconfig, autosave_fc = auto.load_main_config()
    validate = cf.ConfigValidate(printer)
    tracking = validate.start_access_tracking(autosave_fc)
    base = cf.ConfigWrapper(printer, fileconfig, tracking, 'printer')
    return printer, base, tracking


def _raw(tracking, section, option):
    return tracking[(section.lower(), option)]


def specs_of(base, tracking):
    macros, delayed, errors = [], [], []
    for w in base.get_prefix_sections(''):
        name = w.get_name()
        parts = name.split()
        try:
            module = parts[0]
        except IndexError as e:
            errors.append(str(e))
            continue
        if len(parts) < 2 and module == 'delayed_gcode':
            continue
        if module == 'gcode_macro':
            if len(parts) < 2:
                base.printer.load_object(base.getsection(name), 'gcode_macro')
                continue
            try:
                m = gm.load_config_prefix(base.getsection(name))
            except Exception as e:
                errors.append(str(e))
                continue
            macros.append({'section': name, 'gcode': _raw(tracking, name, 'gcode'),
                           'variables': [[k, v] for k, v in m.variables.items()],
                           'rename_existing': m.rename_existing, 'description': m.cmd_desc})
        elif module == 'delayed_gcode' and len(parts) >= 2:
            try:
                d = dg.DelayedGcode(base.getsection(name))
            except Exception as e:
                errors.append(str(e))
                continue
            delayed.append({'section': name, 'gcode': _raw(tracking, name, 'gcode'), 'initial_duration': d.duration})
    return {'macros': macros, 'delayed': delayed}, errors


def _result(path):
    printer, base, tracking = _base(path)
    specs, errors = specs_of(base, tracking)
    return {'specs': specs, 'tracker': [[s, o, to_json(v)] for (s, o), v in tracking.items()], 'errors': errors}


def run_case(case):
    with common.VRoot({'/v/printer.cfg': case['cfg']}) as vr:
        return _result(vr.real('/v/printer.cfg'))


def run_chain(chain_dir, main='printer.cfg'):
    """The same over a scratch copy of the whole chain."""
    import shutil
    scratch = common.scratch_dir()
    try:
        base = os.path.join(scratch, 'c')
        shutil.copytree(chain_dir, base)
        return _result(os.path.join(base, main))
    finally:
        shutil.rmtree(scratch, ignore_errors=True)


def _selftest():
    r = run_case({'cfg': '[gcode_macro a]\ngcode: G1\nvariable_b: 2\nvariable_a: "x"\n[delayed_gcode d]\ngcode: G2\ninitial_duration: 1.5\n'
                         '[gcode_macro a b c]\ngcode: G3\n[delayed_gcode]\n[gcode_macro]\n[ ]\n'})
    assert r['specs']['macros'] == [{'section': 'gcode_macro a', 'gcode': 'G1', 'variables': [['b', '2'], ['a', '"x"']],
                                     'rename_existing': None, 'description': 'G-Code macro'}], r
    assert r['specs']['delayed'] == [{'section': 'delayed_gcode d', 'gcode': 'G2', 'initial_duration': 1.5}], r
    assert r['errors'] == ["Name of section 'gcode_macro a b c' contains illegal whitespace", 'list index out of range'], r
    assert [t[:2] for t in r['tracker'][:4]] == [['gcode_macro a', 'gcode'], ['gcode_macro a', 'description'],
                                                  ['gcode_macro a', 'variable_b'], ['gcode_macro a', 'variable_a']], r['tracker']
    print('selftest ok')


if __name__ == '__main__':
    a = sys.argv[1:]
    if a == ['--selftest']:
        _selftest()
    elif a and a[0] == '--chain' and len(a) in (2, 3):
        print(common.canon(run_chain(a[1], a[2] if len(a) == 3 else 'printer.cfg')))
    else:
        sys.exit('usage: oracle_specs.py --selftest | --chain <dir> [main]')
