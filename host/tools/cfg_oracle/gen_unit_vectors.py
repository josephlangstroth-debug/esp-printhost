# SPDX-License-Identifier: GPL-3.0-only
"""Unit vectors for the ph_cfg library, one section per task (invented inputs only; expected values come from the real
Python functions: str.strip, re, bytes.decode, repr, str.lower). Stdlib only.

    python3 -I -X utf8 gen_unit_vectors.py --update <section>
    python3 -I -X utf8 gen_unit_vectors.py --check [section]

Files: host/test/cfg/vectors/unit/<section>.jsonl, first line '# python 3.12.3'; manifest host/test/cfg/vectors/unit.sha256
(first line '# python 3.12.3', then '<sha256>  vectors/unit/<section>.jsonl'); --update rewrites only its section's line.
Section 'pack' (a FILE_SECTIONS entry) writes the binary vectors/pack/small.rpk and small.json instead of a .jsonl.
Case format: {"id", "op", "in", "expect"}; bytes that are not UTF-8 text are given as hex strings."""
import hashlib, json, os, platform, re, sys

PYVER = '3.12.3'
HERE = os.path.dirname(os.path.abspath(__file__))
HOST = os.path.dirname(os.path.dirname(HERE))
CFG = os.path.join(HOST, 'test', 'cfg')
UNIT = os.path.join(CFG, 'vectors', 'unit')
MANIFEST = os.path.join(HOST, 'test', 'cfg', 'vectors', 'unit.sha256')
HEADER = '# python ' + PYVER + '\n'

SPACES = [0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x1C, 0x1D, 0x1E, 0x1F, 0x20, 0x85, 0xA0, 0x1680] + list(range(0x2000, 0x200B)) + \
         [0x2028, 0x2029, 0x202F, 0x205F, 0x3000]
LOOKALIKES = [0x200B, 0x180E, 0xFEFF, 0x2060]
_NONSPACE = re.compile(r'\S')


def section_pyrules():
    cases = []

    def add(op, name, inp, expect):
        cases.append({'id': '%s_%s_%d' % (op, name, len(cases)), 'op': op, 'in': inp, 'expect': expect})

    def strip_case(name, s):
        add('strip', name, s, {'both': s.strip(), 'left': s.lstrip(), 'right': s.rstrip()})

    for c in SPACES:
        ch = chr(c)
        strip_case('u%04x_alone' % c, ch)
        strip_case('u%04x_both_ends' % c, ch + 'x' + ch)
        strip_case('u%04x_doubled' % c, ch + ch + 'x' + ch + ch)
        strip_case('u%04x_inside' % c, 'a' + ch + 'b')
    for c in LOOKALIKES:
        ch = chr(c)
        strip_case('u%04x_alone' % c, ch)
        strip_case('u%04x_both_ends' % c, ch + 'x' + ch)
    strip_case('empty', '')
    strip_case('one_space', ' ')
    strip_case('plain', 'abc')
    strip_case('mixed_run', ' \t  x y　\n')

    def indent_case(name, s):
        m = _NONSPACE.search(s)
        add('indent', name, s, m.start() if m else 0)

    for name, s in [('spaces', '   x'), ('tab', '\tx'), ('nbsp2', '  x'), ('emsp', ' x'), ('ideo', '　　　x'),
                    ('mixed', ' \t  　x'), ('all_ws', '   '), ('all_ws_unicode', '  '), ('empty', ''),
                    ('no_indent', 'x'), ('inner_ws', 'ab  c'), ('after_nbsp_space', '  y z'), ('ff_vt', '\x0b\x0cx'),
                    ('fs_gs', '\x1c\x1dx'), ('nel', '\u0085x'), ('zwsp_not_space', '​x'), ('bom_not_space', '﻿x'),
                    ('hash', '  # c'), ('wide', ' ' * 40 + 'x')]:
        indent_case(name, s)

    def utf8_case(name, raw):
        try:
            raw.decode('utf-8')
            ok = True
        except UnicodeDecodeError:
            ok = False
        add('utf8', name, raw.hex(), ok)

    for name, s in [('ascii', 'abc'), ('empty', ''), ('two_byte', 'café'), ('three_byte', '€'), ('four_byte', '\U0001F600'),
                    ('bom', '﻿abc'), ('max', '\U0010FFFF'), ('d7ff', '퟿'), ('e000', ''), ('nul', 'a\x00b'),
                    ('u0080', '\u0080'), ('u07ff', '߿'), ('u0800', 'ࠀ'), ('uffff', '￿'), ('u10000', '\U00010000')]:
        utf8_case(name, s.encode('utf-8'))
    for name, h in [('surrogate_low', 'eda080'), ('surrogate_high', 'edbfbf'), ('overlong_c0', 'c080'), ('overlong_c1', 'c1bf'),
                    ('overlong_e0', 'e08080'), ('overlong_f0', 'f0808080'), ('above_max', 'f4908080'), ('f5', 'f5808080'),
                    ('truncated_2', 'e282'), ('truncated_1', 'c3'), ('truncated_3', 'f09f98'), ('lone_cont', '80'), ('ff', 'ff'),
                    ('fe', 'fe'), ('cont_after_ascii', '6180'), ('bad_second', 'c328'), ('bad_third', 'e28228'),
                    ('bad_fourth', 'f09f9828'), ('trunc_then_ascii', 'e28261'), ('valid_then_bad', '616180')]:
        utf8_case(name, bytes.fromhex(h))

    for name, s in [('plain', 'abc'), ('single_quote', "it's"), ('double_quote', 'say "hi"'), ('both_quotes', '''it's "x"'''),
                    ('backslash', 'a\\b'), ('tab', 'a\tb'), ('newline', 'a\nb'), ('cr', 'a\rb'), ('nul', 'a\x00b'), ('del', 'a\x7fb'),
                    ('esc', 'a\x1bb'), ('empty', ''), ('bell', '\x07'), ('us', '\x1f'), ('space', ' '), ('only_quote', "'"),
                    ('only_dquote', '"'), ('quote_backslash', "'\\"), ('dquote_backslash', '"\\'), ('long', 'x' * 100)]:
        add('repr', name, s, {'text': repr(s), 'exact': True})
    for name, s in [('latin1', 'café'), ('euro', '€'), ('emoji', '\U0001F600'), ('c1_control', 'a\u0085b'),
                    ('nbsp', ' '), ('cjk', '中文')]:
        add('repr', name, s, {'text': repr(s), 'exact': False})

    for name, s in [('upper', 'ABC'), ('mixed', 'AbC_Def-1'), ('lower', 'abc'), ('empty', ''), ('digits', '123'),
                    ('high_upper', 'ÄBC'), ('turkish', 'İstanbul'), ('sharp_s', 'ß'), ('kelvin', 'KX'),
                    ('trailing_nonascii', 'ABCÉ'), ('whole_alphabet', 'ABCDEFGHIJKLMNOPQRSTUVWXYZ')]:
        add('lower', name, s, ''.join(c.lower() if ord(c) < 0x80 else c for c in s))
    return cases


def section_paths():
    import itertools, posixpath
    os.chdir('/')
    cases = []

    def add(op, name, inp, expect):
        cases.append({'id': '%s_%s_%d' % (op, name, len(cases)), 'op': op, 'in': inp, 'expect': expect})

    inputs = ['']
    for n in range(1, 6):
        inputs += [''.join(t) for t in itertools.product('/.a', repeat=n)]
    hand = ['/', '//', '///', '//a', '///a//b', 'a/./b/../c/', '/a/../..', '../..', 'a/..', '/..', '/a/b/', '/a/b//', 'a/b/', '/a//',
            '/.../x', 'a/.../b', '.../..', '//a/../..', '//a//b/./c/..', '/../a', 'a//b/../../..', '//..', '////..//x',
            '/v/sub/../x.cfg', '/v/RatOS/./a.cfg', 'RatOS.cfg', 'printer.cfg', '/v/printer.cfg', '../RatOS/x.cfg',
            '/caf\u00e9/x', 'caf\u00e9/../\u4e2d\u6587/a', '/a b/c d/../e', '/a/b/c/../../d', '/a/b/c/../../../..', 'x/y/z', '/x/y/z/']
    for h in hand:
        if h not in inputs:
            inputs.append(h)
    for i in inputs:
        add('normpath', 'n', i, posixpath.normpath(i))
        add('dirname', 'd', i, posixpath.dirname(i))
        add('split', 's', i, list(posixpath.split(i)))
        add('abspath', 'a', i, posixpath.abspath(i))
    jin = ['', '/', '//', 'a', 'a/', '/a', '/a/', '//a', '.', '..', 'a/b', '/a/b', 'a//', '/v', '/v/', 'x.cfg', '/x.cfg', '../x.cfg',
           'caf\u00e9', 'a/../b']
    for a in jin:
        for b in jin:
            add('join', 'j', [a, b], posixpath.join(a, b))
    return cases

FN_NAMES = ['', 'a', 'b', 'abc', 'a.cfg', 'x.cfg', 'é', 'éa', 'a]', '-', 'a-c', '[', '!', 'ABC', '.hid', '^', '\\']
FN_PATTERNS = ['*', '**', '***', '?', '??', '', 'a', 'abc', '*.cfg', '*.c*', 'a*', '*a', 'a*c', 'a*b*c', '*a*b*', 'a?c', '?*?', '?a',
               'é?', 'é*', '*é', '[abc]', '[!abc]', '[a-c]', '[c-a]', '[!c-a]', '[a-]', '[-a]', '[a-c-e]', '[]a]', '[!]a]',
               '[!]', '[]', '[', 'a[', '[a', '[!', '[^a]', '[a^]', '[[]', '[a&&b]', '[a~~b]', '[a||b]', '[\\]', '[\\a]', '[a\\]',
               '[--z]', '[a--]', '[+--]', '[*]', '[?]', '[*?]', 'a[bc]*', '[ab]*[bc]', '*[!a]', '[!.]*', '[.]*', '.*', '[à-ÿ]',
               '[é]', '[!é]', '[a-c]*.cfg', 'x.cfg*', '*.cfg*', '[b-a]c', '[!b-a]', '[!a-c]b', '[ab-]', '[]-a]', '[!-]', '[a-b-]']


def section_fnmatch():
    import fnmatch, itertools
    cases = []
    for pat in FN_PATTERNS:
        for name in FN_NAMES:
            cases.append({'id': 'fn_%d' % len(cases), 'op': 'one', 'in': [name, pat], 'expect': fnmatch.fnmatchcase(name, pat)})
    names = ['', 'a', 'b', '-', ']', '!', '[', 'ab', 'a-b', '!a', ']a', 'ba']
    for n in range(1, 5):
        for t in itertools.product('[]!-ab', repeat=n):
            pat = ''.join(t)
            cases.append({'id': 'fnx_%d' % len(cases), 'op': 'many', 'in': [names, pat],
                          'expect': [fnmatch.fnmatchcase(x, pat) for x in names]})
    stars = ['a*b*c', '*a*', 'a*a*a', '*ab*', '*a*b', 'a*b*', '**a**b**c**']
    snames = ['abc', 'aabbcc', 'abcabc', 'ab', 'aaa', 'aaaa', 'ba', 'xabx', 'cab', 'acb', 'abcb', 'aXbXc', '']
    for pat in stars:
        cases.append({'id': 'fns_%d' % len(cases), 'op': 'many', 'in': [snames, pat], 'expect': [fnmatch.fnmatchcase(x, pat) for x in snames]})
    return cases


GL_TREE1 = {
    'files': ['a.cfg', 'a-b.cfg', 'a_b.cfg', 'A.cfg', 'é.cfg', 'b.txt', '.hid', '.hid.cfg', 'x.cfg/in.cfg', 'sub/x.cfg', 'sub/y.cfg',
              'sub/.hid', 'sub/deep/x.cfg', 'sub2/y.cfg', 'other/x.cfg/in.cfg', 'd/.hid', 'd/vis', 'sub/deep/z.cfg'],
    'dirs': ['emptydir', 'sub/emptysub'],
}
GL_PATTERNS1 = ['*.cfg', '?', '??', '*', '.*', '[.]*', '.h*', '?hid', '[ab]*', '[!a]*', 'a*', 'a?b*', '*-*', '*.cfg/', '*/', 'x.cfg/', 'sub/',
                'x.cfg', 'nonexist', 'a.cfg', 'A.cfg', '', '*.txt', '[A-Z]*', '[a-b]*.cfg', '**', '**/x.cfg', '*/**', 'sub*', 'su?',
                '*/x.cfg', '*/*/x.cfg', '*/*.cfg', '*/.*', 's*/x.cfg', 'sub/*', 'sub/.*', 'sub*/y.cfg', 'sub/deep/*', 'sub/*/x.cfg',
                '*/deep/x.cfg', '*/deep/', '*/deep/*', 'nodir/*', 'nodir/*/x', 'a.cfg/*', 'a.cfg/x', 'x.cfg/*', 'x.cfg/*.cfg',
                '[xs]*/*.cfg', '?ub/x.cfg', 'sub/../*.cfg', 'sub/../a.cfg', '*/../a.cfg', '*/../*.cfg', 'nodir/../*.cfg',
                'sub/nodir/../*.cfg', '*/', '*/*/', '.*/', 'd/*', 'd/.*', 'd/[.]*', 'd/.h*', 'd/?hid', '[sd]*/*', '*/*', '*/*/*',
                'e*', 'é*', '?.cfg', '[é]*', 'sub/emptysub/*', 'emptydir/*', 'emptydir/', 'emptydir', '*/emptysub/', '.hid*',
                '*[!x].cfg', 'x*/in.cfg', '*/in.cfg', 'o*/x.cfg/*', '*/x.cfg/in.cfg', 'sub/deep/../y.cfg', 'sub/*/../y.cfg', '/']
GL_TREE2 = {'files': ['.a', '.b.cfg', 'c.cfg', '.d/e.cfg', '.d/.f', 'g/.h', 'g/i'], 'dirs': ['.emptyhid']}
GL_PATTERNS2 = ['*', '.*', '.*/*', '.*/.*', '*/*', '*/.*', '[.]*', '.?', '?*', '.d/*', '.d/.*', '*.cfg', '.*.cfg', '*/', '.*/']
GL_TREE3 = {'files': ['a.cfg', 'a-b.cfg', 'a_b.cfg', 'A.cfg', 'a0.cfg', 'a~.cfg', 'a b.cfg', 'aé.cfg', 'a.CFG', 'a-.cfg', 'a..cfg'],
            'dirs': []}
GL_PATTERNS3 = ['a*', '*.cfg', 'a?.cfg', 'a[-._]*', '[aA]*', 'a*.cfg', '?.cfg', 'a?*', '*']
GL_TREE4 = {'files': [], 'dirs': []}
GL_PATTERNS4 = ['*', '.*', '*/', '*/*', 'x', 'x/', '']


def section_glob():
    import glob as pyglob
    sys.path.insert(0, HERE)
    import common
    cases = []
    for tree, pats in ((GL_TREE1, GL_PATTERNS1), (GL_TREE2, GL_PATTERNS2), (GL_TREE3, GL_PATTERNS3), (GL_TREE4, GL_PATTERNS4)):
        files = {}
        for f in tree['files']:
            files['/v/' + f] = ''
        for d in tree['dirs']:
            files['/v/' + d + '/'] = ''
        with common.VRoot(files) as vr:
            for pat in pats:
                vpat = '/v/' + pat
                real = vr.root + vpat[2:]
                got = sorted(pyglob.glob(real))
                got = [vr.to_v(g) for g in got]
                cases.append({'id': 'glob_%d' % len(cases), 'files': {'/v/' + f: '' for f in tree['files']},
                              'dirs': ['/v/' + d for d in tree['dirs']], 'pattern': vpat, 'expect': got})
    return cases


