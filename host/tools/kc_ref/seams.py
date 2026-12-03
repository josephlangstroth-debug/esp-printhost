#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""seams.py: the seam spike of SPEC 5.8.6 (risk 12). Runs inside the noble sandbox (host/tools/kc_ref/kc_noble.sh), cwd = the worktree copy root:

  seams.py --scenario <scenario.json>

Runs the scenario's printer config in the virtual-time launcher (kc_ref.py) with an empty script and one added G-code line, KC_SEAM_RUN, that
makes the three attempts of SPEC 5.8.6 after klippy:ready, each in its own try block (a Python exception becomes `fails (<exception text>)`):

  adc    MCU_adc._handle_analog_in_state of the extruder thermistor is called with a scripted ADC reading; holds when the heater's
         get_status temperature changes
  probe  ProbeSessionHelper.run_probe is replaced by a lookup in a surface table and one PROBE command runs; holds when PROBE reports the
         table's value
  tmc    MCU_TMC_uart.set_register is wrapped so start_args['debugoutput'] is None only while it runs, tmcuart_send_cmd of every TMC uart
         is replaced by a recording fake that answers IFCNT reads, and one SET_TMC_CURRENT command runs; holds when the fake saw a write

stdout is exactly three lines, `seam adc: ...`, `seam probe: ...`, `seam tmc: ...`, each `holds` or `fails (<reason>)`; details go to stderr.
Exit 0 whatever the verdicts; 2 usage or scenario error; 3 a harness error (kc_ref could not run the scenario). Not a G0 criterion.
"""
import argparse
import contextlib
import json
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import kc_ref  # noqa: E402  (standard library only; Klipper is imported by run())

NAMES = ('adc', 'probe', 'tmc')
ADC_TEMP = 200.0                                    # the scripted reading is the ADC value of this temperature (degrees C)
ADC_PRINT_TIME = 2.0                                # the print time of the scripted reading (any time above the heater's initial 0.0)
PROBE_TABLE = {(0.0, 0.0): 1.25}                    # (x, y) of the toolhead -> z of the surface; DEFAULT_Z elsewhere
DEFAULT_Z = 1.25
TMC_STEPPER = 'stepper_x'
TMC_CURRENT = 0.5
TMC_IFCNT = 0x02                                    # TMC2209 IFCNT register


def fails(why):
    """`fails (<reason>)` on one line; an exception gives its text (its type name when the text is empty)."""
    text = str(why)
    if isinstance(why, BaseException) and not text:
        text = type(why).__name__
    return 'fails (%s)' % ' '.join(text.split())


def note(msg):
    print('seams: %s' % msg, file=sys.stderr)


def attempt_adc(printer, out):
    heater = printer.lookup_object('heaters').lookup_heater('extruder')
    adc = heater.sensor.mcu_adc
    if not adc._inv_max_adc:
        return fails('the extruder ADC was not configured (no analog_in oid)')
    value = int(round(heater.sensor.adc_convert.calc_adc(ADC_TEMP) / adc._inv_max_adc))
    eventtime = printer.get_reactor().monotonic()
    before = heater.get_status(eventtime)['temperature']
    mcu = adc.get_mcu()
    next_clock = mcu.print_time_to_clock(ADC_PRINT_TIME) + adc._report_clock
    adc._handle_analog_in_state({'oid': adc._oid, 'value': value, 'next_clock': next_clock & 0xffffffff})
    after = heater.get_status(eventtime)['temperature']
    note('adc: value %d, extruder temperature %r -> %r' % (value, before, after))
    if after == before:
        return fails('extruder temperature stayed %r after a scripted reading of %d' % (before, value))
    return 'holds'


def attempt_probe(printer, out):
    import extras.probe as probe
    gcode = printer.lookup_object('gcode')
    calls = []
    orig = probe.ProbeSessionHelper.run_probe

    def run_probe(self, gcmd):
        x, y = printer.lookup_object('toolhead').get_position()[:2]
        z = PROBE_TABLE.get((round(x, 3), round(y, 3)), DEFAULT_Z)
        calls.append((x, y, z))
        self.results.append([x, y, z])

    probe.ProbeSessionHelper.run_probe = run_probe
    start = len(out)
    try:
        gcode.run_script_from_command('PROBE')
    finally:
        probe.ProbeSessionHelper.run_probe = orig
    note('probe: table calls %r, output %r' % (calls, out[start:]))
    if not calls:
        return fails('PROBE did not reach ProbeSessionHelper.run_probe')
    want = 'Result is z=%.6f' % calls[0][2]
    if not any(want in line for line in out[start:]):
        return fails('PROBE did not report %r' % want)
    return 'holds'


def _serial_bytes(data):
    """The bytes of a tmc uart message with its start and stop bits taken off (the reverse of MCU_TMC_uart_bitbang._add_serial_bits)."""
    n = int.from_bytes(bytes(data), 'little')
    return bytes((n >> (10 * i + 1)) & 0xff for i in range(len(data) * 8 // 10))


class FakeTmcSend:
    """Stands in for a bitbang uart's tmcuart_send_cmd: records (oid, hex(data), read_len, minclock), counts writes in IFCNT, answers reads."""

    def __init__(self, uart, rows):
        self.uart = uart
        self.rows = rows
        self.ifcnt = 0

    def send(self, data, minclock=0, reqclock=0):
        oid, msg, read_len = data
        self.rows.append((oid, bytes(msg).hex(), read_len, minclock))
        raw = _serial_bytes(msg)
        if not read_len:
            self.ifcnt = (self.ifcnt + 1) & 0xff
            return {'read': b''}
        reg = raw[2]
        return {'read': self.uart._encode_write(0x05, 0xff, reg, self.ifcnt if reg == TMC_IFCNT else 0)}


