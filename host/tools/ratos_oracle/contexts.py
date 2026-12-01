# SPDX-License-Identifier: GPL-3.0-only
"""The three printer contexts (cold, ready, printing) for the Jinja2 oracle, and the config include order.

Everything here is code and numbers written for this project. The values are chosen to look like a
Rat Rig V-Minion (180 x 180 x 180) with a BTT SKR 2, an LGX Lite extruder, a Dragonfly hotend and a
generic probe, after Klipper has started. No RatOS text is copied into this file.

A context is {"printer": {object name: status}} where every status is plain JSON. An object that does
not exist on the real machine (dual_carriage, z_tilt, beacon, chamber heater, ...) is simply absent, so
that a macro's `is defined` test takes the same branch as on the real printer.
"""
import collections, json, math, re

OD = collections.OrderedDict

# ----------------------------------------------------------------------------------------------
# Which files make up the config, and in which order
# ----------------------------------------------------------------------------------------------
# This mirrors the file the RatOS Configurator generates for a V-Minion (src/templates/printers/v-minion.ts
# at the pinned commit): renderBoards() puts boards/rpi/config.cfg first (the control board is NOT included
# as a file: the Configurator generates its pin aliases), then renderBase() includes homing.cfg, macros.cfg
# and shell-macros.cfg, then the printer's own v-minion.cfg and macros.cfg, then the extruder and hotend files
# (pasted inline by the Configurator, includes of stepper files stripped; included here), the rpi ADXL345
# sensor, and the probe file. printer.cfg then does `[include RatOS.cfg]` and overrides on top; that generated
# part (stepper positions, pins, speed limits, [gcode_macro RatOS] overrides) is not RatOS file text and is
# out of scope. macros.cfg itself starts with `[include macros/*.cfg]`, so macros/*.cfg (sorted by name)
# come before the body of macros.cfg, exactly as Klipper's include handling does it.
INCLUDE_ORDER = [
    'boards/rpi/config.cfg',
    'homing.cfg',
    'macros.cfg',
    'shell-macros.cfg',
    'printers/v-minion/v-minion.cfg',       # starts with [include ../base.cfg]
    'printers/v-minion/macros.cfg',
    'extruders/lgx-lite.cfg',
    'hotends/dragonfly.cfg',
    'sensors/rpi-adxl345.cfg',
    'z-probe/probe.cfg',
]
# In the 30-file default set but not part of a real install's include chain (see README):
NOT_INCLUDED = [
    'boards/btt-skr-2-429/config.cfg',      # read by the Configurator only for pin metadata
    'boards/btt-skr-2-429/config-3z.cfg',
    '4pin-fans/part-cooling-fan-25khz.cfg', # the Configurator generates the [fan] section itself
    'printers/v-minion/input-shaper-xy.cfg',# the Configurator generates [resonance_tester] itself
    'sensors/adxl345.cfg',                  # controlboard ADXL is generated; rpi-adxl345.cfg is the included one
]


# What the Configurator and the user's printer.cfg add on top of the RatOS files for a default V-Minion with
# a SKR 2: values for sections that the macros read through printer.fastconfig / printer.configfile
# (motor currents, probe offset, speed limits, ...). Our own text and numbers, appended after the includes
# like printer.cfg's overrides, merged by Klipper's normal rules. Not counted as macro sections.
GENERATED_OVERLAY = """
[mcu]
serial: /dev/serial/by-id/usb-Klipper_stm32f429xx_000000000000000000000000-if00
[printer]
max_velocity: 200
max_accel: 3000
minimum_cruise_ratio: 0.5
max_z_velocity: 15
max_z_accel: 200
square_corner_velocity: 5
[tmc2209 stepper_x]
uart_pin: x_uart_pin
run_current: 0.8
stealthchop_threshold: 0
[tmc2209 stepper_y]
uart_pin: y_uart_pin
run_current: 0.8
stealthchop_threshold: 0
[tmc2209 stepper_z]
uart_pin: z_uart_pin
run_current: 0.8
stealthchop_threshold: 0
[probe]
z_offset: 0.8
[gcode_macro RatOS]
variable_macro_travel_speed: 200
variable_macro_travel_accel: 3000
variable_bed_margin_x: [0, 0]
variable_bed_margin_y: [0, 0]
[save_variables]
filename: ~/printer_data/config/saved_variables.cfg
"""


def root_config_text():
    """The synthetic top-level file (stands in for the generated RatOS.cfg plus printer.cfg)."""
    return ''.join('[include %s]\n' % p for p in INCLUDE_ORDER) + GENERATED_OVERLAY


TUPLE_TAG = '__tuple__'
NONFINITE_TAG = '__nonfinite__'   # {"__nonfinite__": "nan" | "inf" | "-inf"}: JSON has no tokens for them