def _pv(v):
    """Tagged JSON of a Python value (see oracle_wrapper.to_json)."""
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
    return {'tuple': [_pv(x) for x in v]}


class _Req:
    pass


REQ = _Req()


def section_wrapper():
    sys.path.insert(0, HERE)
    import oracle_wrapper
    cases = []

    def call(op, option='x', section='a', default=REQ, note=True, **kw):
        c = {'section': section, 'op': op, 'option': option,
             'default': {'required': True} if default is REQ else _pv(default), 'note': note}
        for k in ('minval', 'maxval', 'above', 'below'):
            if k in kw:
                c[k] = None if kw[k] is None else _pv(kw[k])
        for k in ('choices', 'seps', 'count', 'elem', 'value', 'message'):
            if k in kw:
                c[k] = kw[k]
        if 'choices' in kw:
            c['choices'] = [[_pv(a), _pv(b)] for a, b in kw['choices']]
        return c

    def add(name, cfg, calls, autosave='', objects=('a', 'b')):
        case = {'id': '%s_%d' % (name, len(cases)), 'cfg': cfg, 'autosave': autosave, 'objects': list(objects), 'calls': calls}
        case['expect'] = oracle_wrapper.run_case(case)
        cases.append(case)

    def one(name, value, op, **kw):
        add('%s_%s' % (name, ''.join(ch if ch.isalnum() else '_' for ch in value) or 'empty'), '[a]\nx = %s\n' % value,
            [call(op, **kw)])

    for v in ['0', '1', '-1', '+5', '1_0', '1__0', '_1', '1_', '0x10', '1e3', '5.0', '', '12abc', '007', '-0', '1 2', '+', '-', '0b1',
              'nan', '9223372036854775807', '-9223372036854775808', '1.', 'one', '3 ', '- 3']:
        one('getint', v, 'getint')
    for v in ['0', '1', '-1.5', 'nan', 'inf', '-inf', '+inf', 'infinity', '-Infinity', 'NaN', '1e400', '-1e400', '.5', '5.', '1_0.5',
              '1e3', '1E-3', '1e', 'e5', '0x10', '', 'abc', '1.5.5', '--1', '+-1', '1e+16', '1e16', '123456789012345678', '1e-5',
              '0.1', '5e-324', '1.7976931348623157e308', '2.5e-7', '100000000000000000000000.0', '-0.0', '0.30000000000000004',
              '1e22', '1e21', '123456789.123456789', '1__0', '2,5']:
        one('getfloat', v, 'getfloat')
    for v in ['1', '0', 'yes', 'no', 'true', 'false', 'on', 'off', 'YES', 'True', 'FALSE', 'On', 'OFF', 'maybe', '', '2', 'y', 't',
              'enabled', 'TrUe', 'nO']:
        one('getboolean', v, 'getboolean')
    for v in ['hello', '', 'a b  c', '1, 2', 'X=Y', 'café']:
        one('get', v, 'get')

    # defaults of every type, with and without note
    dflts = [('int0', 0), ('float0', 0.0), ('none', None), ('str', 'dflt'), ('bool', True), ('int7', 7), ('float25', 2.5),
             ('tuple', (1, 'a')), ('tuple1', (1,)), ('emptytuple', ()), ('negint', -3), ('nan', float('nan')), ('inf', float('inf'))]
    for nm, d in dflts:
        for op in ('get', 'getint', 'getfloat', 'getboolean'):
            add('default_%s_%s' % (op, nm), '[a]\ny = 1\n', [call(op, default=d)])
        add('default_nonote_%s' % nm, '[a]\ny = 1\n', [call('getfloat', default=d, note=False)])
        add('default_present_%s' % nm, '[a]\nx = 4\n', [call('getfloat', default=d)])
    add('getfloat default int 0', '[a]\ny = 1\n', [call('getfloat', default=0)])
    add('default_missing_section', '[a]\ny = 1\n', [call('getfloat', section='nosuch', default=1.5), call('get', section='nosuch')])
    add('required_missing_option', '[a]\ny = 1\n', [call('get'), call('getint'), call('getfloat'), call('getboolean')])
    add('required_missing_option_names_as_written', '[a]\ny = 1\n', [call('get', option='XyZ')])
    add('option_case_insensitive', '[a]\nXyZ = 1\n', [call('getint', option='xyz'), call('getint', option='XYZ'), call('get', option='xYz')])
    add('section_name_case_kept', '[Mixed Case]\nx = 1\n', [call('getint', section='Mixed Case'), call('getint', section='mixed case')])
    add('default_section_visible', '[DEFAULT]\nd = 5\n[a]\nx = 1\n', [call('getint', option='d'), call('get', option='d', section='nosuch')])
    add('default_section_overridden', '[DEFAULT]\nx = 5\n[a]\nx = 1\n[b]\ny = 2\n',
        [call('getint', section='a'), call('getint', section='b')])
    add('note_false_not_recorded', '[a]\nx = 1\n', [call('getint', note=False), call('get', option='y', default='q', note=False)])
    add('tracker_reassign_keeps_first_position', '[a]\nx = 1\ny = 2\n[b]\nx = 3\n',
        [call('getint'), call('getint', option='y'), call('getint', section='b'), call('get'), call('getint', option='y', note=False)])
    add('tracker_keys_lowercased', '[Mixed]\nX = 1\n', [call('getint', section='Mixed', option='X')])

    # bounds
    for v, mn, mx in [(5, 5, None), (5, 6, None), (5, 4, None), (5, None, 5), (5, None, 4), (5, None, 6), (5, 5.0, None), (5, 5.5, None),
                      (5, None, 5.0), (5, None, 4.5), (5, 0, None), (5, 0.0, None), (-5, 0, None), (5, 5, 5), (5, 6, 4)]:
        add('getint_bounds_%s_%s_%s' % (v, mn, mx), '[a]\nx = %d\n' % v, [call('getint', minval=mn, maxval=mx)])
    fl = ['2.5', '0', '0.0', '-1', '1', 'nan', 'inf', '-inf', '1e400']
    bounds = [('minval', 0), ('minval', 0.0), ('minval', 2.5), ('minval', 2), ('maxval', 2.5), ('maxval', 3), ('maxval', 1), ('maxval', 0.0),
              ('above', 2.5), ('above', 0), ('above', 0.0), ('above', 2), ('below', 2.5), ('below', 3), ('below', 0), ('below', 1.0)]
    for v in fl:
        for k, b in bounds:
            add('getfloat_%s_%s_%s' % (v, k, b), '[a]\nx = %s\n' % v, [call('getfloat', **{k: b})])
    add('getfloat_all_four_bounds_nan', '[a]\nx = nan\n', [call('getfloat', minval=0, maxval=1, above=0, below=1)])
    add('getfloat_all_four_bounds_pass', '[a]\nx = 0.5\n', [call('getfloat', minval=0.0, maxval=1.0, above=0.0, below=1.0)])
    add('getfloat_bound_order_min_before_max', '[a]\nx = 5\n', [call('getfloat', minval=6, maxval=4, above=9, below=0)])
    add('getfloat_bound_order_max_before_above', '[a]\nx = 5\n', [call('getfloat', maxval=4, above=9, below=0)])
    add('getfloat_bound_order_above_before_below', '[a]\nx = 5\n', [call('getfloat', above=9, below=0)])
    add('getfloat_big_int_bound', '[a]\nx = 9223372036854775807\n', [call('getfloat', maxval=9223372036854775807),
                                                                   call('getfloat', above=9223372036854775807)])
    add('getint_big_vs_float_bound', '[a]\nx = 9223372036854775807\n', [call('getint', maxval=9.223372036854775807e18),
                                                                       call('getint', minval=9.223372036854775807e18)])
    add('getint_neg_zero_float_bound', '[a]\nx = -1\n', [call('getint', minval=-0.0), call('getint', maxval=-0.0)])

    # choices
    ch_str = [('a', 'A'), ('b', 'B')]
    ch_int = [(1, 'one'), (2, 'two')]
    for v in ['a', 'b', 'c', '', 'A']:
        add('getchoice_str_%s' % (v or 'empty'), '[a]\nx = %s\n' % v, [call('getchoice', choices=ch_str)])
    for v in ['1', '2', '3', '1.0', 'x', '']:
        add('getchoice_int_%s' % (v or 'empty'), '[a]\nx = %s\n' % v, [call('getchoice', choices=ch_int)])
    add('getchoice_default_valid', '[a]\ny = 1\n', [call('getchoice', choices=ch_str, default='b')])
    add('getchoice_default_invalid', '[a]\ny = 1\n', [call('getchoice', choices=ch_str, default='zzz')])
    add('getchoice_int_default_valid', '[a]\ny = 1\n', [call('getchoice', choices=ch_int, default=2)])
    add('getchoice_int_default_invalid', '[a]\ny = 1\n', [call('getchoice', choices=ch_int, default=9)])
    add('getchoice_int_default_float_equal', '[a]\ny = 1\n', [call('getchoice', choices=ch_int, default=2.0)])
    add('getchoice_int_default_bool_equal', '[a]\ny = 1\n', [call('getchoice', choices=ch_int, default=True)])
    add('getchoice_str_default_int', '[a]\ny = 1\n', [call('getchoice', choices=ch_str, default=1)])
    add('getchoice_none_key_default_none', '[a]\ny = 1\n', [call('getchoice', choices=[(None, 'm'), ('firmware_restart', 'f')], default=None)])
    add('getchoice_none_key_value_given', '[a]\nx = firmware_restart\n',
        [call('getchoice', choices=[(None, 'm'), ('firmware_restart', 'f')], default=None)])
    add('getchoice_none_key_bad_value', '[a]\nx = other\n', [call('getchoice', choices=[(None, 'm'), ('firmware_restart', 'f')], default=None)])
    add('getchoice_empty_choices', '[a]\nx = a\n', [call('getchoice', choices=[])])
    add('getchoice_required_missing', '[a]\ny = 1\n', [call('getchoice', choices=ch_str)])
    add('getchoice_records_inner_value', '[a]\nx = 2\n', [call('getchoice', choices=ch_int)])
    add('getchoice_bad_records_inner_value', '[a]\nx = 7\n', [call('getchoice', choices=ch_int)])
    add('getchoice_nan_default_not_a_key', '[a]\ny = 1\n', [call('getchoice', choices=ch_int, default=float('nan'))])
    add('getchoice_value_none_mapped', '[a]\nx = a\n', [call('getchoice', choices=[('a', None)])])

    # lists
    for v in ['1,2,3', '', '   ', ' 1 , 2 ', '1,,2', ',', '1,', ',1', 'a, b ,c', 'x']:
        for elem in ('str', 'int', 'float'):
            add('getlists_one_sep_%s_%s' % (elem, ''.join(ch if ch.isalnum() else '_' for ch in v) or 'empty'), '[a]\nx = %s\n' % v,
                [call('getlists', seps=[','], elem=elem, default=REQ)])
    for cnt in (0, 1, 2, 3):
        for v in ['1,2', '1,2,3', '', '1']:
            add('getlists_count_%d_%s' % (cnt, v or 'empty'), '[a]\nx = %s\n' % v, [call('getlists', seps=[','], count=cnt, elem='int')])
    add('getlists_bad_elem_before_count_error', '[a]\nx = 1, zz, 3, 4\n', [call('getlists', seps=[','], count=2, elem='int')])
    add('getlists_bad_float_elem', '[a]\nx = 1.5, 2.x\n', [call('getlists', seps=[','], elem='float')])
    add('getlists_count_error_records_nothing', '[a]\nx = a, b, c\n', [call('getlists', seps=[','], count=2)])
    add('getlists_other_separator', '[a]\nx = 1;2;3\n', [call('getlists', seps=[';'], elem='int')])
    add('getlists_multichar_separator', '[a]\nx = 1::2::3\n', [call('getlists', seps=['::'], elem='int')])
    add('getlists_empty_separator', '[a]\nx = 1,2\n', [call('getlists', seps=[''], elem='int')])
    add('getlists_empty_separator_empty_value', '[a]\nx =\n', [call('getlists', seps=[''], elem='int')])
    add('getlists_no_separators', '[a]\nx = 1,2\n', [call('getlists', seps=[], elem='int')])
    add('getlists_two_separators_split_comma_first', '[a]\nx = a=1, b=2\n', [call('getlists', seps=['=', ','], count=2)])
    add('getlists_two_separators_ints', '[a]\nx = 1=2, 3=4, 5=6\n', [call('getlists', seps=['=', ','], elem='int')])
    add('getlists_two_separators_count_bad', '[a]\nx = 1=2, 3=4=5\n', [call('getlists', seps=['=', ','], count=2, elem='int')])
    add('getlists_two_separators_empty_parts_dropped', '[a]\nx = 1=2,, ,3=4,\n', [call('getlists', seps=['=', ','], elem='int')])
    add('getlists_two_separators_empty_value', '[a]\nx =\n', [call('getlists', seps=['=', ','])])
    add('getlists_two_separators_single_part', '[a]\nx = 1=2\n', [call('getlists', seps=['=', ','], elem='int')])
    add('getlists_three_separators', '[a]\nx = 1:2=3, 4:5=6; 7:8=9\n', [call('getlists', seps=[':', '=', ','], elem='str')])
    add('getlists_default_not_parsed', '[a]\ny = 1\n', [call('getlists', seps=[','], default=(1, 2), elem='int', count=5)])
    add('getlists_default_none', '[a]\ny = 1\n', [call('getlists', seps=[','], default=None)])
    add('getlists_default_str', '[a]\ny = 1\n', [call('getlists', seps=[','], default='q')])
    add('getlists_required_missing', '[a]\ny = 1\n', [call('getlists', seps=[','])])
    add('getlists_tab_and_unicode_space_strip', '[a]\nx = 1, 2\n', [call('getlists', seps=[','])])
    add('getlists_repr_of_str_with_quote', "[a]\nx = it's, \"q\"\n", [call('getlists', seps=[','])])

    # sections and options
    add('has_section', '[a]\nx = 1\n[DEFAULT]\nd = 1\n[b c]\n', [call('has_section', option='a'), call('has_section', option='nosuch'),
        call('has_section', option='DEFAULT'), call('has_section', option='b c'), call('has_section', option='A')])
    add('prefix_options_include_defaults', '[DEFAULT]\ndx = 1\nay = 2\n[a]\nax = 1\nby = 2\nay = 3\n',
        [call('prefix_options', option=''), call('prefix_options', option='a'), call('prefix_options', option='d'),
         call('prefix_options', option='zz')])
    add('prefix_options_missing_section', '[a]\nx = 1\n', [call('prefix_options', section='nosuch', option='')])
    add('prefix_options_prefix_case_sensitive', '[a]\nAbc = 1\nabd = 2\n', [call('prefix_options', option='A'), call('prefix_options', option='ab')])
    add('prefix_sections', '[stepper_x]\n[stepper_y]\n[extruder]\n[extruder1]\n', [call('prefix_sections', option='stepper'),
        call('prefix_sections', option=''), call('prefix_sections', option='extruder'), call('prefix_sections', option='Stepper')])
    add('prefix_sections_exclude_default', '[DEFAULT]\nx = 1\n[a]\n', [call('prefix_sections', option='')])
    add('prefix_options_empty_section_no_options', '[a]\n', [call('prefix_options', option='')])

    # check_unused
    add('check_all_used', '[a]\nx = 1\n[b]\ny = 2\n', [call('getint'), call('getint', section='b', option='y')])
    add('check_unused_option', '[a]\nx = 1\nz = 5\n', [call('getint')])
    add('check_unused_option_only_first_reported', '[a]\nz = 5\ny = 6\n[b]\nq = 1\n', [])
    add('check_unknown_section', '[a]\nx = 1\n[zz]\nq = 1\n', [call('getint')], objects=['a'])
    add('check_unknown_section_name_lowercased', '[a]\nx = 1\n[ZzTop]\nq = 1\n', [call('getint')], objects=['a'])
    add('check_unknown_option_name_lowercased', '[a]\nx = 1\nQrS = 5\n', [call('getint')])
    add('check_section_known_by_object_only', '[a]\n[b]\n', [], objects=['a', 'b'])
    add('check_section_known_by_object_but_option_unused', '[a]\nq = 1\n', [], objects=['a'])
    add('check_section_known_by_tracker_only', '[a]\nx = 1\n', [call('getint')], objects=[])
    add('check_section_known_by_default_only', '[a]\n', [call('get', section='a', option='x', default='d')], objects=[])
    add('check_default_with_none_is_not_recorded', '[a]\n', [call('get', section='a', option='x', default=None)], objects=[])
    add('check_nonote_default_is_not_recorded', '[a]\n', [call('get', section='a', option='x', default='d', note=False)], objects=[])
    add('check_object_registered_with_capital', '[Foo]\nx = 1\n', [], objects=['Foo'])
    add('check_object_registered_with_capital_other_case', '[foo]\nx = 1\n', [call('getint', section='foo')], objects=['Foo'])
    add('check_object_registered_lowercase_for_capital_section', '[Foo]\nx = 1\n', [call('getint', section='Foo')], objects=['foo'])
    add('check_two_errors_first_only', '[a]\nx = 1\nz = 5\n[zz]\nq = 1\n', [call('getint')], objects=['a'])
    add('check_two_errors_option_error_first', '[a]\nz = 5\n[zz]\nq = 1\n', [], objects=['a'])
    add('check_default_option_checked_in_every_section', '[DEFAULT]\ndd = 1\n[a]\nx = 1\n', [call('getint')], objects=['a'])
    add('check_default_option_used_in_one_section_is_not_enough', '[DEFAULT]\ndd = 1\n[a]\nx = 1\n[b]\ny = 2\n',
        [call('getint'), call('getint', option='dd'), call('getint', section='b', option='y')], objects=['a', 'b'])
    add('check_default_option_used_in_each_section', '[DEFAULT]\ndd = 1\n[a]\nx = 1\n[b]\ny = 2\n',
        [call('getint'), call('getint', option='dd'), call('getint', section='b', option='y'), call('getint', section='b', option='dd')],
        objects=['a', 'b'])
    add('check_option_only_in_autosave', '[a]\nx = 1\n', [call('getint')], autosave='[a]\nk = 5\n', objects=['a'])
    add('check_autosave_option_overriding_nothing', '[a]\nx = 1\n', [call('getint'), call('getint', option='k')], autosave='[a]\nk = 5\n',
        objects=['a'])
    add('check_autosave_section_only_in_autosave', '[a]\nx = 1\n', [call('getint')], autosave='[c]\nk = 5\n', objects=['a'])
    add('check_autosave_section_name_lowercased', '[a]\nx = 1\n', [call('getint')], autosave='[Cc]\nk = 5\n', objects=['a'])
    add('check_autosave_default_key_exempt_only_for_named_sections', '[a]\nx = 1\nk = 2\n[b]\nk = 2\nz = 3\n',
        [call('getint'), call('getint', option='k', section='a'), call('getint', section='b', option='k'), call('getint', section='b', option='z')],
        autosave='[DEFAULT]\nz = 1\n[a]\nk = 5\n', objects=['a', 'b'])
    add('autosave_default_key_exempt_only_for_named_sections', '[a]\n[b]\n', [],
        autosave='[DEFAULT]\nx = 1\n[a]\nk = 5\n', objects=['a', 'b'])
    add('autosave_default_key_exempt_only_for_named_sections_b_used', '[a]\n[b]\n', [call('getint', section='b', option='x')],
        autosave='[DEFAULT]\nx = 1\n[a]\nk = 5\n', objects=['a', 'b'])
    add('autosave_default_key_exempt_when_block_names_a_section', '[a]\nx = 1\ny = 2\n',
        [call('getint')], autosave='[DEFAULT]\ny = 1\n[a]\nk = 5\n', objects=['a'])
    add('autosave_default_key_exempt_for_none_without_a_section', '[a]\nx = 1\ny = 2\n',
        [call('getint')], autosave='[DEFAULT]\ny = 1\n', objects=['a'])
    add('check_autosave_value_merged_into_config', '[a]\nx = 1\n', [call('getint', option='k')], autosave='[a]\nk = 5\n', objects=['a'])
    add('check_settings_grouped_by_section', '[a]\nx = 1\ny = 1\n[b]\nz = 1\n',
        [call('getint'), call('getint', section='b', option='z'), call('getint', option='y')])
    add('check_settings_hold_defaults', '[a]\nx = 1\n', [call('getint'), call('getfloat', option='d', default=0)], objects=['a'])
    add('check_settings_none_for_error', '[a]\nx = 1\nz = 1\n', [call('getint')], objects=['a'])
    add('check_empty_config', '', [], objects=[])
    add('check_empty_config_with_calls', '', [call('get', default='d')], objects=[])
    add('check_getsection_other_section_recorded', '[a]\nx = 1\n[b]\ny = 1\n', [call('getint', section='b', option='y'), call('getint')])

    # deprecations
    dep = lambda opt, value=None, section='a': call('deprecate', option=opt, section=section, value=value)
    add('deprecate_option_present', '[a]\nx = 1\n', [dep('x')])
    add('deprecate_option_absent', '[a]\nx = 1\n', [dep('y')])
    add('deprecate_missing_section', '[a]\nx = 1\n', [dep('x', section='nosuch')])
    add('deprecate_value', '[a]\nx = 1\n', [dep('x', 'v')])
    add('deprecate_same_twice_no_change', '[a]\nx = 1\n', [dep('x'), dep('x')])
    add('deprecate_two_options_order', '[a]\nx = 1\ny = 2\n', [dep('y'), dep('x')])
    add('deprecate_value_and_option_are_different_keys', '[a]\nx = 1\n', [dep('x'), dep('x', 'v'), dep('x')])
    add('deprecate_changed_message_replaces_in_place', '[a]\nx = 1\ny = 2\n[b]\nx = 1\n',
        [dep('x'), dep('y'), dep('x', 'v'), dep('x', 'w'), dep('x', section='b'), dep('x', 'v', section='a'), dep('x', section='b')])
    add('deprecate_option_from_default_section', '[DEFAULT]\nd = 1\n[a]\nx = 1\n', [dep('d')])
    add('deprecate_empty_value_string', '[a]\nx = 1\n', [dep('x', '')])
    add('deprecate_with_runtime_warnings_first', '[a]\nx = 1\n', [dep('x'), call('runtime_warning', message='rt one'), dep('x', 'v'),
                                                                 call('runtime_warning', message='rt two')])
    add('deprecate_does_not_touch_tracker', '[a]\nx = 1\n', [dep('x'), call('getint')])
    return cases


