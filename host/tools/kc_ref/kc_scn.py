#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Scenario tools for the kc reference harness (contract 4.3, amendments 49 and 59). Standard library only.

  kc_scn.py validate <file>...                 check scenario files against the schema of contract 4.3
  kc_scn.py gen-gap  --base <file> --gap <s>   one chunk per G-code line, at = chunk.at + k*gap; writes <base id>_gap<s>.json
  kc_scn.py gen-r2f  --base <file> --r2f <s>   ready_to_feed = s; writes <base id>_r2f<s>.json
  kc_scn.py gen-cost --base <file> --ms <ms>   cost.per_command_ms = ms; writes <base id>_cost<ms>.json
  kc_scn.py list <dir>                         print the id of every scenario below <dir>, one per line, sorted bytewise

The generated file is written beside the base file and its path is printed. The suffix is the argument text exactly as typed
(`--gap 2.0` gives w1_gap2.0, `--ms 2` gives w1_cost2); the library functions take an optional `tag` that defaults to str(value).
load(path) is how kc_ref.py and the feeder read a scenario: a `file` chunk becomes a `gcode` chunk holding the file's text, one chunk per
source chunk, `at` unchanged (W1 stays ONE chunk, so a real-time run draws one jitter value for it). Only gen_gap splits a chunk, into one
chunk per line of its text; gen_r2f and gen_cost keep the chunks as loaded.

A generated scenario drops `expect.class_sizes` of its base (the variant has its own sizes); `expect.end` is kept.

`config.autosave` (contract 5.8) is optional under any config kind: a list of at most 20 objects with exactly the non-empty string keys
`section`, `option` and `value` (the first two without `#`, `[`, `]`, `=` or a newline, the value without a newline); a problem is reported as
`config.autosave[<i>] <what>`. render_autosave(items) is the text of the SAVE_CONFIG block that kc_ref.build_pi appends to the private printer.cfg.