def tag_tuples(obj):
    """Python tuples (exactly tuple, not namedtuples) as {"__tuple__": [items]}: JSON has no tuple, and Klipper
    prints (0.0, 1.0, 1.0) for one, not [0.0, 1.0, 1.0]. The C++ side builds a real tuple from the tagged form."""
    if type(obj) is tuple:
        return OD([(TUPLE_TAG, [tag_tuples(v) for v in obj])])
    if isinstance(obj, list):
        return [tag_tuples(v) for v in obj]
    if isinstance(obj, dict):
        return OD((k, tag_tuples(v)) for k, v in obj.items())
    if isinstance(obj, float) and not math.isfinite(obj):
        return OD([(NONFINITE_TAG, 'nan' if obj != obj else 'inf' if obj > 0 else '-inf')])
    return obj


def untag_nonfinite(obj):
    """The tagged non-finite floats of a loaded JSON value become floats again (nothing else changes). Written in
    scenarios and ctx files by hand where a status value must be inf or nan; the C++ loader reads the same form."""
    if isinstance(obj, dict):
        if len(obj) == 1 and NONFINITE_TAG in obj:
            return {'nan': float('nan'), 'inf': float('inf'), '-inf': float('-inf')}[obj[NONFINITE_TAG]]
        return {k: untag_nonfinite(v) for k, v in obj.items()}
    if isinstance(obj, list):
        return [untag_nonfinite(v) for v in obj]
    return obj


def untag_tuples(obj):
    """The inverse of tag_tuples, for values loaded back from the JSON files."""
    if isinstance(obj, dict):
        if len(obj) == 1 and TUPLE_TAG in obj:
            return tuple(untag_tuples(v) for v in obj[TUPLE_TAG])
        return {k: untag_tuples(v) for k, v in obj.items()}   # a plain dict, as json.loads gave and as Klipper holds
    if isinstance(obj, list):
        return [untag_tuples(v) for v in obj]
    return obj


def dumps(obj, indent=None):
    return json.dumps(tag_tuples(obj), ensure_ascii=False, indent=indent) + '\n'


# ----------------------------------------------------------------------------------------------
# configfile / fastconfig
# ----------------------------------------------------------------------------------------------
_INT_RE = re.compile(r'^[+-]?[0-9]+$')
_FLOAT_RE = re.compile(r'^[+-]?([0-9]+\.?[0-9]*|\.[0-9]+)([eE][+-]?[0-9]+)?$')


def typed(raw):
    """int, then float, then string (the plan's rule for configfile.settings)."""
    s = raw.strip()
    if _INT_RE.match(s):
        return int(s)
    if _FLOAT_RE.match(s):
        return float(s)
    return raw


def build_settings(world):
    """configfile.settings: {lower-case section: {option: value}}.

    gcode_macro and delayed_gcode sections: exactly what Klipper's access tracking records while the
    real GCodeMacro / DelayedGcode objects read their options (so `gcode`, `description`, `variable_*`
    are the raw strings config.get() returns, and `initial_duration` is a float). Every other section:
    each option, typed int, then float, then string."""
    tracked = OD()
    for (section, option), value in world.access.items():
        tracked.setdefault(section, OD())[option] = value
    settings = OD()
    for section in world.fileconfig.sections():
        sl = section.lower()
        if section.split()[0] in ('gcode_macro', 'delayed_gcode'):
            settings[sl] = tracked.get(sl, OD())
        else:
            settings[sl] = OD((o.lower(), typed(world.fileconfig.get(section, o)))
                              for o in world.fileconfig.options(section))
    return settings


# ----------------------------------------------------------------------------------------------
# Static pieces
# ----------------------------------------------------------------------------------------------

def coord(x=0.0, y=0.0, z=0.0, e=0.0):
    # Klipper reports gcode.Coord namedtuples here; JSON has only objects, and the macros use .x .y .z .e
    return OD([('x', x), ('y', y), ('z', z), ('e', e)])