def section_pins():
    sys.path.insert(0, HERE)
    import oracle_pins
    cases = []

    def add(name, chips, ops):
        case = {'id': '%s_%d' % (name, len(cases)), 'chips': list(chips), 'ops': ops}
        case['expect'] = oracle_pins.run_pins_case(case)
        cases.append(case)

    def al(alias, pin, chip='mcu'):
        return {'op': 'alias', 'chip': chip, 'alias': alias, 'pin': pin}

    def rs(pin, name, chip='mcu'):
        return {'op': 'reserve', 'chip': chip, 'pin': pin, 'name': name}

    def cl(name, chip='mcu'):
        return {'op': 'claim', 'chip': chip, 'name': name}

    def uc(cmd, chip='mcu'):
        return {'op': 'update_command', 'chip': chip, 'cmd': cmd}

    def parse(desc, inv=False, pull=False):
        return {'op': 'parse', 'desc': desc, 'invert': inv, 'pullup': pull}

    def look(desc, inv=False, pull=False, share=None):
        return {'op': 'lookup', 'desc': desc, 'invert': inv, 'pullup': pull, 'share': share}

    # alias chains and back-propagation
    add('alias_simple', ['mcu'], [al('a', 'PA1')])
    add('alias_chain_forward', ['mcu'], [al('b', 'PA1'), al('a', 'b')])
    add('alias_chain_back_propagation', ['mcu'], [al('a', 'b'), al('b', 'PA1')])
    add('alias_chain_back_propagation_c', ['mcu'], [al('c', 'a'), al('a', 'PA1')])
    add('alias_chain_of_four_backwards', ['mcu'], [al('a', 'b'), al('b', 'c'), al('c', 'd'), al('d', 'PA1')])
    add('alias_chain_of_four_forwards', ['mcu'], [al('d', 'PA1'), al('c', 'd'), al('b', 'c'), al('a', 'b')])
    add('alias_two_aliases_one_target_then_target_resolved', ['mcu'], [al('a', 'x'), al('b', 'x'), al('x', 'PA1')])
    add('alias_same_twice', ['mcu'], [al('a', 'PA1'), al('a', 'PA1')])
    add('alias_conflict', ['mcu'], [al('a', 'PA1'), al('a', 'PA2')])
    add('alias_conflict_through_chain', ['mcu'], [al('a', 'b'), al('b', 'PA1'), al('a', 'PA2')])
    add('alias_same_through_chain_not_a_conflict', ['mcu'], [al('a', 'b'), al('b', 'PA1'), al('a', 'PA1')])
    add('alias_to_self', ['mcu'], [al('a', 'a')])
    add('alias_to_self_after_other', ['mcu'], [al('a', 'PA1'), al('b', 'a'), al('a', 'a')])
    add('alias_cycle_two', ['mcu'], [al('a', 'b'), al('b', 'a')])
    add('alias_null_is_ordinary', ['mcu'], [al('x', 'null'), cl('x')])
    add('alias_null_then_pin_null', ['mcu'], [al('x', 'null'), cl('null')])
    add('alias_empty_target', ['mcu'], [al('x', '')])
    add('alias_empty_name', ['mcu'], [al('', 'PA1')])
    add('alias_unknown_chip', ['mcu'], [al('a', 'PA1', chip='rpi')])
    add('alias_two_chips_independent', ['mcu', 'rpi'], [al('a', 'PA1'), al('a', 'PB2', chip='rpi')])
    add('alias_reused_name_as_pin_of_other_chip', ['mcu', 'rpi'], [al('a', 'PA1', chip='rpi'), al('b', 'a')])
    for tag, pin in [('caret', '^PA1'), ('tilde', '~PA1'), ('bang', '!PA1'), ('colon', 'mcu:PA1'), ('colon_only', ':'),
                     ('inner_space', 'PA 1'), ('lead_space', ' PA1'), ('trail_space', 'PA1 '), ('tab', 'PA1\t'), ('newline', 'PA1\n'),
                     ('nbsp', 'PA 1'), ('ideographic_space', '　PA1'), ('fs', 'PA\x1c1'), ('caret_inside', 'P^A1'),
                     ('bang_end', 'PA1!'), ('only_space', ' ')]:
        add('alias_invalid_target_' + tag, ['mcu'], [al('a', pin)])
    for tag, pin in [('zwsp_is_not_space', 'PA​1'), ('nonascii', 'PÄ'), ('dash', 'PA-1'), ('dot', 'PA.1'), ('angle', '<PA1>'),
                     ('equals', 'a=b'), ('comma', 'a,b'), ('percent', 'PA%1')]:
        add('alias_valid_target_' + tag, ['mcu'], [al('a', pin)])
    add('alias_invalid_after_valid_changes_nothing', ['mcu'], [al('a', 'PA1'), al('b', '!PA2'), al('c', 'a')])
    add('alias_conflict_text_prints_old_and_new', ['mcu'], [al('x', 'PA1'), al('x', '!PA2')])
    add('alias_target_is_existing_alias_name_resolves', ['mcu'], [al('a', 'PA1'), al('b', 'a'), al('c', 'b')])

    # reserve
    add('reserve_simple', ['mcu'], [rs('PA1', '<spi>')])
    add('reserve_same_twice', ['mcu'], [rs('PA1', '<spi>'), rs('PA1', '<spi>')])
    add('reserve_conflict', ['mcu'], [rs('PA1', '<spi>'), rs('PA1', '<i2c>')])
    add('reserve_two_pins_one_name', ['mcu'], [rs('PA1', '<spi>'), rs('PA2', '<spi>')])
    add('reserve_then_claim', ['mcu'], [rs('PA1', '<spi>'), cl('PA1')])
    add('reserve_then_claim_alias', ['mcu'], [rs('PA1', '<spi>'), al('a', 'PA1'), cl('a')])
    add('reserve_alias_name_not_pin_id', ['mcu'], [al('a', 'PA1'), rs('a', '<x>'), cl('a')])
    add('reserve_alias_name_not_pin_id_claim_pin', ['mcu'], [al('a', 'PA1'), rs('a', '<x>'), cl('PA1')])
    add('reserve_unknown_chip', ['mcu'], [rs('PA1', '<x>', chip='rpi')])
    add('reserve_empty', ['mcu'], [rs('', ''), rs('', 'x')])
    add('reserve_nonascii', ['mcu'], [rs('PÄ', '<é>'), rs('PÄ', '<e>')])

    # claim (pin_fixup)
    add('claim_plain', ['mcu'], [cl('PA1')])
    add('claim_alias', ['mcu'], [al('a', 'PA1'), cl('a')])
    add('claim_same_name_twice', ['mcu'], [al('a', 'PA1'), cl('a'), cl('a')])
    add('claim_alias_then_pin', ['mcu'], [al('a', 'PA1'), cl('a'), cl('PA1')])
    add('claim_pin_then_alias', ['mcu'], [al('a', 'PA1'), cl('PA1'), cl('a')])
    add('claim_two_aliases_of_one_pin', ['mcu'], [al('a', 'PA1'), al('b', 'PA1'), cl('a'), cl('b')])
    add('claim_alias_defined_after_claim', ['mcu'], [cl('a'), al('a', 'PA1'), cl('a')])
    add('claim_pin_then_alias_defined_later', ['mcu'], [cl('PA1'), al('a', 'PA1'), cl('a')])
    add('claim_unknown_chip', ['mcu'], [cl('PA1', chip='rpi')])
    add('claim_empty_name', ['mcu'], [cl('')])
    add('claim_after_reserve_keeps_active_pin', ['mcu'], [cl('PA1'), rs('PA1', '<x>'), cl('PA1')])
    add('claim_chain_resolved', ['mcu'], [al('a', 'b'), al('b', 'PA1'), cl('a')])

    # update_command
    for tag, cmd in [('no_pin', 'finalize_config crc=0'), ('one', 'set_pin pin=PA1'), ('two', 'config_stepper oid=1 step_pin=PA1 dir_pin=PA2'),
                     ('inverted_modifier', 'config oid=1 step_pin=PA1 dir_pin=!PA2'), ('leading_pin_no_match', 'pin=PA1'),
                     ('underscore_prefix', '_pin=PA1'), ('space_prefix', ' pin=PA1'), ('empty_name', 'x_pin= dir_pin=PA2'),
                     ('end_of_string', 'x pin='), ('adjacent', 'a_pin=PA1_pin=PA2'), ('name_has_equals', 'a_pin=x=y z'),
                     ('tab_in_name', 'a_pin=PA1\tb'), ('newline_in_name', 'a_pin=PA1\nb'), ('pin_inside_word', 'xpin=PA1'),
                     ('dash_prefix', 'a-pin=PA1'), ('uppercase_no_match', 'a_PIN=PA1'), ('nonascii', 'a_pin=PÄ b_pin=PA1'),
                     ('triple', 'a_pin=PA1 b_pin=PA2 c_pin=PA3'), ('repeat_same', 'a_pin=PA1 b_pin=PA1')]:
        add('update_command_' + tag, ['mcu'], [uc(cmd)])
    for tag, ops in [
        ('alias_applied', [al('a', 'PA1'), uc('step_pin=a dir_pin=!b'), uc('x_pin=a')]),
        ('alias_applied_both', [al('a', 'PA1'), al('b', 'PA2'), uc('config step_pin=a dir_pin=b')]),
        ('alias_and_pin_conflict', [al('a', 'PA1'), uc('x_pin=a y_pin=PA1')]),
        ('pin_and_alias_conflict', [al('a', 'PA1'), uc('x_pin=PA1 y_pin=a')]),
        ('conflict_across_commands', [al('a', 'PA1'), uc('x_pin=a'), uc('y_pin=PA1')]),
        ('same_alias_across_commands', [al('a', 'PA1'), uc('x_pin=a'), uc('y_pin=a')]),
        ('reserved', [rs('PA1', '<spi>'), uc('x_pin=PA1')]),
        ('reserved_via_alias', [rs('PA1', '<spi>'), al('a', 'PA1'), uc('x_pin=a')]),
        ('reserved_after_partial_success', [rs('PA2', '<spi>'), uc('x_pin=PA1 y_pin=PA2'), uc('z_pin=PA1')]),
        ('partial_state_kept_after_error', [al('a', 'PA1'), uc('x_pin=PA3 y_pin=a z_pin=PA1'), uc('w_pin=PA3')]),
        ('modifier_is_part_of_the_name', [al('a', 'PA1'), uc('dir_pin=!a')]),
        ('alias_chain', [al('a', 'b'), al('b', 'PA1'), uc('x_pin=a')]),
        ('unknown_chip', [uc('x_pin=a', chip='rpi')]),
        ('alias_with_colon_text', [uc('x_pin=mcu:PA1')]),
        ('resolver_second_chip_independent', [al('a', 'PA1'), uc('x_pin=a', chip='rpi')]),
    ]:
        chips = ['mcu', 'rpi']
        add('update_command_' + tag, chips, ops)

    # parse_pin: every description with every modifier flag combination
    descs = ['PA1', '^PA1', '~PA1', '!PA1', '^!PA1', '!^PA1', '~!PA1', '!~PA1', '^ PA1', '! PA1', '^ ! PA1', ' PA1 ', 'mcu:PA1',
             'mcu : PA1', '!mcu:PA1', '^mcu:PA1', 'mcu:!PA1', 'mcu:^PA1', 'rpi:PA1', 'x:PA1', 'mcu:', 'mcu:PA1:PA2', ':PA1', '', ' ',
             'PA 1', 'mcu:PA 1', 'PA1!', 'P!A1', '\tPA1', 'PA1\n', ' PA1', 'mcu　:PA1', '^ !PA1', ' ^ mcu : PA1 ', '!!PA1',
             '^^PA1', '^~PA1', '!^mcu:PA1', 'rpi:!^PA1']
    for d in descs:
        for inv in (False, True):
            for pull in (False, True):
                add('parse_%s_i%d_p%d' % (''.join(c if c.isalnum() else '_' for c in d)[:14], inv, pull), ['mcu', 'rpi'], [parse(d, inv, pull)])

    # lookup and sharing
    add('lookup_twice_no_share', ['mcu'], [look('PA1'), look('PA1')])
    add('lookup_twice_equal_share', ['mcu'], [look('PA1', share='x'), look('PA1', share='x')])
    add('lookup_twice_different_share', ['mcu'], [look('PA1', share='x'), look('PA1', share='y')])
    add('lookup_share_then_none', ['mcu'], [look('PA1', share='x'), look('PA1')])
    add('lookup_none_then_share', ['mcu'], [look('PA1'), look('PA1', share='x')])
    add('lookup_share_polarity_mismatch', ['mcu'], [look('PA1', True, False, 'x'), look('PA1', False, False, 'x')])
    add('lookup_share_pullup_mismatch', ['mcu'], [look('PA1', False, True, 'x'), look('^PA1', False, True, 'x')])
    add('lookup_share_pullup_sign_mismatch', ['mcu'], [look('^PA1', False, True, 'x'), look('~PA1', False, True, 'x')])
    add('lookup_share_polarity_equal', ['mcu'], [look('!PA1', True, False, 'x'), look('!PA1', True, False, 'x')])
    add('lookup_shared_returns_first_params', ['mcu'], [look('^!PA1', True, True, 'x'), look('^!PA1', True, True, 'x')])
    add('lookup_key_chip_prefix_same', ['mcu'], [look('PA1'), look('mcu:PA1')])
    add('lookup_key_spaces_same', ['mcu'], [look('PA1'), look('mcu : PA1')])
    add('lookup_key_modifiers_ignored_for_key', ['mcu'], [look('PA1', True, True), look('!^PA1', True, True)])
    add('lookup_alias_not_resolved_in_key', ['mcu'], [al('a', 'PA1'), look('a'), look('PA1')])
    add('lookup_other_chip_other_key', ['mcu', 'rpi'], [look('PA1'), look('rpi:PA1')])
    add('lookup_other_chip_same_pin_twice', ['mcu', 'rpi'], [look('rpi:PA1'), look('rpi:PA1')])
    add('lookup_unknown_chip', ['mcu'], [look('rpi:PA1')])
    add('lookup_invalid_does_not_register', ['mcu'], [look('PA 1'), look('PA 1')])
    add('lookup_error_leaves_key_free', ['mcu'], [look('PA1', share='x'), look('PA1'), look('PA1', share='x')])
    add('allow_multi_bypasses', ['mcu'], [{'op': 'allow_multi', 'desc': 'PA1'}, look('PA1'), look('PA1'), look('PA1', share='x')])
    add('allow_multi_before_first_lookup', ['mcu'], [{'op': 'allow_multi', 'desc': 'PA1'}, look('PA1', True, False, 'x'), look('PA1', False, False, 'y')])
    add('allow_multi_returns_first_params', ['mcu'], [look('!PA1', True, False, 'x'), {'op': 'allow_multi', 'desc': 'PA1'}, look('PA1', False, False, 'y')])
    add('allow_multi_with_chip_prefix', ['mcu', 'rpi'], [{'op': 'allow_multi', 'desc': 'rpi:PA1'}, look('rpi:PA1'), look('rpi:PA1')])
    add('allow_multi_other_chip_not_covered', ['mcu', 'rpi'], [{'op': 'allow_multi', 'desc': 'rpi:PA1'}, look('PA1'), look('PA1')])
    add('allow_multi_modifier_is_invalid', ['mcu'], [{'op': 'allow_multi', 'desc': '!PA1'}])
    add('allow_multi_unknown_chip', ['mcu'], [{'op': 'allow_multi', 'desc': 'x:PA1'}])
    add('allow_multi_spaces_in_desc', ['mcu'], [{'op': 'allow_multi', 'desc': ' mcu : PA1 '}, look('PA1'), look('PA1')])
    add('reset_frees_the_key', ['mcu'], [look('PA1'), {'op': 'reset', 'chip': 'mcu', 'pin': 'PA1'}, look('PA1')])
    add('reset_unknown_key', ['mcu'], [{'op': 'reset', 'chip': 'mcu', 'pin': 'PA1'}])
    add('reset_twice', ['mcu'], [look('PA1'), {'op': 'reset', 'chip': 'mcu', 'pin': 'PA1'}, {'op': 'reset', 'chip': 'mcu', 'pin': 'PA1'}])

    # setup_pin: the modifier flags by pin type
    for t in ['endstop', 'digital_out', 'pwm', 'adc', 'digital_in', 'stepper', '', 'ENDSTOP']:
        for d in ['PA1', '!PA1', '^PA1', '^!PA1', '!^PA1', '~PA1', 'rpi:!PA1']:
            add('setup_%s_%s' % (t or 'empty', ''.join(c if c.isalnum() else '_' for c in d)), ['mcu', 'rpi'], [{'op': 'setup', 'type': t, 'desc': d}])
    add('setup_same_pin_twice', ['mcu'], [{'op': 'setup', 'type': 'endstop', 'desc': 'PA1'}, {'op': 'setup', 'type': 'endstop', 'desc': 'PA1'}])
    add('setup_then_lookup_with_share', ['mcu'], [{'op': 'setup', 'type': 'pwm', 'desc': 'PA1'}, look('PA1', share='x')])
    add('setup_after_allow_multi', ['mcu'], [{'op': 'allow_multi', 'desc': 'PA1'}, {'op': 'setup', 'type': 'pwm', 'desc': 'PA1'}, {'op': 'setup', 'type': 'pwm', 'desc': '!PA1'}])

    # register_chip
    add('register_chip_duplicate', ['mcu'], [{'op': 'register_chip', 'name': 'mcu'}])
    add('register_chip_new_then_parse', ['mcu'], [{'op': 'register_chip', 'name': 'rpi'}, parse('rpi:PA1')])
    add('register_chip_strips', ['mcu'], [{'op': 'register_chip', 'name': ' rpi '}, parse('rpi:PA1'), {'op': 'register_chip', 'name': 'rpi'}])
    add('register_chip_strips_unicode_space', ['mcu'], [{'op': 'register_chip', 'name': '　rpi '}, parse('rpi:PA1')])
    add('register_chip_empty_name', ['mcu'], [{'op': 'register_chip', 'name': ''}, parse(':PA1')])
    add('register_chip_resolver_is_new', ['mcu'], [al('a', 'PA1'), {'op': 'register_chip', 'name': 'rpi'}, al('a', 'PB1', chip='rpi')])
    return cases


