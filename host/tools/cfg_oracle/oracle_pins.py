# SPDX-License-Identifier: GPL-3.0-only
"""Pins oracle: Klipper's real pins.py (PinResolver, PrinterPins) and extras/board_pins.py, loaded unchanged and verified
(python3 -I -X utf8 oracle_pins.py --selftest | --chain <dir> [main]).

pins case:       {"id", "chips": [names], "ops": [...]}   -> {"results": [...], "state": {...}}
  ops: {"op": "register_chip", "name"} | {"op": "alias", "chip", "alias", "pin"} | {"op": "reserve", "chip", "pin", "name"}
       | {"op": "parse"|"lookup", "desc", "invert", "pullup", "share"} | {"op": "setup", "type", "desc"}
       | {"op": "allow_multi", "desc"} | {"op": "reset", "chip", "pin"} | {"op": "claim", "chip", "name"}
       | {"op": "update_command", "chip", "cmd"}
  result: {"ok": true, "value": <json>} | {"ok": false, "error": text}
  A pin-params value is {"chip_name", "pin", "invert", "pullup"} (+ "share_type": text | null for lookup and setup).
  state: {chip: {"aliases": {...}, "reserved": {...}}} for every chip, after all ops.
board_pins case: {"id", "chips": [names], "cfg": <text>}  -> {"ok", "error", "state", "tracker"}
  The real PrinterBoardAliases runs once per section whose first word is board_pins (klippy.py load_object), in section order,
  and stops at the first error. tracker: every (section, option, value) the access tracking saw, in order (tagged JSON).
chain mode:      the real configfile loads a chain; mcu.py's getter sequence (mcu.py:550-600, transcribed because mcu.py cannot be
  imported without serialhdl and chelper: the CALLS are copied, the getters are the real ones) registers every mcu chip, then the
  real board_pins runs for every board_pins section. Result {"chips", "objects", "state", "error", "tracker"}.
"""
import logging, os, sys
logging.disable(logging.CRITICAL)

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common
import oracle_wrapper

cf = common.load_klipper('configfile')
pins = common.load_klipper('pins')
board_pins = common.load_klipper('board_pins')
to_json = oracle_wrapper.to_json


class Chip:
    def __init__(self, name):
        self.name = name

    def setup_pin(self, pin_type, pin_params):
        return pin_params


class Printer(common.FakePrinter):
    def __init__(self, path):
        common.FakePrinter.__init__(self, path)
        self.ppins = pins.PrinterPins()

    def lookup_object(self, name, default=None):
        if name == 'pins':
            return self.ppins
        return self.gcode

    def get_printer(self):
        return self


def state_of(pp):
    return {n: {'aliases': dict(r.aliases), 'reserved': dict(r.reserved)} for n, r in pp.pin_resolvers.items()}


def params_json(p, with_share):
    j = {'chip_name': p['chip_name'], 'pin': p['pin'], 'invert': p['invert'], 'pullup': p['pullup']}
    if with_share:
        j['share_type'] = p['share_type']
    return j


def run_pins_case(case):
    pp = pins.PrinterPins()
    for n in case.get('chips', []):
        pp.register_chip(n, Chip(n))
    results = []
    for o in case['ops']:
        op = o['op']
        try:
            if op == 'register_chip':
                pp.register_chip(o['name'], Chip(o['name']))
                v = None
            elif op == 'alias':
                pp.get_pin_resolver(o['chip']).alias_pin(o['alias'], o['pin'])
                v = None
            elif op == 'reserve':
                pp.get_pin_resolver(o['chip']).reserve_pin(o['pin'], o['name'])
                v = None
            elif op == 'parse':
                v = params_json(pp.parse_pin(o['desc'], o.get('invert', False), o.get('pullup', False)), False)
            elif op == 'lookup':
                v = params_json(pp.lookup_pin(o['desc'], o.get('invert', False), o.get('pullup', False), o.get('share')), True)
            elif op == 'setup':
                v = params_json(pp.setup_pin(o['type'], o['desc']), True)
            elif op == 'allow_multi':
                pp.allow_multi_use_pin(o['desc'])
                v = None
            elif op == 'reset':
                pp.reset_pin_sharing({'chip_name': o['chip'], 'pin': o['pin']})
                v = None
            elif op == 'claim':
                v = pp.get_pin_resolver(o['chip']).update_command(' pin=' + o['name'])[len(' pin='):]
            elif op == 'update_command':
                v = pp.get_pin_resolver(o['chip']).update_command(o['cmd'])
            else:
                raise ValueError(op)
            results.append({'ok': True, 'value': v})
        except Exception as e:
            results.append({'ok': False, 'error': str(e) if not isinstance(e, KeyError) else 'KeyError: ' + str(e)})
    return {'results': results, 'state': state_of(pp)}


def _first_word(name):
    p = name.split()
    return p[0] if p else None


def _base(vr_path, chips):
    printer = Printer(vr_path)
    for n in chips:
        printer.ppins.register_chip(n, Chip(n))
    auto = cf.ConfigAutoSave(printer)
    fileconfig, autosave_fc = auto.load_main_config()
    validate = cf.ConfigValidate(printer)
    tracking = validate.start_access_tracking(autosave_fc)
    base = cf.ConfigWrapper(printer, fileconfig, tracking, 'printer')
    return printer, base, tracking