# [gcode_macro T0]: generated by the Configurator (renderToolheadMacro) for a single-toolhead printer.
# Only its variables exist as a printer object here; it is not one of the 188 macros of the config set.
T0_VARIABLES = OD([
    ('join', 0), ('remap', 0), ('alert', ''), ('filament_name', ''), ('filament_type', ''),
    ('filament_temp', 0), ('runout_sensor', ''), ('active', True), ('color', '7bff33'),
    ('hotend_type', 'STANDARD'), ('has_cht_nozzle', False),
    ('cooling_position_to_nozzle_distance', 40),
    ('tooolhead_sensor_to_extruder_gear_distance', 15),
    ('extruder_gear_to_cooling_position_distance', 30),
    ('filament_loading_nozzle_offset', -5), ('filament_grabbing_length', 5), ('filament_grabbing_speed', 1),
    ('enable_insert_detection', True), ('enable_runout_detection', True), ('enable_clog_detection', True),
    ('unload_after_runout', True), ('purge_after_load', 0), ('purge_before_unload', 0),
    ('extruder_load_speed', 60), ('filament_load_speed', 10), ('standby', False),
    ('temperature_offset', 0), ('has_oozeguard', False), ('has_front_arm_nozzle_wiper', False),
    ('toolhead_sensor_button_only_when_sensor_enabled', False),
    ('toolhead_detect_clog_only_when_sensor_enabled', True),
    ('resume_after_insert', False),
])

# Variables that Klipper's startup macros set at run time (CALCULATE_PRINTABLE_AREA, ENSURE_CRITICAL_RATOS_INIT):
# the printable area of a 180 x 180 V-Minion with zero bed margin. Applied in every context.
RUNTIME_MACRO_VARIABLES = {
    'gcode_macro RatOS': OD([('printable_x_max', 180.0), ('printable_y_max', 180.0)]),
    'gcode_macro CALCULATE_PRINTABLE_AREA': OD([('calculated', True)]),
    'gcode_macro ENSURE_CRITICAL_RATOS_INIT': OD([('completed', True)]),
}

# State of the machine in each context
STATE = {
    'cold': dict(homed='', pos=(0.0, 0.0, 0.0, 0.0), ext_t=21.0, ext_target=0.0, bed_t=21.0, bed_target=0.0,
                 idle='Idle', print_state='standby', fan=0.0, active=False, sdcard_active=False, mesh=False),
    'ready': dict(homed='xyz', pos=(90.0, 90.0, 10.0, 0.0), ext_t=215.0, ext_target=215.0, bed_t=60.0,
                  bed_target=60.0, idle='Ready', print_state='standby', fan=0.0, active=False,
                  sdcard_active=False, mesh=True),
    'printing': dict(homed='xyz', pos=(90.0, 90.0, 10.0, 0.0), ext_t=215.0, ext_target=215.0, bed_t=60.0,
                     bed_target=60.0, idle='Printing', print_state='printing', fan=0.4, active=True,
                     sdcard_active=True, mesh=True),
}