def section_board_pins():
    sys.path.insert(0, HERE)
    import oracle_pins
    cases = []

    def add(name, cfg, chips=('mcu',)):
        case = {'id': '%s_%d' % (name, len(cases)), 'chips': list(chips), 'cfg': cfg}
        case['expect'] = oracle_pins.run_board_pins_case(case)
        cases.append(case)

    add('basic', '[board_pins x]\naliases: a=PA1\n')
    add('basic_no_suffix', '[board_pins]\naliases: a=PA1\n')
    add('two_pairs', '[board_pins x]\naliases: a=PA1, b=PA2\n')
    add('spaces_around', '[board_pins x]\naliases:  a = PA1 ,  b =  PA2  \n')
    add('multiline_values', '[board_pins x]\naliases:\n  a=PA1,\n  b=PA2\n')
    add('multiline_no_trailing_comma', '[board_pins x]\naliases:\n  a=PA1\n  b=PA2\n')
    add('blank_line_inside', '[board_pins x]\naliases: a=PA1,\n\n  b=PA2\n')
    add('tab_hash_inside', '[board_pins x]\naliases: a=PA1,\n\t# note\n\n\tb=PA2\n')
    add('tab_hash_only', '[board_pins x]\naliases: a=PA1,\n\t# note\n  b=PA2\n')
    add('space_hash_inside', '[board_pins x]\naliases: a=PA1,\n  # note\n  b=PA2\n')
    add('semicolon_only_line', '[board_pins x]\naliases: a=PA1,\n\t; note\n\tb=PA2\n')
    add('semicolon_only_line_spaces', '[board_pins x]\naliases: a=PA1,\n  ; note\n  b=PA2\n')
    add('semicolon_after_space_is_comment', '[board_pins x]\naliases: a=PA1, ; gone\n  b=PA2\n')
    add('semicolon_glued_is_kept', '[board_pins x]\naliases: a=PA1;x, b=PA2\n')
    add('hash_cuts_the_line', '[board_pins x]\naliases: a=PA1, b=PA2 # tail\n')
    add('hash_glued_cuts_the_line', '[board_pins x]\naliases: a=PA1, b=PA2#tail\n')
    add('trailing_comma', '[board_pins x]\naliases: a=PA1,\n')
    add('trailing_comma_inline', '[board_pins x]\naliases: a=PA1, b=PA2,\n')
    add('leading_comma', '[board_pins x]\naliases: ,a=PA1\n')
    add('double_comma', '[board_pins x]\naliases: a=PA1,, b=PA2\n')
    add('part_without_equals', '[board_pins x]\naliases: a=PA1, b\n')
    add('part_with_two_equals', '[board_pins x]\naliases: a=PA1=2\n')
    add('empty_value_part', '[board_pins x]\naliases: a=\n')
    add('empty_name_part', '[board_pins x]\naliases: =PA1\n')
    add('empty_aliases_option', '[board_pins x]\naliases:\n')
    add('aliases_blank_spaces', '[board_pins x]\naliases:   \n')
    add('missing_aliases', '[board_pins x]\nmcu: mcu\n')
    add('missing_aliases_empty_section', '[board_pins x]\n')
    add('only_aliases_x', '[board_pins x]\naliases_x: a=PA1\n')
    add('aliases_and_aliases_x', '[board_pins x]\naliases: a=PA1\naliases_x: b=PA2\n')
    add('aliases_x_and_aliases_order', '[board_pins x]\naliases_x: b=PA2\naliases: a=PA1\n')
    add('three_prefixed_options', '[board_pins x]\naliases_c: c=PC1\naliases: a=PA1\naliases_a: b=PB1\naliases_b: d=PD1\n')
    add('prefixed_chain_across_options', '[board_pins x]\naliases: a=b\naliases_x: b=PA1\n')
    add('prefixed_chain_other_order', '[board_pins x]\naliases_x: b=PA1\naliases: a=b\n')
    add('prefixed_conflict_across_options', '[board_pins x]\naliases: a=PA1\naliases_x: a=PA2\n')
    add('prefixed_option_case_folded', '[board_pins x]\nAliases: a=PA1\nALIASES_X: b=PA2\n')
    add('option_named_aliases_underscore_only', '[board_pins x]\naliases: a=PA1\naliases_: b=PA2\n')
    add('default_section_aliases', '[DEFAULT]\naliases_d: d=PD1\n[board_pins x]\naliases: a=PA1\n')
    add('default_section_aliases_only', '[DEFAULT]\naliases: d=PD1\n[board_pins x]\nmcu: mcu\n')
    add('duplicate_same_pin', '[board_pins x]\naliases: a=PA1, a=PA1\n')
    add('duplicate_different_pin', '[board_pins x]\naliases: a=PA1, a=PA2\n')
    add('duplicate_across_sections_same', '[board_pins x]\naliases: a=PA1\n[board_pins y]\naliases: a=PA1\n')
    add('duplicate_across_sections_conflict', '[board_pins x]\naliases: a=PA1\n[board_pins y]\naliases: a=PA2\n')
    add('chain_back_propagation', '[board_pins x]\naliases: a=b, b=PA1\n')
    add('chain_forward', '[board_pins x]\naliases: b=PA1, a=b\n')
    add('reserve_angle', '[board_pins x]\naliases: a=<spi>\n')
    add('reserve_angle_twice_same', '[board_pins x]\naliases: PA1=<spi>, PA1=<spi>\n')
    add('reserve_angle_conflict', '[board_pins x]\naliases: PA1=<spi>, PA1=<i2c>\n')
    add('reserve_and_alias_mix', '[board_pins x]\naliases: PA1=<spi>, a=PA2\n')
    add('angle_open_only_is_alias', '[board_pins x]\naliases: a=<spi\n')
    add('angle_close_only_is_alias', '[board_pins x]\naliases: a=spi>\n')
    add('angle_empty_inside_reserves', '[board_pins x]\naliases: a=<>\n')
    add('angle_reversed_is_alias', '[board_pins x]\naliases: a=>x<\n')
    add('alias_value_with_caret', '[board_pins x]\naliases: a=^PA1\n')
    add('alias_value_with_bang', '[board_pins x]\naliases: a=!PA1\n')
    add('alias_value_with_chip_prefix', '[board_pins x]\naliases: a=mcu:PA1\n')
    add('alias_value_with_inner_space', '[board_pins x]\naliases: a=PA 1\n')
    add('alias_null', '[board_pins x]\naliases: a=null\n')
    add('alias_unicode_names', '[board_pins x]\naliases: ä=PÄ\n')
    add('mcu_two_chips', '[board_pins x]\nmcu: mcu, rpi\naliases: a=PA1\n', chips=('mcu', 'rpi'))
    add('mcu_two_chips_no_spaces', '[board_pins x]\nmcu: mcu,rpi\naliases: a=PA1\n', chips=('mcu', 'rpi'))
    add('mcu_only_rpi', '[board_pins x]\nmcu: rpi\naliases: a=PA1\n', chips=('mcu', 'rpi'))
    add('mcu_unknown_chip', '[board_pins x]\nmcu: nope\naliases: a=PA1\n')
    add('mcu_known_then_unknown', '[board_pins x]\nmcu: mcu, nope\naliases: a=PA1\n', chips=('mcu',))
    add('mcu_trailing_comma', '[board_pins x]\nmcu: mcu,\naliases: a=PA1\n')
    add('mcu_empty', '[board_pins x]\nmcu:\naliases: a=PA1\n')
    add('mcu_same_chip_twice', '[board_pins x]\nmcu: mcu, mcu\naliases: a=PA1\n')
    add('mcu_two_chips_reserve', '[board_pins x]\nmcu: mcu, rpi\naliases: a=<spi>\n', chips=('mcu', 'rpi'))
    add('mcu_two_chips_conflict_on_second', '[board_pins x]\nmcu: mcu, rpi\naliases: a=PA1\n[board_pins y]\nmcu: rpi\naliases: a=PA2\n', chips=('mcu', 'rpi'))
    add('unknown_default_chip', '[board_pins x]\naliases: a=PA1\n', chips=('rpi',))
    add('no_board_pins_section', '[printer]\nkinematics: cartesian\n')
    add('section_board_pinsx_is_not_run', '[board_pinsx]\naliases: a=PA1\n')
    add('section_board_pins_double_space', '[board_pins  x]\naliases: a=PA1\n')
    add('section_board_pins_tab', '[board_pins\tx]\naliases: a=PA1\n')
    add('section_board_pins_capital_is_not_run', '[Board_pins x]\naliases: a=PA1\n')
    add('section_board_pins_leading_space', '[ board_pins x]\naliases: a=PA1\n')
    add('two_sections_in_order', '[board_pins b]\naliases: a=PB1\n[board_pins a]\naliases: b=PA1\n')
    add('error_in_first_stops_second', '[board_pins a]\naliases: a=^PA1\n[board_pins b]\naliases: b=PA1\n')
    add('error_in_second_keeps_first', '[board_pins a]\naliases: a=PA1\n[board_pins b]\naliases: b=^PA1\n')
    add('error_in_getter_before_pins', '[board_pins a]\naliases: a=PA1, b\n[board_pins b]\naliases: c=PC1\n')
    add('unknown_chip_stops_before_aliases_read', '[board_pins a]\nmcu: nope\n')
    add('sections_around_other_kinds', '[a]\nx: 1\n[board_pins one]\naliases: a=PA1\n[b]\ny: 2\n[board_pins two]\naliases: b=PB1\n')
    add('tracker_with_and_without_mcu_option', '[board_pins a]\naliases: a=PA1\n[board_pins b]\nmcu: mcu\naliases: b=PB1\naliases_z: c=PC1\n')
    add('long_alias_list', '[board_pins x]\naliases:\n  ' + ',\n  '.join('p%d=PA%d' % (i, i) for i in range(40)) + '\n')
    return cases