def _tracker(tracking):
    return [[s, o, to_json(v)] for (s, o), v in tracking.items()]


def run_board_pins_case(case):
    with common.VRoot({'/v/printer.cfg': case['cfg']}) as vr:
        printer, base, tracking = _base(vr.real('/v/printer.cfg'), case.get('chips', []))
        err = None
        try:
            for w in base.get_prefix_sections(''):
                if _first_word(w.get_name()) == 'board_pins':
                    board_pins.load_config_prefix(base.getsection(w.get_name()))
        except Exception as e:
            err = str(e)
        return {'ok': err is None, 'error': err, 'state': state_of(printer.ppins), 'tracker': _tracker(tracking)}


RESTART_METHODS = [None, 'arduino', 'cheetah', 'command', 'rpi_usb']


def _mcu_init(config, ppins):
    """The getter and registration sequence of MCU.__init__ (mcu.py:550-600)."""
    name = config.get_name()
    if name.startswith('mcu '):
        name = name[4:]
    baud = 0
    canbus_uuid = config.get('canbus_uuid', None)
    if canbus_uuid is not None:
        config.get('canbus_interface', 'can0')
    else:
        serial = config.get('serial')
        if not (serial.startswith('/dev/rpmsg_') or serial.startswith('/tmp/klipper_host_')):
            baud = config.getint('baud', 250000, minval=2400)
    if baud:
        config.getchoice('restart_method', RESTART_METHODS, None)
    ppins.register_chip(name, Chip(name))
    config.getfloat('max_stepper_error', 0.000025, minval=0.)


def chain_result(main_real, to_v):
    printer, base, tracking = _base(main_real, [])
    objects = []
    err = None
    try:
        _mcu_init(base.getsection('mcu'), printer.ppins)
        objects.append('mcu')
        for s in base.get_prefix_sections('mcu '):
            _mcu_init(s, printer.ppins)
            objects.append(s.get_name())
        for w in base.get_prefix_sections(''):
            name = w.get_name()
            if name in objects:
                continue
            if _first_word(name) == 'board_pins':
                board_pins.load_config_prefix(base.getsection(name))
                objects.append(name)
    except Exception as e:
        err = to_v(str(e))
    return {'chips': list(printer.ppins.chips), 'objects': objects, 'state': state_of(printer.ppins), 'error': err,
            'tracker': [[s, o, v] for s, o, v in _tracker(tracking)]}


def run_chain(chain_dir, main):
    """chain_result over a scratch copy of the whole chain (texts map the scratch path to /v)."""
    import shutil
    scratch = common.scratch_dir()
    try:
        base = os.path.join(scratch, 'c')
        shutil.copytree(chain_dir, base)
        return chain_result(os.path.join(base, main), lambda t: t.replace(base, '/v'))
    finally:
        shutil.rmtree(scratch, ignore_errors=True)


def _selftest():
    r = run_pins_case({'chips': ['mcu'], 'ops': [
        {'op': 'alias', 'chip': 'mcu', 'alias': 'a', 'pin': 'b'},
        {'op': 'alias', 'chip': 'mcu', 'alias': 'b', 'pin': 'PA1'},
        {'op': 'parse', 'desc': '!^PA1', 'invert': True, 'pullup': True},
        {'op': 'parse', 'desc': '^!PA1', 'invert': True, 'pullup': True},
        {'op': 'lookup', 'desc': 'PA2'}, {'op': 'lookup', 'desc': 'mcu:PA2'}]})
    assert r['state'] == {'mcu': {'aliases': {'a': 'PA1', 'b': 'PA1'}, 'reserved': {}}}, r
    assert r['results'][2] == {'ok': False, 'error': "Invalid pin description '!^PA1'\nFormat is: [^~] [!] [chip_name:] pin_name"}, r
    assert r['results'][3]['value'] == {'chip_name': 'mcu', 'pin': 'PA1', 'invert': 1, 'pullup': 1}, r
    assert r['results'][5] == {'ok': False, 'error': 'pin PA2 used multiple times in config'}, r
    b = run_board_pins_case({'chips': ['mcu'], 'cfg': '[board_pins x]\naliases: a=PA1, b=<res>\n'})
    assert b['ok'] and b['state']['mcu'] == {'aliases': {'a': 'PA1'}, 'reserved': {'b': '<res>'}}, b
    assert b['tracker'] == [['board_pins x', 'mcu', {'tuple': [{'str': 'mcu'}]}],
                            ['board_pins x', 'aliases', {'tuple': [{'tuple': [{'str': 'a'}, {'str': 'PA1'}]},
                                                                   {'tuple': [{'str': 'b'}, {'str': '<res>'}]}]}]], b
    print('selftest ok')


if __name__ == '__main__':
    a = sys.argv[1:]
    if a == ['--selftest']:
        _selftest()
    elif a and a[0] == '--chain' and len(a) in (2, 3):
        print(common.canon(run_chain(a[1], a[2] if len(a) == 3 else 'printer.cfg')))
    else:
        sys.exit('usage: oracle_pins.py --selftest | --chain <dir> [main]')