def build_printer(world, name, settings):
    st = STATE[name]
    p = OD()
    cfg_status = OD([('config', world.raw_config), ('settings', settings), ('warnings', [])])
    p['configfile'] = OD([('config', world.raw_config), ('settings', settings), ('warnings', []),
                          ('save_config_pending', False), ('save_config_pending_items', OD())])
    p['fastconfig'] = cfg_status

    # --- every [gcode_macro NAME] object: its variables
    for section, defaults in world.macro_defaults.items():
        vars_ = OD((k, v) for k, v in defaults.items())
        for k, v in RUNTIME_MACRO_VARIABLES.get(section, {}).items():
            vars_[k] = v
        if name == 'printing':
            if 'is_printing_gcode' in vars_:
                vars_['is_printing_gcode'] = True
            if section == 'gcode_macro _ON_LAYER_CHANGE' and 'layer_number' in vars_:
                vars_['layer_number'] = 5
        p[section] = vars_
    t0 = OD(T0_VARIABLES)
    p['gcode_macro T0'] = t0

    # --- Klipper core objects
    x, y, z, e = st['pos']
    p['toolhead'] = OD([
        ('homed_axes', st['homed']), ('print_time', 0.0), ('stalls', 0), ('estimated_print_time', 0.0),
        ('extruder', 'extruder'), ('position', coord(x, y, z, e)),
        ('max_velocity', 200.0), ('max_accel', 3000.0), ('minimum_cruise_ratio', 0.5),
        ('square_corner_velocity', 5.0),
        ('axis_minimum', coord(0.0, 0.0, -5.0, 0.0)), ('axis_maximum', coord(180.0, 180.0, 180.0, 0.0)),
    ])
    p['gcode_move'] = OD([
        ('speed_factor', 1.0), ('speed', 1500.0), ('extrude_factor', 1.0),
        ('absolute_coordinates', True), ('absolute_extrude', True),
        ('homing_origin', coord(0.0, 0.0, 0.0, 0.0)),
        ('position', coord(x, y, z, e)), ('gcode_position', coord(x, y, z, e)),
    ])
    p['extruder'] = OD([
        ('temperature', st['ext_t']), ('target', st['ext_target']), ('power', 0.31 if st['ext_target'] else 0.0),
        ('can_extrude', st['ext_t'] >= 170.0), ('pressure_advance', 0.04), ('smooth_time', 0.04),
        ('motion_queue', None),
    ])
    p['heater_bed'] = OD([
        ('temperature', st['bed_t']), ('target', st['bed_target']), ('power', 0.2 if st['bed_target'] else 0.0),
    ])
    p['fan'] = OD([('speed', st['fan']), ('rpm', None)])
    p['heater_fan toolhead_cooling_fan'] = OD([('speed', 1.0 if st['ext_target'] else 0.0), ('rpm', None)])
    p['controller_fan controller_fan'] = OD([('speed', 0.0), ('rpm', None)])
    p['temperature_sensor raspberry_pi'] = OD([
        ('temperature', 45.2), ('measured_min_temp', 38.0), ('measured_max_temp', 51.4)])
    p['probe'] = OD([('name', 'probe'), ('last_query', False), ('last_z_result', 0.0)])
    if st['mesh']:
        p['bed_mesh'] = OD([
            ('profile_name', 'default'), ('mesh_min', [10.0, 10.0]), ('mesh_max', [170.0, 170.0]),
            ('probed_matrix', [[0.01, 0.02, 0.0], [0.0, 0.03, 0.01], [-0.01, 0.0, 0.02]]),
            ('mesh_matrix', [[0.01, 0.02, 0.0], [0.0, 0.03, 0.01], [-0.01, 0.0, 0.02]]),
            ('profiles', OD([('default', OD([('points', [[0.01, 0.02, 0.0], [0.0, 0.03, 0.01], [-0.01, 0.0, 0.02]]),
                                             ('mesh_params', OD([('min_x', 10.0), ('max_x', 170.0),
                                                                 ('min_y', 10.0), ('max_y', 170.0),
                                                                 ('x_count', 3), ('y_count', 3),
                                                                 ('mesh_x_pps', 2), ('mesh_y_pps', 2),
                                                                 ('algo', 'bicubic'), ('tension', 0.2)]))]))])),
        ])
    else:
        p['bed_mesh'] = OD([('profile_name', ''), ('mesh_min', [0.0, 0.0]), ('mesh_max', [0.0, 0.0]),
                            ('probed_matrix', [[]]), ('mesh_matrix', [[]]), ('profiles', OD())])
    p['print_stats'] = OD([
        ('filename', 'benchy.gcode' if st['active'] else ''),
        ('total_duration', 1234.5 if st['active'] else 0.0), ('print_duration', 1200.25 if st['active'] else 0.0),
        ('filament_used', 3456.7 if st['active'] else 0.0), ('state', st['print_state']), ('message', ''),
        ('info', OD([('total_layer', 240 if st['active'] else None), ('current_layer', 5 if st['active'] else None)])),
    ])
    p['virtual_sdcard'] = OD([
        ('file_path', '/home/pi/printer_data/gcodes/benchy.gcode' if st['active'] else None),
        ('progress', 0.42 if st['active'] else 0.0), ('is_active', st['sdcard_active']),
        ('file_position', 420000 if st['active'] else 0), ('file_size', 1000000 if st['active'] else 0),
    ])
    p['pause_resume'] = OD([('is_paused', False)])
    p['idle_timeout'] = OD([('state', st['idle']), ('printing_time', 1200.0 if st['active'] else 0.0)])
    p['display_status'] = OD([('progress', 0.42 if st['active'] else 0.0), ('message', None)])
    p['exclude_object'] = OD([('objects', []), ('excluded_objects', []), ('current_object', None)])
    p['webhooks'] = OD([('state', 'ready'), ('state_message', 'Printer is ready')])
    p['firmware_retraction'] = OD([('retract_length', 0.8), ('retract_speed', 35.0),
                                   ('unretract_extra_length', 0.0), ('unretract_speed', 35.0)])
    p['skew_correction'] = OD([('current_profile_name', None)])

    # --- RatOS objects
    p['ratos'] = OD([
        ('name', 'ratos'), ('last_processed_file_result', None),
        ('last_check_bed_mesh_profile_exists_result', None),
        ('safe_home_position', [90.0, 90.0]), ('last_move_to_safe_z_home_position', None),
    ])
    p['named_offsets'] = OD([
        ('toolhead_alignment', coord()), ('idex_mode', coord()), ('true_zero_correction', coord()),
        ('hotend_thermal_expansion', coord()), ('user_probe_z_offset', coord()), ('combined_offset', coord()),
    ])
    p['save_variables'] = OD([('variables', OD([
        ('nozzle_expansion_coefficient_t0', 0.06),
    ]))])
    return p


def build_contexts(world):
    settings = build_settings(world)
    return OD((name, OD([('printer', build_printer(world, name, settings))]))
              for name in ('cold', 'ready', 'printing'))