def section_specs():
    """macro_specs cases: the REAL GCodeMacro and DelayedGcode over the real configfile (oracle_specs.py, needs the oracle venv)."""
    sys.path.insert(0, HERE)
    import oracle_specs
    cases = []

    def add(name, cfg):
        case = {'id': '%s_%d' % (name, len(cases)), 'cfg': cfg}
        case['expect'] = oracle_specs.run_case(case)
        cases.append(case)

    add('macro_every_option', '[gcode_macro all]\nrename_existing: all_old\ndescription: Does everything\nvariable_a: 1\nvariable_b: "two"\n'
        'variable_c: [1, 2]\ngcode:\n  G1 X1\n  G1 Y2\n')
    add('macro_minimal', '[gcode_macro m]\ngcode: G28\n')
    add('macro_without_description_records_default', '[gcode_macro m]\ngcode: M117 hi\nvariable_x: 5\n')
    add('macro_rename_existing', '[gcode_macro G28]\nrename_existing: G28.1\ngcode: G28.1\n')
    add('macro_rename_existing_empty', '[gcode_macro m]\nrename_existing:\ngcode: G1\n')
    add('macro_description_empty', '[gcode_macro m]\ndescription:\ngcode: G1\n')
    add('macro_description_unicode', '[gcode_macro m]\ndescription: caf\u00e9 \u2603\ngcode: G1\n')
    add('macro_description_inline_comment', '[gcode_macro m]\ndescription: text # gone\ngcode: G1 ; gone\n')
    add('variables_in_given_order', '[gcode_macro m]\nvariable_b: 2\nvariable_a: "x"\ngcode: G1\n')
    add('variables_after_gcode', '[gcode_macro m]\ngcode: G1\nvariable_z: 1\nvariable_y: 2\nvariable_x: 3\n')
    add('variables_before_gcode', '[gcode_macro m]\nvariable_z: 1\ngcode: G1\n')
    add('variable_default_section_comes_last', '[DEFAULT]\nvariable_x: 1\n[gcode_macro m]\ngcode: G1\nvariable_b: 2\n')
    add('variable_default_section_only', '[DEFAULT]\nvariable_x: 1\n[gcode_macro m]\ngcode: G1\n')
    add('variable_default_overridden', '[DEFAULT]\nvariable_x: 1\n[gcode_macro m]\ngcode: G1\nvariable_x: 9\n')
    add('variable_default_reaches_delayed_no', '[DEFAULT]\nvariable_x: 1\n[delayed_gcode d]\ngcode: G1\n')
    add('variable_invalid_literal_is_raw_text', '[gcode_macro m]\ngcode: G1\nvariable_bad: {{{\nvariable_s: hello world\n')
    add('variable_empty_value', '[gcode_macro m]\ngcode: G1\nvariable_e:\n')
    add('variable_name_is_prefix_only', '[gcode_macro m]\ngcode: G1\nvariable_: 1\n')
    add('variable_option_name_lowercased', '[gcode_macro m]\ngcode: G1\nVariable_Mixed: 1\n')
    add('variable_multiline', '[gcode_macro m]\ngcode: G1\nvariable_l:\n  [1,\n   2]\n')
    add('variable_other_prefix_ignored', '[gcode_macro m]\ngcode: G1\nvar_x: 1\nvariables_x: 2\nvariable_y: 3\n')
    add('variables_many', '[gcode_macro m]\ngcode: G1\n' + ''.join('variable_v%02d: %d\n' % (i, i) for i in range(30)))
    add('gcode_first_line_empty', '[gcode_macro m]\ngcode:\n  G1\n  G2\n')
    add('gcode_blank_lines_inside', '[gcode_macro m]\ngcode:\n  G1\n\n  G2\n')
    add('gcode_jinja_blocks', '[gcode_macro m]\ngcode:\n  {% if params.A is defined %}\n  M117 {params.A}\n  {% endif %}\n')
    add('gcode_option_name_case_folded', '[gcode_macro m]\nGCODE: G1\nDescription: d\n')
    add('gcode_unicode', '[gcode_macro m]\ngcode: M117 caf\u00e9\n')
    add('gcode_missing', '[gcode_macro m]\ndescription: no gcode here\nvariable_a: 1\n')
    add('gcode_missing_in_empty_section', '[gcode_macro m]\n')
    add('gcode_only_in_default_section', '[DEFAULT]\ngcode: G1\n[gcode_macro m]\ndescription: d\n')
    add('name_two_words_ok', '[gcode_macro two]\ngcode: G1\n')
    add('name_three_words', '[gcode_macro a b]\ngcode: G1\n')
    add('name_four_words', '[gcode_macro a b c]\ngcode: G1\n')
    add('name_extra_spaces_between', '[gcode_macro    spaced]\ngcode: G1\n')
    add('name_trailing_space', '[gcode_macro trailing ]\ngcode: G1\n')
    add('name_tab_separator', '[gcode_macro\tx]\ngcode: G1\n')
    add('name_vertical_tab_splits', '[gcode_macro a\x0bb]\ngcode: G1\n')
    add('name_file_separator_is_space', '[gcode_macro\x1cx]\ngcode: G1\n')
    add('name_form_feed_between', '[gcode_macro x\x0c]\ngcode: G1\n')
    add('name_mixed_case_kept', '[gcode_macro MyMacro]\ngcode: G1\n')
    add('names_differing_only_in_case', '[gcode_macro A]\ngcode: G1\n[gcode_macro a]\ngcode: G2\n')
    add('name_with_dots_and_dashes', '[gcode_macro a.b-c_d]\ngcode: G1\n')
    add('module_name_case_not_loaded', '[GCODE_MACRO x]\ngcode: G1\n[Delayed_Gcode y]\ngcode: G1\n')
    add('module_leading_space_is_loaded', '[ gcode_macro x]\ngcode: G1\n')
    add('bare_gcode_macro_factory_skipped', '[gcode_macro]\ngcode: G1\n[gcode_macro m]\ngcode: G2\n')
    add('bare_delayed_gcode_skipped', '[delayed_gcode]\ngcode: G1\n[delayed_gcode d]\ngcode: G2\n')
    add('bare_sections_without_options', '[gcode_macro]\n[delayed_gcode]\n')
    add('whitespace_only_section_is_index_error', '[ ]\nx: 1\n[gcode_macro m]\ngcode: G1\n')
    add('whitespace_only_section_tabs', '[\t\t]\nx: 1\n')
    add('error_then_ok_sections_continue', '[gcode_macro a b]\ngcode: G1\n[gcode_macro ok]\ngcode: G2\n[gcode_macro bad]\ndescription: x\n'
        '[delayed_gcode d]\ngcode: G3\n')
    add('tracker_keeps_reads_before_the_error', '[delayed_gcode d]\ngcode: G1\ninitial_duration: -1\n')
    add('other_sections_between', '[printer]\nkinematics: cartesian\n[gcode_macro a]\ngcode: G1\n[stepper_x]\nstep_pin: PA1\n[gcode_macro b]\n'
        'gcode: G2\n[delayed_gcode c]\ngcode: G3\n')
    add('order_is_sections_order', '[delayed_gcode z]\ngcode: G1\n[gcode_macro y]\ngcode: G2\n[delayed_gcode x]\ngcode: G3\n[gcode_macro w]\ngcode: G4\n')
    add('macro_unread_options_are_not_errors_here', '[gcode_macro m]\ngcode: G1\nunknown_option: 1\n')
    add('no_macro_sections_at_all', '[printer]\nkinematics: cartesian\n')
    add('empty_file', '')
    for v in ['0', '1.5', '-1', 'x', '1e3', '.5', '5.', '  2  ', '0.0', '-0.0', '1_0', '+3', '0x10', '', '1,5', '1 2', '100000', '2e-3',
              '-0.5', '1e-400', '9' * 30]:
        add('delayed_initial_duration_' + ''.join(ch if ch.isalnum() else '_' for ch in v or 'empty'),
            '[delayed_gcode d]\ngcode: G1\ninitial_duration: %s\n' % v)
    add('delayed_without_initial_duration_records_default', '[delayed_gcode d]\ngcode: G1\n')
    add('delayed_two_extra_words', '[delayed_gcode a b]\ngcode: G1\n')
    add('delayed_four_words', '[delayed_gcode a b c d]\ngcode: G1\n')
    add('delayed_gcode_missing', '[delayed_gcode d]\ninitial_duration: 1\n')
    add('delayed_gcode_first_line_empty', '[delayed_gcode d]\ngcode:\n  G1\n  G2\n')
    add('delayed_unknown_option_ignored', '[delayed_gcode d]\ngcode: G1\nrepeat: 1\n')
    add('delayed_name_tab', '[delayed_gcode\td]\ngcode: G1\n')
    add('delayed_name_form_feed', '[delayed_gcode a\x0cb]\ngcode: G1\n')
    add('delayed_name_group_separator', '[delayed_gcode\x1dd]\ngcode: G1\n')
    add('delayed_and_macro_same_name', '[gcode_macro n]\ngcode: G1\n[delayed_gcode n]\ngcode: G2\n')
    add('delayed_duration_option_case_folded', '[delayed_gcode d]\nGCODE: G1\nInitial_Duration: 2\n')
    return cases


def _pattern_bytes(spec):
    n = spec['len']
    pat = spec['pattern']
    if pat == 'counter':
        return bytes(i & 0xFF for i in range(n))
    if pat.startswith('fill:'):
        return bytes([int(pat[5:], 16)]) * n
    raise ValueError(pat)


def section_crc32():
    """zlib.crc32 of byte strings; 'in' is {"hex": ..} or {"len": n, "pattern": "counter" | "fill:<hex byte>"}."""
    import zlib
    cases = []

    def add(name, inp):
        data = bytes.fromhex(inp['hex']) if 'hex' in inp else _pattern_bytes(inp)
        cases.append({'id': 'crc32_%s_%d' % (name, len(cases)), 'op': 'crc32', 'in': inp, 'expect': zlib.crc32(data) & 0xFFFFFFFF})

    add('empty', {'hex': ''})
    for b in (0x00, 0x01, 0x61, 0x7F, 0x80, 0xFF):
        add('one_byte_%02x' % b, {'hex': '%02x' % b})
    add('check_value', {'hex': b'123456789'.hex()})
    add('quick_brown_fox', {'hex': b'The quick brown fox jumps over the lazy dog'.hex()})
    add('rpk1_magic', {'hex': b'RPK1'.hex()})
    for n in (2, 3, 4, 5, 7, 8, 9, 15, 16, 17, 31, 32, 33, 63, 64, 65, 127, 128, 129, 255, 256, 257, 511, 512, 513, 1000, 1023, 1024, 1025, 2047, 2048, 2049, 8191, 8192, 8193, 65535, 65536, 65537):
        add('counter_len%d' % n, {'len': n, 'pattern': 'counter'})
    for b in (0x00, 0x01, 0x55, 0xAA, 0x80, 0xFF):
        add('fill_%02x_4k' % b, {'len': 4096, 'pattern': 'fill:%02x' % b})
    add('counter_4k', {'len': 4096, 'pattern': 'counter'})
    add('counter_4k_plus1', {'len': 4097, 'pattern': 'counter'})
    add('counter_70000', {'len': 70000, 'pattern': 'counter'})
    add('counter_1m', {'len': 1 << 20, 'pattern': 'counter'})
    add('counter_1m_minus1', {'len': (1 << 20) - 1, 'pattern': 'counter'})
    add('fill_ff_1m', {'len': 1 << 20, 'pattern': 'fill:ff'})
    return cases


