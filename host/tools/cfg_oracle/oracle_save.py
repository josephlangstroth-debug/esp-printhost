# SPDX-License-Identifier: GPL-3.0-only
"""Save oracle: Klipper's real ConfigAutoSave (load_main_config, set, remove_section, cmd_SAVE_CONFIG) over a scratch tree
(python3 -I -X utf8 oracle_save.py --selftest).

Case: {"id", "files": {"/v/..": text | {"hex"}}, "main": "/v/printer.cfg" (default),
       "ops": [{"op": "set", "section", "option", "value": <tagged PyVal>} | {"op": "remove_section", "section"}],
       "after_load": {"/v/..": text | null}   (optional: rewritten / deleted between the load and SAVE_CONFIG)}
Result: {"ok", "error" (text or null), "set_results" ([0 | -1] per op: -1 is the ValueError of add_section("DEFAULT")),
         "pending" {"pending", "items": [[section, [[k, v]..] | null]..]}, "files" ({path: text} of every file below /v afterwards),
         "restart" (request_restart was called), "reload" (oracle_reader.load_real of the main file afterwards)}.
time.strftime is replaced by a function returning -20260101_120000."""
import logging, os, sys, types
logging.disable(logging.CRITICAL)

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common
import oracle_reader
import oracle_wrapper

cf = common.load_klipper('configfile')
STAMP = '-20260101_120000'
cf.time = types.SimpleNamespace(strftime=lambda fmt: STAMP)


def _pending(auto):
    items = []
    for sec, opts in auto.status_save_pending.items():
        items.append([sec, None if opts is None else [[k, v] for k, v in opts.items()]])
    return {'pending': auto.save_config_pending, 'items': items}


def _walk(root, to_v):
    out = {}
    for d, _, names in os.walk(root):
        for n in names:
            real = os.path.join(d, n)
            with open(real, 'rb') as f:
                raw = f.read()
            out['/v/' + os.path.relpath(real, root).replace(os.sep, '/')] = to_v(raw.decode('utf-8'))
    return out


def run_case(case):
    with common.VRoot(case['files']) as vr:
        main_real = vr.real(case.get('main', '/v/printer.cfg'))
        printer = common.FakePrinter(main_real)
        auto = cf.ConfigAutoSave(printer)
        auto.load_main_config()
        set_results = []
        for op in case.get('ops', []):
            if op['op'] == 'set':
                try:
                    auto.set(op['section'], op['option'], str(oracle_wrapper.from_json(op['value'])))
                    set_results.append(0)
                except ValueError:
                    set_results.append(-1)
            else:
                auto.remove_section(op['section'])
                set_results.append(0)
        for vpath, text in case.get('after_load', {}).items():
            real = vr.real(vpath)
            if text is None:
                os.remove(real)
            else:
                with open(real, 'wb') as f:
                    f.write(text.replace('/v/', vr.root + '/').encode('utf-8'))

        class GCmd:
            error = common.FakePrinter.command_error
        ok, error = True, None
        try:
            auto.cmd_SAVE_CONFIG(GCmd())
        except common.FakePrinter.command_error as e:
            ok, error = False, vr.to_v(str(e))
        res = {'ok': ok, 'error': error, 'set_results': set_results, 'pending': _pending(auto),
               'files': _walk(vr.root, vr.to_v), 'restart': hasattr(printer.gcode, 'restart')}
        res['reload'] = oracle_reader.load_real(main_real, vr.to_v)
        return res


def _selftest():
    case = {'files': {'/v/printer.cfg': '[a]\nx = 1\n'}, 'ops': [
        {'op': 'set', 'section': 'a', 'option': 'Y', 'value': {'float': '0.1'}}]}
    r = run_case(case)
    assert r['ok'] and r['restart'] and r['set_results'] == [0], r
    assert sorted(r['files']) == ['/v/printer-20260101_120000.cfg', '/v/printer.cfg'], r['files'].keys()
    assert r['files']['/v/printer-20260101_120000.cfg'] == '[a]\nx = 1\n'
    assert r['files']['/v/printer.cfg'].endswith('#*# [a]\n#*# y = 0.1\n'), r['files']['/v/printer.cfg']
    assert r['pending'] == {'pending': True, 'items': [['a', [['Y', '0.1']]]]}, r['pending']
    assert r['reload']['autosave']['sections'][0]['options'] == [['y', '0.1']], r['reload']
    assert run_case({'files': {'/v/printer.cfg': ''}, 'ops': []}) ['restart'] is False
    print('selftest ok')


if __name__ == '__main__':
    if sys.argv[1:] == ['--selftest']:
        _selftest()
    else:
        sys.exit('usage: oracle_save.py --selftest')
