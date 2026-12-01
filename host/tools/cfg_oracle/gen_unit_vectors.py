# SPDX-License-Identifier: GPL-3.0-only
"""Unit vectors for the ph_cfg library, one section per task (invented inputs only; expected values come from the real
Python functions: str.strip, re, bytes.decode, repr, str.lower). Stdlib only.

    python3 -I -X utf8 gen_unit_vectors.py --update <section>
    python3 -I -X utf8 gen_unit_vectors.py --check [section]

Files: host/test/cfg/vectors/unit/<section>.jsonl, first line '# python 3.12.3'; manifest host/test/cfg/vectors/unit.sha256
(first line '# python 3.12.3', then '<sha256>  vectors/unit/<section>.jsonl'); --update rewrites only its section's line.
Case format: {"id", "op", "in", "expect"}; bytes that are not UTF-8 text are given as hex strings."""
import hashlib, json, os, platform, re, sys

PYVER = '3.12.3'
HERE = os.path.dirname(os.path.abspath(__file__))
HOST = os.path.dirname(os.path.dirname(HERE))
UNIT = os.path.join(HOST, 'test', 'cfg', 'vectors', 'unit')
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


SECTIONS = {'pyrules': section_pyrules, 'paths': section_paths, 'fnmatch': section_fnmatch, 'glob': section_glob}


def render(section):
    lines = [HEADER]
    for case in SECTIONS[section]():
        lines.append(json.dumps(case, ensure_ascii=True, separators=(',', ':')) + '\n')
    return ''.join(lines).encode('ascii')


def rel(section):
    return 'vectors/unit/%s.jsonl' % section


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
    data = render(section)
    os.makedirs(UNIT, exist_ok=True)
    with open(os.path.join(UNIT, section + '.jsonl'), 'wb') as f:
        f.write(data)
    _, rows = read_manifest()
    rows = [r for r in rows if r.split(None, 1)[1].strip() != rel(section)]
    rows.append('%s  %s' % (hashlib.sha256(data).hexdigest(), rel(section)))
    rows.sort(key=lambda r: r.split(None, 1)[1])
    with open(MANIFEST, 'w', encoding='utf-8') as f:
        f.write(HEADER + ''.join(r + '\n' for r in rows))
    print('%s: %d cases' % (section, data.count(b'\n') - 1))


def cmd_check(sections):
    found = platform.python_version()
    first, rows = read_manifest()
    mv = first[len('# python '):] if first and first.startswith('# python ') else None
    if mv != found:
        sys.exit('python %s != %s' % (found, mv))
    listed = {r.split(None, 1)[1].strip(): r.split(None, 1)[0] for r in rows}
    for s in sections:
        data = render(s)
        try:
            with open(os.path.join(UNIT, s + '.jsonl'), 'rb') as f:
                disk = f.read()
        except OSError:
            sys.exit('%s: file missing' % s)
        if disk != data:
            sys.exit('%s: differs from disk' % s)
        if listed.get(rel(s)) != hashlib.sha256(data).hexdigest():
            sys.exit('%s: differs from unit.sha256' % s)
        print('ok: %s %d cases' % (s, data.count(b'\n') - 1))


if __name__ == '__main__':
    a = sys.argv[1:]
    if len(a) == 2 and a[0] == '--update' and a[1] in SECTIONS:
        cmd_update(a[1])
    elif a and a[0] == '--check' and len(a) <= 2 and (len(a) == 1 or a[1] in SECTIONS):
        cmd_check([a[1]] if len(a) == 2 else sorted(SECTIONS))
    else:
        sys.exit('usage: gen_unit_vectors.py --update <section> | --check [section]; sections: ' + ', '.join(sorted(SECTIONS)))