def section_canon():
    """json.dumps(value, ensure_ascii=True, separators=(',', ':'), sort_keys=True): the canonical JSON of the fuzz hashes (gen_fuzz.canon)."""
    values = ['', 'a', 'plain text', 'say "hi"', 'back\\slash', 'tab\there', 'nl\nhere', 'cr\rhere', '\b\f', '\x00', '\x01\x02\x1f', '\x7f', '\x80', '\xa0',
              '\xe9', 'caf\xe9', '\u00ff', '\u0100', '\u2028\u2029', '\ufeff', '\u3000', '\uffff', '\U0001f600', 'a\U0001f600b', '\U00010000', '\U0010ffff',
              '\u0130\u00c4', '#*# [a]\n#*# x = 1\n', '/v/inc/a.cfg', '[include x]', 'mixed \x00 \xe9 \U0001f600 \n']
    values += [{'b': 1, 'a': [1, 2]}, {'z': None, 'y': True, 'x': False}, {'k': {'b': 'B', 'a': 'A'}, 'j': []}, [], {}, [[1, 'x'], ['y', None]],
               {'\xe9': '\U0001f600', 'a': 'b'}, 12345678901234, -7, 0, None, True, False]
    return [{'id': 'canon_%d' % i, 'op': 'canon', 'in': v, 'expect': json.dumps(v, ensure_ascii=True, separators=(',', ':'), sort_keys=True)}
            for i, v in enumerate(values)]


SMALL_TREE_COMMIT = '00112233445566778899aabbccddeeff00112233'
SMALL_CFGR_COMMIT = 'ffeeddccbbaa99887766554433221100ffeeddcc'
SMALL_SEQ = 5


def small_pack_files():
    """The invented 14-file tree of the pack vectors: (path, content spec) in no particular order."""
    return [
        ('a.cfg', {'text': '[a]\nx: 1\n'}),
        ('a-b.cfg', {'text': '[a_b]\ny: 2\n'}),
        ('a.b.cfg', {'text': '[a_dot_b]\nz: 3\n'}),
        ('é.cfg', {'text': '[e_acute]\nname: café\n'}),
        ('empty.cfg', {'text': ''}),
        ('big.cfg', {'repeat': '0123456789012345678901234567890123456789012345678\n', 'count': 1400}),
        ('crlf.cfg', {'text': '[c]\r\nk: v\r\nlone\rcr\n'}),
        ('d1.cfg', {'text': '[d1_file]\n'}),
        ('d1-x.cfg', {'text': '[d1_dash_x]\n'}),
        ('d1/a.cfg', {'text': '[d1_a]\n'}),
        ('d1/d2/one.cfg', {'text': '[one]\nv: 1\n'}),
        ('d1/d2/two.cfg', {'text': '[two]\nv: 2\n'}),
        ('d1/d2/d3/deep.cfg', {'text': '[deep]\nv: 3\n'}),
        ('z.cfg', {'text': '[z]\n'}),
    ]


def spec_text(spec):
    return spec['text'] if 'text' in spec else spec['repeat'] * spec['count']


def files_pack():
    """Binary image small.rpk plus small.json (file list with contents, stored sizes and crc32, header fields)."""
    import zlib
    sys.path.insert(0, os.path.join(HOST, 'tools'))
    import ratos_pack
    files = small_pack_files()
    image = ratos_pack.build_pack({p: spec_text(sp).encode('utf-8') for p, sp in files}, SMALL_SEQ, SMALL_TREE_COMMIT, SMALL_CFGR_COMMIT)
    head, stored = ratos_pack.parse_pack(image)
    doc = {'seq': SMALL_SEQ, 'tree_commit': SMALL_TREE_COMMIT, 'configurator_commit': SMALL_CFGR_COMMIT, 'image_size': len(image),
           'header': head, 'files': []}
    for p, sp in sorted(files, key=lambda f: f[0].encode('utf-8')):
        raw = stored[p]
        doc['files'].append({'path': p, 'content': sp, 'size': len(raw), 'crc32': zlib.crc32(raw) & 0xFFFFFFFF})
    import hashlib as _h
    doc['sha256_vectors'] = []
    for n in (0, 1, 3, 55, 56, 57, 63, 64, 65, 119, 120, 121, 127, 128, 129, 1000, 70000):
        spec = {'len': n, 'pattern': 'counter'}
        doc['sha256_vectors'].append({'in': spec, 'sha256': _h.sha256(_pattern_bytes(spec)).hexdigest()})
    js = (json.dumps(doc, ensure_ascii=True, separators=(',', ':')) + '\n').encode('ascii')
    return [('vectors/pack/small.rpk', image), ('vectors/pack/small.json', js)]


def section_save():
    """AutoSave / SAVE_CONFIG cases: the REAL ConfigAutoSave over a scratch tree (oracle_save.py). Invented names only."""
    import random
    sys.path.insert(0, HERE)
    import common
    import oracle_save
    hdr = common.load_klipper('configfile').AUTOSAVE_HEADER
    cases = []

    def blk(text):
        """The autosave block of a top file: header plus every line of `text` behind '#*# '."""
        lines = text.split('\n')
        if lines and lines[-1] == '':
            lines.pop()
        return hdr + ''.join(('#*# ' + l if l else '#*#') + '\n' for l in lines)

    def S(sec, opt, val):
        return {'op': 'set', 'section': sec, 'option': opt, 'value': {'str': val}}

    def I(sec, opt, val):
        return {'op': 'set', 'section': sec, 'option': opt, 'value': {'int': str(val)}}

    def F(sec, opt, rep):
        return {'op': 'set', 'section': sec, 'option': opt, 'value': {'float': rep}}

    def B(sec, opt, val):
        return {'op': 'set', 'section': sec, 'option': opt, 'value': {'bool': val}}

    def R(sec):
        return {'op': 'remove_section', 'section': sec}

    def add(name, top, ops, extra=None, main='/v/printer.cfg', after_load=None):
        files = {main: top}
        files.update(extra or {})
        case = {'id': '%s_%d' % (name, len(cases)), 'files': files, 'ops': ops}
        if main != '/v/printer.cfg':
            case['main'] = main
        if after_load:
            case['after_load'] = after_load
        case['expect'] = oracle_save.run_case(case)
        cases.append(case)

    plain = '[stepper_x]\nstep_pin: PA1\n\n[extruder]\nnozzle_diameter: 0.4\n'
    # no state, one set, several
    add('noop_no_ops', plain, [])
    add('noop_remove_missing', plain, [R('nothing')])
    add('set_plain', plain, [F('extruder', 'pressure_advance', '0.05')])
    add('set_two_options', plain, [F('extruder', 'pressure_advance', '0.05'), F('extruder', 'rotation_distance', '33.5')])
    add('set_two_sections', plain, [I('stepper_x', 'position_endstop', 0), I('extruder', 'max_extrude_only_distance', 100)])
    add('set_same_twice_keeps_position_last_value', plain, [S('a', 'k', '1'), S('a', 'm', '2'), S('a', 'k', '3')])
    add('set_empty_top_file', '', [S('a', 'k', 'v')])
    add('set_top_file_without_trailing_newline', '[a]\nx = 1', [S('a', 'k', 'v')])
    add('set_top_file_trailing_blank_lines', '[a]\nx = 1\n\n\n\n', [S('a', 'k', 'v')])
    add('set_top_file_trailing_spaces', '[a]\nx = 1\n   \n\t\n', [S('a', 'k', 'v')])
    add('set_top_file_only_comments', '# nothing here\n; or here\n', [S('a', 'k', 'v')])
    add('set_section_not_in_top', plain, [S('fan', 'max_power', '0.8')])
    # value shapes
    for rep in ['0.1', '1e-05', '1e+16', '1e+22', '123456789.125', '-0.0', '0.0', '5e-324', '1.7976931348623157e+308', 'inf', '-inf', 'nan',
                '0.30000000000000004', '100.0', '2.5e-07']:
        add('float_' + ''.join(ch if ch.isalnum() else '_' for ch in rep), plain, [F('extruder', 'v', rep)])
    for v in [0, 1, -1, 123456789012345678, -9223372036854775808, 9223372036854775807]:
        add('int_%d' % v, plain, [I('extruder', 'v', v)])
    add('bool_true', plain, [B('a', 'k', True)])
    add('bool_false', plain, [B('a', 'k', False)])
    for name, v in [('empty', ''), ('spaces_inside', 'a b  c'), ('leading_space', '  lead'), ('trailing_space', 'trail  '),
                    ('only_spaces', '   '), ('newline', 'one\ntwo'), ('newlines', 'a\nb\nc\n'), ('trailing_newline', 'x\n'),
                    ('leading_newline', '\nx'), ('blank_line_inside', 'a\n\nb'), ('two_blank_lines', 'a\n\n\nb'),
                    ('tab', 'a\tb'), ('hash', 'a # b'), ('semicolon', 'a ; b'), ('equals', 'a = b'), ('colon', 'a: b'),
                    ('bracket', '[x]'), ('marker', '#*# x'), ('crlf', 'a\r\nb'), ('cr', 'a\rb'), ('formfeed', 'a\x0cb'),
                    ('fs_char', 'a\x1cb'), ('nbsp_end', 'x '), ('nbsp_inside', 'x y'), ('unicode', 'café ☃'),
                    ('astral', 'x\U0001F600y'), ('percent', '100%'), ('long', 'x' * 400), ('quote', 'say "hi"')]:
        add('str_' + name, plain, [S('a', 'k', v), S('a', 'z', 'last')])
        add('str_last_' + name, plain, [S('a', 'k', v)])
    # names
    add('option_name_capitals', plain, [S('a', 'Rotation_Distance', '1'), S('a', 'ROTATION_distance', '2')])
    add('option_capitals_two_keys_in_pending', plain, [S('a', 'K', '1'), S('a', 'k', '2')])
    add('section_with_spaces', plain, [S('gcode_macro my macro', 'gcode', 'G28'), S('tmc2209 stepper_x', 'run_current', '0.8')])
    add('section_with_capitals', plain, [S('Stepper_X', 'k', '1'), S('stepper_x', 'k', '2')])
    add('section_default_refused', plain, [S('DEFAULT', 'k', '1')])
    add('section_default_refused_then_ok', plain, [S('DEFAULT', 'k', '1'), S('a', 'k', '2')])
    add('section_empty_name', plain, [S('', 'k', '1')])
    add('option_empty_name', plain, [S('a', '', '1')])
    add('section_with_bracket', plain, [S('a]b', 'k', '1')])
    add('option_with_equals', plain, [S('a', 'k=1', '1')])
    add('option_with_space', plain, [S('a', 'k 1', '1')])
    # top file defines the option (commented out in the top file only)
    add('top_defines_option', '[a]\nk = 1\nm = 2\n', [S('a', 'k', '9')])
    add('top_defines_option_continuation', '[a]\nk = line1\n   line2\n  line3\nm = 2\n', [S('a', 'k', '9')])
    add('top_defines_option_inline_comment', '[a]\nk = 1 ; note\nm = 2\n', [S('a', 'k', '9')])
    add('top_defines_option_colon', '[a]\nk: 1\n', [S('a', 'k', '9')])
    add('top_defines_option_capitals', '[a]\nK = 1\n', [S('a', 'k', '9')])
    add('top_defines_option_other_section_untouched', '[a]\nk = 1\n[b]\nk = 2\n', [S('a', 'k', '9')])
    add('top_defines_option_in_default', '[DEFAULT]\nk = 1\n[a]\nm = 2\n', [S('a', 'k', '9')])
    add('top_defines_option_header_spaces', '[ a ]\nk = 1\n', [S('a', 'k', '9')])
    add('top_defines_default_option_autosave_default', '[DEFAULT]\nk = 1\n[a]\nm = 2\n', [S('a', 'm', '9')])
    # existing block
    add('block_replaced', '[a]\nx = 1\n' + blk('[a]\nk = 9\n'), [S('a', 'k', '5'), S('b', 'q', '7')])
    add('block_kept_and_extended', '[a]\nx = 1\n' + blk('[a]\nk = 9\n'), [S('a', 'm', '5')])
    add('block_value_replaced_in_place', '[a]\nx = 1\n' + blk('[a]\nk = 9\nm = 8\n'), [S('a', 'k', '5')])
    add('block_with_two_sections_remove_first', '[a]\nx = 1\n' + blk('[a]\nk = 9\n\n[b]\nq = 2\n'), [R('a')])
    add('block_with_two_sections_remove_second', '[a]\nx = 1\n' + blk('[a]\nk = 9\n\n[b]\nq = 2\n'), [R('b')])
    add('block_remove_only_section_is_noop', '[a]\nx = 1\n' + blk('[a]\nk = 9\n'), [R('a')])
    add('block_remove_then_set_other', '[a]\nx = 1\n' + blk('[a]\nk = 9\n'), [R('a'), S('c', 'z', '1')])
    add('block_remove_then_set_same', '[a]\nx = 1\n' + blk('[a]\nk = 9\n'), [R('a'), S('a', 'k', '4')])
    add('block_with_default_section', '[a]\nx = 1\n' + blk('[DEFAULT]\nd = 1\n\n[a]\nk = 9\n'), [S('a', 'm', '2')])
    add('block_default_only_set_new_section', '[a]\nx = 1\n' + blk('[DEFAULT]\nd = 1\n'), [S('b', 'k', '2')])
    add('block_default_only_no_ops', '[a]\nx = 1\n' + blk('[DEFAULT]\nd = 1\n'), [])
    add('block_multiline_value', '[a]\nx = 1\n' + blk('[a]\nk = l1\n\tl2\n'), [S('b', 'q', '1')])
    add('block_blank_line_value', '[a]\nx = 1\n' + blk('[a]\nk = l1\n\t\n\tl3\n'), [S('b', 'q', '1')])
    add('block_empty_header_only', '[a]\nx = 1\n' + hdr, [S('b', 'q', '1')])
    add('block_regular_before_has_duplicate_with_new', '[a]\nk = 1\n' + blk('[a]\nm = 9\n'), [S('a', 'k', '5')])
    add('block_header_without_trailing_newline', '[a]\nx = 1\n' + blk('[a]\nk = 9\n').rstrip('\n'), [S('a', 'm', '2')])
    add('block_followed_by_blank_lines', '[a]\nx = 1\n' + blk('[a]\nk = 9\n') + '\n\n\n', [S('a', 'm', '2')])
    add('block_many_sections', '[a]\nx = 1\n' + blk('[s1]\na = 1\n\n[s2]\nb = 2\n\n[s3]\nc = 3\n'), [S('s2', 'b', '20'), R('s1')])
    # corrupt blocks and odd headers
    add('corrupt_marker_without_space', '[a]\nx = 1\n' + blk('[a]\nk = 9\n') + '#*#x\n', [S('a', 'm', '2')])
    add('corrupt_junk_after_block', '[a]\nx = 1\n' + blk('[a]\nk = 9\n') + 'junk = 1\n', [S('a', 'm', '2')])
    add('corrupt_junk_between_block_lines', '[a]\nx = 1\n' + hdr + '#*# [a]\nplain = 1\n#*# k = 9\n', [S('a', 'm', '2')])
    add('corrupt_prefixed_line_before_header', '[a]\nx = 1\n#*# stray\n' + blk('[a]\nk = 9\n'), [S('a', 'm', '2')])
    add('corrupt_two_headers', '[a]\nx = 1\n' + blk('[a]\nk = 9\n') + blk('[b]\nq = 1\n'), [S('a', 'm', '2')])
    add('corrupt_two_headers_noop', '[a]\nx = 1\n' + blk('[a]\nk = 9\n') + blk('[b]\nq = 1\n'), [])
    add('corrupt_header_on_line_one', hdr.lstrip('\n') + '#*# [a]\n#*# k = 9\n', [S('b', 'q', '1')])
    add('corrupt_header_only_marker_lines', '[a]\nx = 1\n#*# <---------------------- SAVE_CONFIG ---------------------->\n', [S('b', 'q', '1')])
    add('corrupt_marker_text_in_regular_part', '[a]\nx = 1\n\n#*# not a block\n', [S('b', 'q', '1')])
    add('header_inside_value_text', '[a]\nx = 1\n', [S('a', 'k', hdr)])
    add('value_with_marker_lines', '[a]\nx = 1\n', [S('a', 'k', 'one\n#*# two\n#*#')])
    # includes
    inc = {'/v/inc.cfg': '[a]\nk = 1\n[b]\nq = 2\n'}
    add('include_conflict_same_option', '[include inc.cfg]\n[a]\nx = 1\n', [S('a', 'k', '9')], extra=inc)
    add('include_conflict_second_section', '[include inc.cfg]\n', [S('a', 'zz', '9'), S('b', 'q', '9')], extra=inc)
    add('include_conflict_first_wins_in_state_order', '[include inc.cfg]\n', [S('b', 'q', '9'), S('a', 'k', '9')], extra=inc)
    add('include_conflict_capitals', '[include inc.cfg]\n', [S('a', 'K', '9')], extra=inc)
    add('include_no_conflict_other_option', '[include inc.cfg]\n[a]\nx = 1\n', [S('a', 'm', '9')], extra=inc)
    add('include_no_conflict_new_section', '[include inc.cfg]\n', [S('c', 'k', '9')], extra=inc)
    add('include_conflict_via_default', '[include inc.cfg]\n', [S('a', 'm', '9')], extra={'/v/inc.cfg': '[DEFAULT]\nm = 1\n[a]\nk = 1\n'})
    add('include_conflict_autosave_default_key', '[include inc.cfg]\n' + blk('[DEFAULT]\nd = 1\n\n[a]\nk = 9\n'), [S('a', 'm', '3')],
        extra={'/v/inc.cfg': '[a]\nd = 5\n'})
    add('include_conflict_with_block_in_top', '[include inc.cfg]\n' + blk('[b]\nq = 9\n'), [S('a', 'zz', '1')], extra=inc)
    add('include_glob_conflict', '[include conf.d/*.cfg]\n', [S('b', 'q', '1')], extra={'/v/conf.d/a.cfg': '[a]\nk = 1\n', '/v/conf.d/b.cfg': '[b]\nq = 2\n'})
    add('include_glob_no_conflict', '[include conf.d/*.cfg]\n', [S('c', 'q', '1')], extra={'/v/conf.d/a.cfg': '[a]\nk = 1\n'})
    add('include_empty_glob_ok', '[include none/*.cfg]\n[a]\nx = 1\n', [S('a', 'k', '1')])
    add('include_nested', '[include one.cfg]\n', [S('b', 'k', '1')], extra={'/v/one.cfg': '[include two.cfg]\n[a]\nx = 1\n', '/v/two.cfg': '[b]\nj = 2\n'})
    add('include_nested_conflict', '[include one.cfg]\n', [S('b', 'j', '1')], extra={'/v/one.cfg': '[include two.cfg]\n[a]\nx = 1\n', '/v/two.cfg': '[b]\nj = 2\n'})
    add('include_after_header_in_top_block_top_defines', '[include inc.cfg]\n[b]\nq = 4\n', [S('b', 'q', '1')], extra=inc)
    add('include_in_block_part_is_text', '[a]\nx = 1\n', [S('a', 'k', '[include inc.cfg]')], extra=inc)
    add('after_load_include_deleted', '[include inc.cfg]\n[a]\nx = 1\n', [S('a', 'k', '1')], extra=inc, after_load={'/v/inc.cfg': None})
    add('after_load_include_replaced_conflicting', '[include inc.cfg]\n[a]\nx = 1\n', [S('a', 'k', '1')], extra={'/v/inc.cfg': '[b]\nq = 2\n'},
        after_load={'/v/inc.cfg': '[a]\nk = 7\n'})
    add('after_load_include_broken', '[include inc.cfg]\n', [S('a', 'k', '1')], extra={'/v/inc.cfg': '[b]\nq = 2\n'},
        after_load={'/v/inc.cfg': 'no section header\n'})
    add('after_load_main_deleted', plain, [S('a', 'k', '1')], after_load={'/v/printer.cfg': None})
    add('after_load_main_deleted_noop', plain, [], after_load={'/v/printer.cfg': None})
    add('after_load_main_gets_second_header', plain, [S('a', 'k', '1')], after_load={'/v/printer.cfg': plain + blk('[x]\ny = 1\n') + blk('[z]\nw = 1\n')})
    add('after_load_main_gets_block', plain, [S('a', 'k', '1')], after_load={'/v/printer.cfg': plain + blk('[x]\ny = 1\n')})
    add('after_load_main_changed_top', plain, [S('extruder', 'nozzle_diameter', '0.6')], after_load={'/v/printer.cfg': '[extruder]\nnozzle_diameter = 0.5\n'})
    add('after_load_main_empty', plain, [S('a', 'k', '1')], after_load={'/v/printer.cfg': ''})
    add('after_load_main_is_broken', plain, [S('a', 'k', '1')], after_load={'/v/printer.cfg': 'x = 1\n[a]\n'})
    # remove and pending shapes
    add('pending_set_remove_is_noop', plain, [S('a', 'k', '1'), R('a')])
    add('pending_set_remove_set', plain, [S('a', 'k', '1'), R('a'), S('a', 'm', '2')])
    add('pending_set_remove_remove', plain, [S('a', 'k', '1'), R('a'), R('a')])
    add('pending_set_remove_other_missing', plain, [S('a', 'k', '1'), R('b')])
    add('pending_two_sections_remove_first', plain, [S('a', 'k', '1'), S('b', 'k', '2'), R('a')])
    add('pending_two_sections_remove_first_set_again', plain, [S('a', 'k', '1'), S('b', 'k', '2'), R('a'), S('a', 'k', '3')])
    add('pending_remove_default_noop', plain, [R('DEFAULT')])
    add('pending_remove_block_section_twice', '[a]\nx = 1\n' + blk('[a]\nk = 9\n\n[b]\nq = 1\n'), [R('a'), R('a')])
    add('pending_order_by_first_set', plain, [S('c', 'k', '1'), S('a', 'k', '2'), S('b', 'k', '3'), S('c', 'm', '4')])
    # names of the new files
    add('main_name_conf', plain, [S('a', 'k', '1')], main='/v/printer.conf')
    add('main_name_no_extension', plain, [S('a', 'k', '1')], main='/v/printer')
    add('main_name_nested_dir', plain, [S('a', 'k', '1')], main='/v/sub/dir/printer.cfg')
    add('main_name_dots', plain, [S('a', 'k', '1')], main='/v/a.b.cfg')
    add('main_name_cfg_bak', plain, [S('a', 'k', '1')], main='/v/printer.cfg.bak')
    add('main_name_upper_cfg', plain, [S('a', 'k', '1')], main='/v/PRINTER.CFG')
    add('main_name_dot_cfg_only', plain, [S('a', 'k', '1')], main='/v/.cfg')
    add('backup_name_already_exists', plain, [S('a', 'k', '1')], extra={'/v/printer-20260101_120000.cfg': 'old backup\n'})
    add('temp_name_already_exists', plain, [S('a', 'k', '1')], extra={'/v/printer_autosave.cfg': 'stale temp\n'})
    add('other_files_untouched', plain, [S('a', 'k', '1')], extra={'/v/other.cfg': '[o]\nz = 1\n', '/v/sub/x.txt': 'x\n'})
    add('main_with_crlf_top', '[a]\r\nx = 1\r\n', [S('a', 'k', '1')])
    add('main_with_lone_cr_top', '[a]\rx = 1\r', [S('a', 'k', '1')])
    add('top_with_unicode_comment', '# café ☃\n[a]\nx = 1\n', [S('a', 'k', '1')])
    add('top_with_tabs_indented_continuation', '[a]\nx = 1\n\t2\n', [S('a', 'x', '1')])
    # random sequences over small alphabets (deterministic)
    rnd = random.Random(16)
    tops = [plain, '[a]\nk = 1\nm = 2\n[b]\nq = 3\n', '[a]\nx = 1\n' + blk('[a]\nk = 9\n\n[c d]\nz = 1\n'), '[DEFAULT]\nk = 0\n[a]\nm = 1\n',
            '[include inc.cfg]\n[b]\nw = 1\n']
    secs = ['a', 'b', 'c d', 'extruder', 'DEFAULT']
    opts = ['k', 'm', 'Z', 'q', 'x']
    vals = [{'str': 'v'}, {'str': ''}, {'str': 'a\nb'}, {'int': '3'}, {'float': '0.25'}, {'float': '1e-05'}, {'bool': True}, {'str': ' sp '}]
    for n in range(60):
        ops = []
        for _ in range(rnd.randint(1, 6)):
            if rnd.random() < 0.25:
                ops.append(R(rnd.choice(secs)))
            else:
                ops.append({'op': 'set', 'section': rnd.choice(secs), 'option': rnd.choice(opts), 'value': rnd.choice(vals)})
        add('random', rnd.choice(tops), ops, extra=inc)
    return cases


