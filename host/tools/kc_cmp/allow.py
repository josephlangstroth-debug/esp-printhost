# SPDX-License-Identifier: GPL-3.0-only
"""allow.json checks (contract 4.4, P4). Standard library only.

  validate(path, gate=None) -> [str]      one message per violation; [] when the file is acceptable
  load(path) -> dict                      the parsed file; AllowError when it is not a JSON object (kc_cmp exit 4)
  k_patterns(path) -> [compiled regex]    the fullmatch patterns of the channel k entries (the file must validate first)

The file is {"version":1,"entries":[{"channel":"k","regex":"<fullmatch on a K text>","reason":"<one line>","removed_by":"G4"}]}.
Rejected: a channel other than "k" (P4: nothing on M, M2, T, E, S), more than 5 entries, a missing reason, a removed_by not in G0..G12
and, with a gate, any entry whose removed_by is that gate or earlier (gate order G0 < G1 < ... < G12).
"""
import json
import re

GATES = tuple('G%d' % n for n in range(13))
MAX_ENTRIES = 5


class AllowError(ValueError):
    """The allow file cannot be read as JSON (the CLI's exit 4)."""


def gate_index(gate):
    if gate not in GATES:
        raise ValueError('not a gate in G0..G12: %r' % (gate,))
    return GATES.index(gate)


def load(path):
    try:
        with open(path, 'rb') as f:
            data = json.loads(f.read().decode('utf-8'))
    except (ValueError, UnicodeDecodeError) as e:
        raise AllowError('%s is not JSON: %s' % (path, e))
    if not isinstance(data, dict):
        raise AllowError('%s is not a JSON object' % path)
    return data


def validate(path, gate=None):
    limit = gate_index(gate) if gate is not None else None
    try:
        data = load(path)
    except AllowError as e:
        return [str(e)]
    errs = []
    if data.get('version') != 1 or isinstance(data.get('version'), bool):
        errs.append('version is not 1')
    entries = data.get('entries')
    if not isinstance(entries, list):
        return errs + ['entries is not a list']
    if len(entries) > MAX_ENTRIES:
        errs.append('%d entries, at most %d are allowed' % (len(entries), MAX_ENTRIES))
    for n, e in enumerate(entries):
        where = 'entry %d' % n
        if not isinstance(e, dict):
            errs.append('%s is not an object' % where)
            continue
        if e.get('channel') != 'k':
            errs.append('%s: channel %r is not "k" (P4: nothing is allowed on m, m2, t, e or s)' % (where, e.get('channel')))
        rx = e.get('regex')
        if not isinstance(rx, str) or not rx:
            errs.append('%s: regex is missing' % where)
        else:
            try:
                re.compile(rx)
            except re.error as ex:
                errs.append('%s: regex does not compile: %s' % (where, ex))
        reason = e.get('reason')
        if not isinstance(reason, str) or not reason.strip():
            errs.append('%s: reason is missing' % where)
        rb = e.get('removed_by')
        if rb not in GATES:
            errs.append('%s: removed_by %r is not in G0..G12' % (where, rb))
        elif limit is not None and gate_index(rb) <= limit:
            errs.append('%s: removed_by %s is due at gate %s (the entry must be gone)' % (where, rb, gate))
    return errs


def k_patterns(path):
    return [re.compile(e['regex']) for e in load(path).get('entries', []) if e.get('channel') == 'k']