Exit codes: 0 ok; 2 invalid scenario, bad usage or unreadable input (message `kc_scn: <id>: <reason>` on stderr).
"""
import argparse
import copy
import json
import math
import os
import sys

CHANNELS = ('m', 'm2', 'k', 's', 'e', 't', 'cfg', 'obj')
ENDS = ('eof_restart', 'error_exit', 'limit')
KINDS = ('owner', 'file')
AUTOSAVE_MAX = 20       # items of config.autosave (contract 5.8)
AUTOSAVE_KEYS = ('section', 'option', 'value')
AUTOSAVE_HEADER = ('\n#*# <---------------------- SAVE_CONFIG ---------------------->\n'
                   '#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.\n#*#\n')    # Klipper configfile.py AUTOSAVE_HEADER
REQUIRED = ('id', 'title', 'config', 'dict', 'ready_to_feed', 'chunks', 'eof_at', 'cost', 'channels', 'expect')
CHUNK_LIMIT = 4096      # a chunk must be under this many bytes unless the scenario sets "split_test": true (SPEC 5.3.2)
ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..'))


class ScnError(Exception):
    """A scenario problem; str() is the whole stderr line."""

    def __init__(self, sid, why):
        super().__init__('kc_scn: %s: %s' % (sid, why))


def _num(v):
    return isinstance(v, (int, float)) and not isinstance(v, bool)


def _read_text(path):
    with open(path, encoding='utf-8', newline='') as f:     # exact bytes: a feed must not be re-lined
        return f.read()


def _check_autosave(items):
    """The first problem of a `config.autosave` value (contract 5.8) as a string, or None."""
    if not isinstance(items, list):
        return 'config.autosave must be a list'
    for i, it in enumerate(items):
        pre = 'config.autosave[%d]' % i
        if i >= AUTOSAVE_MAX:
            return '%s is beyond the limit of %d items' % (pre, AUTOSAVE_MAX)
        if not isinstance(it, dict):
            return '%s is not an object' % pre
        for k in AUTOSAVE_KEYS:
            if k not in it:
                return '%s is missing key %s' % (pre, k)
        for k in it:
            if k not in AUTOSAVE_KEYS:
                return '%s has an unexpected key %s' % (pre, k)
        for k in AUTOSAVE_KEYS:
            v = it[k]
            if not isinstance(v, str):
                return '%s %s is not a string' % (pre, k)
            if not v:
                return '%s %s is empty' % (pre, k)
            if k == 'value':
                if '\n' in v:
                    return '%s value must not hold a newline' % pre
            elif any(ch in v for ch in '#[]=\n'):
                return '%s %s must not hold #, [, ], = or a newline' % (pre, k)
    return None


def render_autosave(items):
    """The SAVE_CONFIG block of `items` (contract 5.8; Klipper configfile.py:239-243 and 352-362): the header, then the sections in
    first-appearance order, each as `#*# [section]` and its `#*# option = value` lines in list order; a `#*#` line between two sections
    and nothing after the last one."""
    sections = {}
    for it in items:
        sections.setdefault(it['section'], []).append(it)
    parts = []
    for sec, its in sections.items():
        parts.append('#*# [%s]\n' % sec + ''.join('#*# %s = %s\n' % (it['option'], it['value']) for it in its))
    return AUTOSAVE_HEADER + '#*#\n'.join(parts)


def _check(d, stem, scn_dir):
    """Return the first problem of scenario dict `d` (file stem `stem`, directory `scn_dir`) as a string, or None."""
    if not isinstance(d, dict):
        return 'the top level is not a JSON object'
    for k in REQUIRED:
        if k not in d:
            return 'missing key %s' % k
    if d['id'] != stem:
        return 'id %r does not match the file stem %r' % (d['id'], stem)
    if not isinstance(d['title'], str):
        return 'title is not a string'
    cfg = d['config']
    if not isinstance(cfg, dict) or cfg.get('kind') not in KINDS:
        return 'config.kind must be one of %s' % '|'.join(KINDS)
    if cfg['kind'] == 'file':
        p = cfg.get('path')
        if not isinstance(p, str) or not p:
            return 'config.kind file needs a path'
        if not os.path.isfile(os.path.join(ROOT, p)):
            return 'config path %s does not exist' % p
    if 'autosave' in cfg:
        why = _check_autosave(cfg['autosave'])
        if why:
            return why
    if not isinstance(d['dict'], str) or not d['dict']:
        return 'dict is not a dictionary id'
    if 'rpi_dict' in d and (not isinstance(d['rpi_dict'], str) or not d['rpi_dict']):
        return 'rpi_dict is not a dictionary id'
    if not _num(d['ready_to_feed']) or d['ready_to_feed'] < 0:
        return 'ready_to_feed is not a number of seconds >= 0'
    split_test = d.get('split_test', False)
    if not isinstance(split_test, bool):
        return 'split_test is not a boolean'
    chunks = d['chunks']
    if not isinstance(chunks, list):
        return 'chunks is not a list'
    last = None
    for i, c in enumerate(chunks):
        if not isinstance(c, dict):
            return 'chunk %d is not an object' % i
        if not _num(c.get('at')) or c['at'] < 0:
            return 'chunk %d: at is not a number of seconds >= 0' % i
        if last is not None and c['at'] < last:
            return 'chunks are not sorted by at (chunk %d)' % i
        last = c['at']
        if ('file' in c) == ('gcode' in c):
            return 'chunk %d must have exactly one of file or gcode' % i
        if 'file' in c:
            f = c['file']
            if not isinstance(f, str) or not f or os.path.isabs(f) or '..' in f.split('/'):
                return 'chunk %d: file must be a path below the scenario directory' % i
            fp = os.path.join(scn_dir, f)
            if not os.path.isfile(fp):
                return 'chunk %d: file %s does not exist next to the scenario' % (i, f)
            size = os.path.getsize(fp)
        else:
            if not isinstance(c['gcode'], str):
                return 'chunk %d: gcode is not a string' % i
            size = len(c['gcode'].encode('utf-8'))
        if size >= CHUNK_LIMIT and not split_test:
            return 'chunk %d is %d bytes (must be under %d unless "split_test": true)' % (i, size, CHUNK_LIMIT)
    eof = d['eof_at']
    if eof is not None:
        if not _num(eof):
            return 'eof_at is not null or a number of seconds'
        if last is not None and eof < last:
            return 'eof_at %s is before the last chunk at %s' % (eof, last)
    cost = d['cost']
    if not isinstance(cost, dict):
        return 'cost is not an object'
    for k in ('per_command_ms', 'per_1000_steps_ms'):
        if not _num(cost.get(k)) or cost[k] < 0:
            return 'cost.%s is not a number >= 0' % k
        if k == 'per_1000_steps_ms' and cost[k] != 0:        # I5: no run ever got a step count back from the helper (amendment 90)
            return 'cost.per_1000_steps_ms must be 0: the knob is inert (amendment 90)'
    ch = d['channels']
    if not isinstance(ch, list):
        return 'channels is not a list'
    for c in ch:
        if c not in CHANNELS:
            return 'unknown channel %r (allowed: %s)' % (c, ' '.join(CHANNELS))
    ex = d['expect']
    if not isinstance(ex, dict) or ex.get('end') not in ENDS:
        return 'expect.end must be one of %s' % '|'.join(ENDS)
    cs = ex.get('class_sizes')
    if cs is not None and (not isinstance(cs, dict) or not all(isinstance(k, str) and isinstance(v, int) and not isinstance(v, bool)
                                                              for k, v in cs.items())):
        return 'expect.class_sizes is not an object of integers'
    return None


def _stem(path):
    return os.path.splitext(os.path.basename(path))[0]


def _read_json(path):
    stem = _stem(path)
    try:
        with open(path, encoding='utf-8') as f:
            return json.load(f)
    except OSError as e:
        raise ScnError(stem, 'cannot read %s (%s)' % (path, e.strerror))
    except ValueError as e:
        raise ScnError(stem, 'not valid JSON (%s)' % e)


def validate(path):
    """Raise ScnError unless the scenario file is valid."""
    d = _read_json(path)
    why = _check(d, _stem(path), os.path.dirname(os.path.abspath(path)))
    if why:
        raise ScnError(d['id'] if isinstance(d, dict) and isinstance(d.get('id'), str) else _stem(path), why)


def load(path):
    """The scenario with every `file` chunk resolved to a `gcode` chunk (the file's text); same chunk count, `at` unchanged."""
    d = _read_json(path)
    sid = d.get('id', _stem(path)) if isinstance(d, dict) else _stem(path)
    if not isinstance(d, dict) or not isinstance(d.get('chunks'), list):
        raise ScnError(sid, 'no chunks list')
    scn_dir = os.path.dirname(os.path.abspath(path))
    for i, c in enumerate(d['chunks']):
        if not isinstance(c, dict) or ('file' in c) == ('gcode' in c):
            raise ScnError(sid, 'chunk %d must have exactly one of file or gcode' % i)
        if 'file' in c:
            try:
                text = _read_text(os.path.join(scn_dir, c['file']))
            except OSError as e:
                raise ScnError(sid, 'chunk %d: cannot read %s (%s)' % (i, c['file'], e.strerror))
            d['chunks'][i] = {'at': c['at'], 'gcode': text}
    return d


def _derive(base, new_id, suffix):
    s = copy.deepcopy(base)
    s['id'] = new_id
    s['title'] = '%s, %s' % (base['title'], suffix)
    s['expect'].pop('class_sizes', None)    # the base's sizes are its own: a gap, r2f or cost variant measures other ones (W1 cost 0.5: D22 is 3)
    return s


def gen_gap(base, gap, tag=None):
    """One chunk per line of every source chunk, at = chunk.at + k*gap; eof_at = last chunk at + gap (13 lines of W1: 13*gap)."""
    tag = str(gap) if tag is None else tag
    s = _derive(base, '%s_gap%s' % (base['id'], tag), 'gap %s s' % tag)
    chunks = []
    for c in base['chunks']:
        for k, line in enumerate(c['gcode'].splitlines(True)):
            chunks.append({'at': round(c['at'] + k * gap, 9), 'gcode': line if line.endswith('\n') else line + '\n'})
    s['chunks'] = chunks
    if chunks:
        eof = round(chunks[-1]['at'] + gap, 9)
        s['eof_at'] = eof if base['eof_at'] is None else max(base['eof_at'], eof)
    return s


def gen_r2f(base, r2f, tag=None):
    tag = str(r2f) if tag is None else tag
    s = _derive(base, '%s_r2f%s' % (base['id'], tag), 'ready_to_feed %s s' % tag)
    s['ready_to_feed'] = r2f
    return s


def gen_cost(base, ms, tag=None):
    tag = str(ms) if tag is None else tag
    s = _derive(base, '%s_cost%s' % (base['id'], tag), 'cost %s ms per command' % tag)
    s['cost']['per_command_ms'] = ms
    return s


def _write(base_path, s):
    out = os.path.join(os.path.dirname(base_path), s['id'] + '.json')
    why = _check(s, s['id'], os.path.dirname(os.path.abspath(base_path)))
    if why:
        raise ScnError(s['id'], why)
    with open(out, 'w', encoding='utf-8') as f:
        json.dump(s, f, indent=2, ensure_ascii=False)
        f.write('\n')
    return out


def _positive(text):
    try:
        v = float(text)
    except ValueError:
        raise argparse.ArgumentTypeError('%r is not a number' % text)
    if not (v > 0 and math.isfinite(v)):
        raise argparse.ArgumentTypeError('%r must be greater than 0' % text)
    return text


def _non_negative(text):
    try:
        v = float(text)
    except ValueError:
        raise argparse.ArgumentTypeError('%r is not a number' % text)
    if not (v >= 0 and math.isfinite(v)):
        raise argparse.ArgumentTypeError('%r must not be negative' % text)
    return text


class _Parser(argparse.ArgumentParser):
    def error(self, message):
        self.print_usage(sys.stderr)
        print('kc_scn: %s' % message, file=sys.stderr)
        raise SystemExit(2)


def _parser():
    p = _Parser(prog='kc_scn.py', description=__doc__.split('\n')[0])
    sub = p.add_subparsers(dest='cmd', required=True, parser_class=_Parser)
    v = sub.add_parser('validate')
    v.add_argument('files', nargs='+')
    g = sub.add_parser('gen-gap')
    g.add_argument('--base', required=True)
    g.add_argument('--gap', required=True, type=_positive)
    r = sub.add_parser('gen-r2f')
    r.add_argument('--base', required=True)
    r.add_argument('--r2f', required=True, type=_non_negative)
    c = sub.add_parser('gen-cost')
    c.add_argument('--base', required=True)
    c.add_argument('--ms', required=True, type=_non_negative)
    ls = sub.add_parser('list')
    ls.add_argument('dir')
    return p


def main(argv=None):
    try:
        a = _parser().parse_args(argv)
    except SystemExit as e:
        return e.code if isinstance(e.code, int) else 2
    try:
        if a.cmd == 'validate':
            err = 0
            for path in a.files:
                try:
                    validate(path)
                except ScnError as e:
                    print(e, file=sys.stderr)
                    err = 2
            if not err:
                print('kc_scn: ok (%d scenarios)' % len(a.files))
            return err
        if a.cmd == 'list':
            if not os.path.isdir(a.dir):
                print('kc_scn: list: %s is not a directory' % a.dir, file=sys.stderr)
                return 2
            ids = sorted(os.path.splitext(f)[0] for _, _, files in os.walk(a.dir) for f in files if f.endswith('.json'))
            for i in ids:
                print(i)
            return 0
        base = load(a.base)
        if a.cmd == 'gen-gap':
            s = gen_gap(base, float(a.gap), tag=a.gap)
        elif a.cmd == 'gen-r2f':
            s = gen_r2f(base, float(a.r2f), tag=a.r2f)
        else:
            s = gen_cost(base, float(a.ms), tag=a.ms)
        print(_write(a.base, s))
        return 0
    except ScnError as e:
        print(e, file=sys.stderr)
        return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