def attempt_tmc(printer, out):
    import extras.tmc_uart as tmc_uart
    gcode = printer.lookup_object('gcode')
    drivers = [obj for _, obj in printer.lookup_objects('tmc2209')]
    if not drivers:
        return fails('the printer has no tmc2209 object')
    rows, fakes = [], {}
    for obj in drivers:
        uart = obj.mcu_tmc.mcu_uart
        if uart not in fakes:
            fakes[uart] = (uart.tmcuart_send_cmd, FakeTmcSend(uart, rows))
    orig = tmc_uart.MCU_TMC_uart.set_register

    def set_register(self, *args, **kw):
        start_args = self.printer.get_start_args()
        saved = start_args.get('debugoutput')
        start_args['debugoutput'] = None            # None only while the real function body runs
        try:
            return orig(self, *args, **kw)
        finally:
            start_args['debugoutput'] = saved

    tmc_uart.MCU_TMC_uart.set_register = set_register
    for uart, (_, fake) in fakes.items():
        uart.tmcuart_send_cmd = fake
    start = len(out)
    try:
        gcode.run_script_from_command('SET_TMC_CURRENT STEPPER=%s CURRENT=%s' % (TMC_STEPPER, TMC_CURRENT))
    finally:
        tmc_uart.MCU_TMC_uart.set_register = orig
        for uart, (real, _) in fakes.items():
            uart.tmcuart_send_cmd = real
    note('tmc: fake rows %r, output %r' % (rows, out[start:]))
    if not any(row[2] == 0 for row in rows):
        return fails('the fake tmcuart_send_cmd saw no write (%d rows)' % len(rows))
    return 'holds'


ATTEMPTS = (('adc', attempt_adc), ('probe', attempt_probe), ('tmc', attempt_tmc))


def run(scenario_path, inputs):
    """Run the scenario with the seam line; returns ({name: verdict}, kc_ref exit code)."""
    sys.path.insert(1, os.path.join(inputs, 'klipper', 'klippy'))
    import gcode
    verdicts, out = {}, []

    def kc_seam_run(gcmd):
        for name, attempt in ATTEMPTS:
            try:
                verdicts[name] = attempt(seam_printer[0], out)
            except Exception as e:                  # noqa: BLE001  (a seam that raises is the finding)
                verdicts[name] = fails(e)

    seam_printer = []
    orig_init = gcode.GCodeDispatch.__init__

    def init(self, printer):
        orig_init(self, printer)
        seam_printer.append(printer)
        self.register_output_handler(out.append)
        self.register_command('KC_SEAM_RUN', kc_seam_run)

    with open(scenario_path, encoding='utf-8') as f:
        scn = json.load(f)
    scn['chunks'] = [{'at': 0.0, 'gcode': 'KC_SEAM_RUN\n'}]
    scn['eof_at'] = 0.0
    scn['channels'] = ['m', 'm2']
    scn['expect'] = {'end': 'eof_restart'}
    tmp = tempfile.mkdtemp(prefix='seams-')
    gcode.GCodeDispatch.__init__ = init
    try:
        path = os.path.join(tmp, scn['id'] + '.json')
        with open(path, 'w', encoding='utf-8') as f:
            json.dump(scn, f)
        with contextlib.redirect_stdout(sys.stderr):
            rc = kc_ref.main(['--scenario', path, '--out', os.path.join(tmp, 'out'), '--inputs', inputs])
    finally:
        gcode.GCodeDispatch.__init__ = orig_init
        shutil.rmtree(tmp, ignore_errors=True)
    return verdicts, rc


class _Parser(argparse.ArgumentParser):
    def error(self, message):
        self.print_usage(sys.stderr)
        print('seams: %s' % message, file=sys.stderr)
        raise SystemExit(2)


def main(argv=None):
    p = _Parser(prog='seams.py', description=__doc__.split('\n')[0])
    p.add_argument('--scenario', required=True)
    try:
        a = p.parse_args(argv)
    except SystemExit as e:
        return e.code if isinstance(e.code, int) else 2
    if not os.path.isfile(a.scenario):
        note('cannot read %s' % a.scenario)
        return 2
    inputs = os.environ.get('KC_INPUTS', '/shared/home/hpc/ratos-esp/kc/inputs')
    verdicts, rc = run(a.scenario, inputs)
    if rc != 0:
        note('kc_ref exited %d' % rc)
        return 2 if rc == 2 else 3
    for name in NAMES:
        print('seam %s: %s' % (name, verdicts.get(name) or fails('not reached')))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