def section_interp():
    """configparser.BasicInterpolation before_set / before_get (the real class, oracle_vars.py). Invented names only."""
    sys.path.insert(0, HERE)
    import oracle_vars
    cases = []

    def add(name, op, value, section=None, defaults=None):
        case = {'id': '%s_%d' % (name, len(cases)), 'op': op, 'value': value}
        if op == 'get':
            case['section'] = section or {}
            if defaults:
                case['defaults'] = defaults
        case['expect'] = oracle_vars.run_case(case)
        cases.append(case)

    for name, v in [('plain', 'abc'), ('empty', ''), ('single_percent', '100%'), ('double_percent', '100%%'), ('triple_percent', '%%%'),
                    ('four_percent', '%%%%'), ('reference', '%(a)s'), ('reference_wrong_end', '%(a)x'), ('reference_no_end', '%(a'),
                    ('reference_no_s', '%(a)'), ('reference_empty', '%()s'), ('lone_percent_end', 'x%'), ('percent_space', '% d'),
                    ('percent_newline', '%\n'), ('reference_then_percent', '%(a)s%'), ('reference_then_escape', '%(a)s%%'),
                    ('two_references', '%(a)s%(b)s'), ('escape_before_paren', '%%(a)s'), ('reference_extra_s', '%(a)ss'),
                    ('reference_space_name', '%(a b)s'), ('reference_newline_name', '%(a\nb)s'), ('reference_capital', '%(A)s'),
                    ('percent_inside_name', '%(%%a)s'), ('nested_paren', '%(a(b)s)s'), ('quote_value', "'50%'"), ('quote_value_ok', "'50%%'"),
                    ('unicode_reference', 'é%(a)s'), ('unicode_percent', 'é%é'), ('only_paren', '(a)s'), ('percent_paren_only', '%('),
                    ('percent_digit', '%1'), ('percent_s', '%s'), ('percent_d_paren', '%d(a)s')]:
        add('set_' + name, 'set', v)

    sec = {'a': 'one', 'b': 'two%%', 'c': '%(a)s-%(b)s', 'loop1': '%(loop2)s', 'loop2': '%(loop1)s', 'self': '%(self)s',
           'pct': '100%%', 'raw': '5%', 'bad': '%(missing)s', 'x1': '%(x2)s', 'x2': '%(x3)s', 'x3': '%(x4)s', 'x4': '%(x5)s',
           'x5': '%(x6)s', 'x6': '%(x7)s', 'x7': '%(x8)s', 'x8': '%(x9)s', 'x9': '%(x10)s', 'x10': 'end', 'y10': '%(x1)s',
           'nl': 'a\nb', 'emp': ''}
    for name, v in [('plain', 'abc'), ('empty', ''), ('escape', '100%%'), ('escape_run', '%%%%%%'), ('reference', '%(a)s'),
                    ('reference_twice', '%(a)s%(a)s'), ('reference_text', '<%(a)s>'), ('reference_capital', '%(A)s'),
                    ('reference_mixed_case', '%(aB)s'), ('nested', '%(c)s'), ('nested_with_escape', '%(b)s'), ('escape_then_reference', '%%%(a)s'),
                    ('loop', '%(loop1)s'), ('self_reference', '%(self)s'), ('missing', '%(missing)s'), ('missing_via_other', '%(bad)s'),
                    ('lone_percent', '%'), ('percent_x', '%x'), ('percent_paren', '%('), ('percent_paren_empty', '%()s'),
                    ('percent_no_s', '%(a)'), ('raw_percent_in_referenced', '%(raw)s'), ('escape_in_referenced', '%(pct)s'),
                    ('depth_chain_10', '%(x1)s'), ('depth_chain_via_y', '%(y10)s'), ('newline_in_name', '%(nl)s'), ('empty_referenced', '[%(emp)s]'),
                    ('reference_name_with_space', '%(a b)s'), ('lone_percent_after_reference', '%(a)s%'), ('only_escape', '%%'),
                    ('unicode_text', 'é%(a)s€'), ('percent_digit', '%1')]:
        add('get_' + name, 'get', v, sec)
    add('get_reference_into_default', 'get', '%(d)s', {'a': '1'}, {'d': 'dv'})
    add('get_section_overrides_default', 'get', '%(a)s', {'a': 'sec'}, {'a': 'dflt'})
    add('get_default_nested', 'get', '%(d)s', {'a': '1'}, {'d': '%(a)s!'})
    add('get_default_raw_percent', 'get', '%(d)s', {}, {'d': '5%'})
    add('get_depth_chain_9', 'get', '%(x2)s', sec)
    add('get_two_loop_via_values', 'get', 'q%(loop2)s', sec)
    assert len(cases) >= 40
    return cases


