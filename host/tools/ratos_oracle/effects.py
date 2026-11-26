# SPDX-License-Identifier: GPL-3.0-only
"""The effects table of the runtime oracle (effects.json) and its interpreter.

A recorder (a non-macro command of a synthetic world) applies the ops listed for the command name it SEES
(gcmd.get_command()) to a small status tree, so that templates that read printer["toolhead"] and friends
branch on realistic values.  The ops are a fixed set; the C++ test kit implements the same set
(Task 7) and the two are cross-checked on the committed golden of the effects_matrix scenario.

Parameters are read through the real GCodeCommand.get_float/get_int/get, so the error texts are Klipper's.
"""
import copy, json, re

AXES = 'xyz'
WAIT_KINDS = ('None', 'MovesIdle', 'Homing', 'Heater', 'TempRange', 'ProbeRun', 'IdleThenMotorsOff',
              'Throttle', 'Until')
OPS = ('set', 'set_param', 'home', 'move', 'save_state', 'restore_state', 'fail', 'wait', 'script')
_PARAM_RE = re.compile(r'\{([A-Za-z0-9_]+)\}')


class EffectsState:
    """The mutable status tree (a deep copy of the ctx) plus the saved gcode states."""
    def __init__(self, status):
        self.status = status
        self.saved = {}


def get_path(status, path):
    node = status
    for key in path.split('/'):
        node = node[key]
    return node


def set_path(status, path, value):
    keys = path.split('/')
    node = status
    for key in keys[:-1]:
        nxt = node.get(key)
        if not isinstance(nxt, dict):
            nxt = node[key] = {}
        node = nxt
    node[keys[-1]] = value


def validate_ops(name, ops):
    for i, op in enumerate(ops):
        if op.get('op') not in OPS:
            raise ValueError('effects: %s op %d: unknown op %r' % (name, i, op.get('op')))
        if op['op'] == 'wait' and op.get('kind') not in WAIT_KINDS:
            raise ValueError('effects: %s op %d: unknown wait kind %r' % (name, i, op.get('kind')))
        if op['op'] == 'script' and i != len(ops) - 1:
            raise ValueError('effects: %s: a script op must be the last op' % (name,))


class Effects:
    def __init__(self, constants, commands):
        self.constants = constants
        self.commands = commands
        for name, ops in commands.items():
            validate_ops(name, ops)

    @classmethod
    def load(cls, path):
        with open(path, encoding='utf-8') as f:
            data = json.load(f)
        if data.get('version') != 1:
            raise ValueError('effects.json: unsupported version %r' % (data.get('version'),))
        return cls(data['constants'], data['commands'])

    def with_commands(self, extra, skip_global):
        """The table of one world: the global commands (unless skip_global) plus the world's own."""
        commands = {} if skip_global else dict(self.commands)
        commands.update(extra)
        return Effects(self.constants, commands)

    # ---------------------------------------------------------------------------------------
    def apply(self, cmd_name, gcmd, state):
        """Apply the ops of cmd_name.  Returns (fx, pending): fx is {path: value} (insertion order, the final
        value per path); pending is {'waits': [kind...], 'script': None | {'text', 'catch'}}.  A CommandError
        propagates and leaves the earlier ops applied."""
        fx = {}
        pending = {'waits': [], 'script': None}
        params = gcmd.get_command_parameters()
        for op in self.commands.get(cmd_name, []):
            kind = op['op']
            if kind == 'wait':
                pending['waits'].append(op['kind'])
                continue
            if kind == 'script':
                pending['script'] = {'text': op['text'], 'catch': bool(op.get('catch', False))}
                continue
            path = op.get('path')
            if path is not None:
                skip = False
                def sub(m):
                    nonlocal skip
                    key = m.group(1)
                    if key not in params:
                        skip = True
                        return ''
                    return params[key]
                path = _PARAM_RE.sub(sub, path)
                if skip:
                    continue
            getattr(self, '_op_' + kind)(op, path, gcmd, state, fx)
        return fx, pending

    # ---------------------------------------------------------------------------------------
    @staticmethod
    def _put(state, path, value, fx):
        set_path(state.status, path, value)
        fx[path] = copy.deepcopy(value)

    def _op_set(self, op, path, gcmd, state, fx):
        self._put(state, path, copy.deepcopy(op['value']), fx)

    def _op_set_param(self, op, path, gcmd, state, fx):
        param = op['param']
        has_default = 'default' in op
        if param not in gcmd.get_command_parameters() and not has_default:
            return
        kind = op.get('as', 'float')
        default = op.get('default')
        if kind == 'float':
            value = gcmd.get_float(param, default) if has_default else gcmd.get_float(param)
        elif kind == 'int':
            value = gcmd.get_int(param, default) if has_default else gcmd.get_int(param)
        elif kind == 'str':
            value = gcmd.get(param, default) if has_default else gcmd.get(param)
        else:
            raise ValueError('effects: set_param: unknown "as" %r' % (kind,))
        if 'div' in op:
            value = value / op['div']
        self._put(state, path, value, fx)

    def _op_home(self, op, path, gcmd, state, fx):
        params = gcmd.get_command_parameters()
        axes = [a for a in AXES if a.upper() in params] or list(AXES)
        homed = get_path(state.status, 'toolhead/homed_axes')
        union = ''.join(a for a in AXES if a in homed or a in axes)
        self._put(state, 'toolhead/homed_axes', union, fx)
        home = self.constants['home_position']
        for a in axes:
            self._put(state, 'toolhead/position/' + a, home[a], fx)
            self._put(state, 'gcode_move/gcode_position/' + a, home[a], fx)

    def _op_move(self, op, path, gcmd, state, fx):
        st = state.status
        for a in 'xyze':
            if a.upper() not in gcmd.get_command_parameters():
                continue
            value = gcmd.get_float(a.upper())
            absolute = get_path(st, 'gcode_move/absolute_extrude' if a == 'e'
                                else 'gcode_move/absolute_coordinates')
            if not absolute:
                value = get_path(st, 'gcode_move/gcode_position/' + a) + value
            self._put(state, 'toolhead/position/' + a, value, fx)
            self._put(state, 'gcode_move/gcode_position/' + a, value, fx)

    def _op_save_state(self, op, path, gcmd, state, fx):
        name = gcmd.get('NAME', 'default')
        st = state.status
        state.saved[name] = copy.deepcopy({
            'absolute_coordinates': get_path(st, 'gcode_move/absolute_coordinates'),
            'absolute_extrude': get_path(st, 'gcode_move/absolute_extrude'),
            'gcode_position': get_path(st, 'gcode_move/gcode_position'),
            'position': get_path(st, 'toolhead/position')})

    def _op_restore_state(self, op, path, gcmd, state, fx):
        name = gcmd.get('NAME', 'default')
        saved = state.saved.get(name)
        if saved is None:
            raise gcmd.error('Unknown g-code state: %s' % (name,))
        self._put(state, 'gcode_move/absolute_coordinates', saved['absolute_coordinates'], fx)
        self._put(state, 'gcode_move/absolute_extrude', saved['absolute_extrude'], fx)
        for a in 'xyze':
            self._put(state, 'gcode_move/gcode_position/' + a, saved['gcode_position'][a], fx)
        for a in 'xyze':
            self._put(state, 'toolhead/position/' + a, saved['position'][a], fx)

    def _op_fail(self, op, path, gcmd, state, fx):
        raise gcmd.error(op['message'])