def section_vars():
    """save_variables.py: loadVariables (op read) and cmd_SAVE_VARIABLE (op save) of the real SaveVariables (oracle_vars.py)."""
    sys.path.insert(0, HERE)
    import oracle_vars
    cases = []

    def read(name, text):
        case = {'id': 'read_%s_%d' % (name, len(cases)), 'op': 'read', 'text': text}
        case['expect'] = oracle_vars.run_case(case)
        cases.append(case)

    def save(name, current, varname, value):
        case = {'id': 'save_%s_%d' % (name, len(cases)), 'op': 'save', 'current': [list(c) for c in current], 'name': varname, 'value': value}
        case['expect'] = oracle_vars.run_case(case)
        cases.append(case)

    V = '[Variables]\n'
    # --- read ---
    read('empty_text', '')
    read('only_newline', '\n')
    read('no_section', '# nothing\n')
    read('other_section_only', '[Other]\na = 1\n')
    read('section_name_case_differs', '[variables]\na = 1\n')
    read('section_name_with_spaces', '[ Variables ]\na = 1\n')
    read('empty_section', V)
    read('one_int', V + 'a = 1\n')
    read('several', V + 'a = 1\nb = \'two\'\nc = [1, 2]\nd = {\'k\': 3}\ne = (1, 2)\nf = None\ng = True\nh = -4\ni = 2.5\n')
    read('colon_delimiter', V + 'a: 7\nb:8\n')
    read('upper_case_key_lowered', V + 'MixedName = 5\n')
    read('duplicate_key', V + 'a = 1\na = 2\n')
    read('duplicate_key_case', V + 'a = 1\nA = 2\n')
    read('duplicate_key_in_other_section_ok', '[Other]\na = 1\n' + V + 'a = 2\n')
    read('duplicate_key_in_other_section_fails', '[Other]\nq = 1\nq = 2\n' + V + 'a = 2\n')
    read('duplicate_section', V + 'a = 1\n' + V + 'b = 2\n')
    read('duplicate_other_section', '[Other]\nq = 1\n[Other]\nq = 2\n' + V + 'a = 1\n')
    read('duplicate_default_section_ok', '[DEFAULT]\nd = 1\n' + V + 'a = 2\n[DEFAULT]\ne = 3\n')
    read('duplicate_default_option_in_one_default', '[DEFAULT]\nd = 1\nd = 2\n' + V + 'a = 2\n')
    read('duplicate_default_option_across_defaults', '[DEFAULT]\nd = 1\n' + V + 'a = 2\n[DEFAULT]\nd = 3\n')
    read('default_only_visible_in_items', '[DEFAULT]\nd = 9\n' + V + 'a = 1\n')
    read('default_after_section', V + 'a = 1\n[DEFAULT]\nd = 9\n')
    read('default_overridden_by_section', '[DEFAULT]\na = 9\nz = 8\n' + V + 'a = 1\nb = 2\n')
    read('default_without_variables_section', '[DEFAULT]\nd = 9\n')
    read('comment_hash_full_line', V + '# note\na = 1\n')
    read('comment_semicolon_full_line', V + '; note\na = 1\n')
    read('comment_indented_full_line', V + 'a = 1\n   # note\nb = 2\n')
    read('inline_semicolon_stays_in_value', V + 'a = 1 ; x\n')
    read('inline_hash_stays_in_value', V + 'a = 1 # x\n')
    read('inline_hash_inside_string_ok', V + "a = 'x # y'\n")
    read('value_not_a_literal', V + 'a = abc\n')
    read('value_expression_not_literal', V + 'a = 1+1\n')
    read('value_empty', V + 'a =\n')
    read('value_whitespace_only', V + 'a =    \n')
    read('value_list', V + 'a = [1, [2, 3], {}]\n')
    read('value_dict', V + "a = {'x': [1], 2: 'y', None: 3, True: 4}\n")
    read('value_tuple', V + 'a = (1,)\nb = ()\n')
    read('value_negative_number', V + 'a = -5\nb = -2.5\nc = +3\n')
    read('value_none_true_false', V + 'a = None\nb = True\nc = False\n')
    read('value_floats', V + 'a = 1e3\nb = .5\nc = 1.\nd = 1e100\ne = 0.1\nf = -0.0\n')
    read('value_string_escapes', V + "a = 'tab\\there'\nb = \"q\\\"uote\"\nc = 'it\\'s'\n")
    read('value_string_unicode', V + "a = 'café €'\n")
    read('value_string_percent_escape', V + "a = '100%%'\n")
    read('value_string_lone_percent_fails', V + "a = '100%'\n")
    read('value_reference_to_other_option', V + "a = 5\nb = '%(a)s'\n")
    read('value_reference_nested', V + "a = 5\nb = %(a)s\nc = [%(b)s, %(a)s]\n")
    read('value_reference_missing_fails', V + "a = '%(nope)s'\n")
    read('value_reference_capital_name', V + "a = 5\nb = %(A)s\n")
    read('value_reference_loop_fails', V + "a = %(b)s\nb = %(a)s\n")
    read('value_reference_into_default', '[DEFAULT]\nd = 4\n' + V + 'a = %(d)s\n')
    read('value_reference_to_default_with_percent', '[DEFAULT]\nd = %%\n' + V + "a = '%(d)s'\n")
    read('value_multiline_list', V + 'a = [1,\n  2,\n  3]\n')
    read('value_multiline_string_join', V + "a = ('x'\n  'y')\n")
    read('value_continuation_with_blank_line', V + 'a = [1,\n\n  2]\nb = 3\n')
    read('value_trailing_spaces', V + 'a = 1   \n')
    read('option_without_delimiter', V + 'a\n')
    read('option_with_empty_name', V + ' = 5\n')
    read('line_before_any_section', 'a = 1\n' + V)
    read('junk_line_after_ok_lines', V + 'a = 1\nthis is junk\nb = 2\n')
    read('two_junk_lines', V + 'junk one\nb = 2\njunk two\n')
    read('crlf_line_ends', '[Variables]\r\na = 1\r\nb = [1,\r\n  2]\r\n')
    read('lone_cr_line_ends', '[Variables]\ra = 1\rb = 2\r')
    read('cr_inside_value_splits_line', V + 'a = 1\rjunk\n')
    read('no_final_newline', V + 'a = 1')
    read('utf8_bom_first_line', '﻿' + V + 'a = 1\n')
    read('invalid_utf8', {'hex': '5b5661726961626c65735d0a61203d2027ff270a'})
    read('invalid_utf8_in_other_section', {'hex': '5b4f746865725d0a78203d20ff0a5b5661726961626c65735d0a61203d20310a'})
    read('header_with_trailing_text', V.rstrip('\n') + ' x\na = 1\n')
    read('header_in_bracket_name', '[Variables]]\na = 1\n')
    read('long_names', V + ('n' * 200) + ' = 1\n')
    read('key_with_spaces', V + 'my var = 1\n')
    read('key_with_percent', V + '%k = 1\n')
    read('same_name_in_default_and_section_order', '[DEFAULT]\nb = 1\nc = 2\n' + V + 'a = 0\nc = 9\n')
    read('delimiter_in_value', V + "a = 'x=y:z'\n")
    read('colon_before_equals', V + 'a:b = 1\n')
    read('tab_indented_option_line', V + '\ta = 1\n')
    read('indented_first_option', V + '  a = 1\nb = 2\n')

    # --- save ---
    save('new_name_int', [], 'a', '1')
    save('new_name_str', [], 'name', "'text'")
    save('replace_existing', [('a', '1'), ('b', '2')], 'a', '3')
    save('add_to_existing', [('a', '1')], 'b', '2')
    save('list_value', [], 'l', '[1, 2, 3]')
    save('dict_value', [], 'd', "{'k': [1, 2], 'j': None}")
    save('tuple_value', [], 't', '(1, 2)')
    save('tuple_single', [], 't', '(1,)')
    save('empty_containers', [('l', '[]'), ('d', '{}'), ('t', '()')], 'x', '0')
    save('string_with_quotes', [], 's', '"it\'s"')
    save('string_with_both_quotes', [], 's', '\'say "hi" it\\\'s\'')
    save('string_unicode', [], 's', "'café €'")
    save('string_control_char', [], 's', "'a\\x01b'")
    save('string_newline_escape', [], 's', "'a\\nb'")
    save('string_backslash', [], 's', "'a\\\\b'")
    save('float_simple', [], 'f', '0.1')
    save('float_exponent', [], 'f', '1e100')
    save('float_small', [], 'f', '1e-7')
    save('float_negative_zero', [], 'f', '-0.0')
    save('float_integer_valued', [], 'f', '3.0')
    save('bool_true', [], 'b', 'True')
    save('bool_false', [], 'b', 'False')
    save('none_value', [], 'n', 'None')
    save('negative_int', [], 'n', '-12')
    save('int_value_with_plus', [], 'n', '+3')
    save('percent_single_is_set_value_error', [], 'a', "'100%'")
    save('percent_single_in_list_is_set_value_error', [], 'a', "['50%']")
    save('percent_single_in_dict_is_set_value_error', [], 'a', "{'k': '5%'}")
    save('percent_double_changes_on_reload', [], 'a', "'100%%'")
    save('percent_quad_changes_on_reload', [], 'a', "'a%%%%b'")
    save('percent_triple_is_set_value_error', [], 'a', "'a%%%b'")
    save('percent_in_existing_value_blocks_every_save', [('p', "'7%'")], 'a', '1')
    save('percent_escaped_in_existing_value_survives', [('p', "'7%%'")], 'a', '1')
    save('reference_without_target_fails_reload', [], 'a', "'%(x)s'")
    save('reference_with_target_resolves', [('x', '5')], 'a', "'%(x)s'")
    save('reference_with_target_resolves_string', [('x', "'v'")], 'a', "'<%(x)s>'")
    save('reference_to_itself_fails_reload', [], 'a', "'%(a)s'")
    save('reference_capital_to_lowercase_target', [('x', '5')], 'a', "'%(X)s'")
    save('reference_then_lone_percent_is_set_value_error', [('x', '5')], 'a', "'%(x)s%'")
    save('reference_and_escape', [('x', '5')], 'a', "'%(x)s%%'")
    save('reference_unterminated_is_set_value_error', [], 'a', "'%(x'")
    save('reference_in_list_resolves', [('x', '1')], 'a', "['%(x)s', '%%']")
    save('uppercase_name_new', [], 'Foo', '1')
    save('uppercase_name_collides_with_old_lowercase', [('foo', '1')], 'Foo', '2')
    save('uppercase_name_collides_other_way', [('Foo', '1')], 'foo', '2')
    save('uppercase_both_ways', [('FOO', '1'), ('foo', '2')], 'Foo', '3')
    save('sorted_by_byte_order', [('B', '1'), ('a', '2'), ('_x', '3')], 'C', '4')
    save('sorted_digits_and_underscore', [('b2', '1'), ('b10', '2'), ('b_1', '3')], 'b1', '4')
    save('many_existing', [('v%d' % i, str(i)) for i in range(12)], 'v5', '55')
    save('value_text_empty', [], 'a', '')
    save('value_text_spaces', [], 'a', '   ')
    save('value_text_abc', [], 'a', 'abc')
    save('value_text_incomplete_expression', [], 'a', '1+')
    save('value_text_unclosed_list', [], 'a', '[1, 2')
    save('value_text_call', [], 'a', 'print(1)')
    save('value_text_name_none_lowercase', [], 'a', 'none')
    save('value_text_assignment', [], 'a', 'x=1')
    save('value_text_expression_sum', [], 'a', '1 + 2')
    save('value_text_string_concat', [], 'a', "'a' 'b'")
    save('value_text_trailing_newline', [], 'a', '1\n')
    save('value_text_trailing_spaces', [], 'a', '1  ')
    save('value_text_negative_float', [], 'a', '-1.5e-3')
    save('value_text_nested', [], 'a', "[[1, (2, 3)], {'k': {'j': [None, True]}}]")
    save('name_with_space', [], 'my var', '1')
    save('name_with_equals', [], 'a=b', '1')
    save('name_with_colon', [], 'a:b', '1')
    save('name_empty', [], '', '1')
    save('name_leading_space', [], ' a', '1')
    save('name_trailing_space', [], 'a ', '1')
    save('name_starts_with_hash', [], '#a', '1')
    save('name_starts_with_semicolon', [], ';a', '1')
    save('name_with_hash_inside', [], 'a#b', '1')
    save('name_with_newline', [], 'a\nb', '1')
    save('name_bracket', [], '[a]', '1')
    save('name_with_percent', [], 'a%b', '1')
    save('name_digits', [], '123', '1')
    save('name_default_section_word', [], 'DEFAULT', '1')
    save('name_variables_word', [], 'Variables', '1')
    save('existing_name_leading_space_blocks_reload', [(' a', '1')], 'b', '2')
    save('large_list', [], 'l', '[' + ', '.join(str(i) for i in range(60)) + ']')
    save('long_string_value', [], 's', repr('x' * 300))
    assert len(cases) >= 90
    return cases


SECTIONS = {'pyrules': section_pyrules, 'paths': section_paths, 'fnmatch': section_fnmatch, 'glob': section_glob, 'wrapper': section_wrapper,
            'pins': section_pins, 'board_pins': section_board_pins, 'crc32': section_crc32, 'specs': section_specs, 'save': section_save,
            'interp': section_interp, 'vars': section_vars, 'canon': section_canon}
FILE_SECTIONS = {'pack': files_pack}  # sections that write several files (binary allowed)


def render(section):
    lines = [HEADER]
    for case in SECTIONS[section]():
        lines.append(json.dumps(case, ensure_ascii=True, separators=(',', ':')) + '\n')
    return ''.join(lines).encode('ascii')


def rel(section):
    return 'vectors/unit/%s.jsonl' % section


def outputs(section):
    """[(path relative to host/test/cfg, bytes)] of a section."""
    if section in FILE_SECTIONS:
        return FILE_SECTIONS[section]()
    return [(rel(section), render(section))]


def read_manifest():
    try:
        with open(MANIFEST, encoding='utf-8') as f:
            first = f.readline()
            rows = [l for l in f.read().splitlines() if l.strip()]
    except OSError:
        return None, []
    return first.strip(), rows


def cmd_update(section):
    if platform.python_version() != PYVER:
        sys.exit('python %s != %s' % (platform.python_version(), PYVER))
    outs = outputs(section)
    _, rows = read_manifest()
    names = [n for n, _ in outs]
    rows = [r for r in rows if r.split(None, 1)[1].strip() not in names]
    for name, data in outs:
        path = os.path.join(CFG, name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'wb') as f:
            f.write(data)
        rows.append('%s  %s' % (hashlib.sha256(data).hexdigest(), name))
    rows.sort(key=lambda r: r.split(None, 1)[1])
    with open(MANIFEST, 'w', encoding='utf-8') as f:
        f.write(HEADER + ''.join(r + '\n' for r in rows))
    if section in FILE_SECTIONS:
        print('%s: %d files, %d bytes' % (section, len(outs), sum(len(d) for _, d in outs)))
    else:
        print('%s: %d cases' % (section, outs[0][1].count(b'\n') - 1))


def cmd_check(sections):
    found = platform.python_version()
    first, rows = read_manifest()
    mv = first[len('# python '):] if first and first.startswith('# python ') else None
    if mv != found:
        sys.exit('python %s != %s' % (found, mv))
    listed = {r.split(None, 1)[1].strip(): r.split(None, 1)[0] for r in rows}
    for s in sections:
        for name, data in outputs(s):
            try:
                with open(os.path.join(CFG, name), 'rb') as f:
                    disk = f.read()
            except OSError:
                sys.exit('%s: file missing' % name)
            if disk != data:
                sys.exit('%s: differs from disk' % name)
            if listed.get(name) != hashlib.sha256(data).hexdigest():
                sys.exit('%s: differs from unit.sha256' % name)
            if s in FILE_SECTIONS:
                print('ok: %s %d bytes' % (name, len(data)))
            else:
                print('ok: %s %d cases' % (s, data.count(b'\n') - 1))


def cmd_interp_diff(section):
    """Design G2 check against a second CPython: the ids of `section` whose result differs from the vectors on disk (exit 0 either way)."""
    if section in FILE_SECTIONS:
        print('%s: file section, skipped' % section)
        return
    with open(os.path.join(CFG, rel(section)), encoding='ascii') as f:
        old = {c['id']: c for c in (json.loads(l) for l in f if l.strip() and l[0] != '#')}
    diff = [c['id'] for c in SECTIONS[section]() if c['id'] not in old or old[c['id']]['expect'] != c['expect']]
    print('%s: python %s, %d cases, differing: %d' % (section, platform.python_version(), len(old), len(diff)))
    for i in diff:
        print('  ' + i)


ALL = sorted(list(SECTIONS) + list(FILE_SECTIONS))

if __name__ == '__main__':
    a = sys.argv[1:]
    if len(a) == 2 and a[0] == '--update' and a[1] in ALL:
        cmd_update(a[1])
    elif len(a) == 2 and a[0] == '--interp-diff' and a[1] in ALL:
        cmd_interp_diff(a[1])
    elif a and a[0] == '--check' and len(a) <= 2 and (len(a) == 1 or a[1] in ALL):
        cmd_check([a[1]] if len(a) == 2 else ALL)
    else:
        sys.exit('usage: gen_unit_vectors.py --update <section> | --check [section] | --interp-diff <section>; sections: ' + ', '.join(ALL))
