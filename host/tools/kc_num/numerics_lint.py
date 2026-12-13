#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Guard 5.11-7: every numeric site of the owner-path Klipper modules is listed in numerics_sites.txt.

    numerics_lint.py [--klipper DIR] [--sites FILE]            check (the default): last line `numerics_lint: ok (<n> sites)`, exit 0;
                                                               `numerics_lint: UNLISTED <file>:<line> <expr>`, `... STALE <file>:<line>` or
                                                               `... STALE <file>:<line> kinds`, exit 1
    numerics_lint.py --list [--klipper DIR] [--sites FILE]     print the header of FILE and one candidate row (six columns) per site line of its modules
    numerics_lint.py --modules --owner-cfg DIR [--klipper DIR] print the one header line `# modules: <tokens>` (owner path, see modules())
    numerics_lint.py --self-test [--klipper DIR]               checks of the committed table, the scanner and the header rule

It runs on the cluster only (gate stage `paths`, contract amendment 45; `jogelab-py.sh` or `kc_noble.sh`), never on the 2-core laptop.
Needs Python >= 3.12 (f-string tokens).

Table `numerics_sites.txt` (format v2, contract 9 T0.6): a header line `# modules: <tokens>` and one tab-separated row per source line
that holds a site:
    <file>:<line> TAB <kind> TAB <source text> TAB <rule> TAB <owner> TAB <kinds>
kinds is every kind of the line, comma-joined in KINDS + ('mathfn',) order; kind (column 2) is its first element. rule is the
comma-joined rules of the kinds in the same order (the pynum function that ports each, or `none`); a one-kind row has one rule, and a
`mathfn` row whose call sites are ported names the ported functions (`py_tan,py_acos`). owner is `yes|no` (the site runs on the owner's
path). The source text is the line with its comment cut off and its indentation stripped.
A row whose line no longer has that text is STALE; a row whose text is unchanged but whose line now holds another kind set is
`STALE <file>:<line> kinds`; a line that holds a site and has no row is UNLISTED. A module name that resolves
to a symlink leaving the Klipper tree (a RatOS extension) is the token `external:<name>`: neither scanned nor listed, no source text
of it is ever read into this file (Global Constraints, contract rule 4).
"""
import glob
import io
import keyword
import os
import subprocess
import sys
import tempfile
import tokenize

KINDS = ('pow2', 'pow3', 'pow', 'sum', 'round', 'log', 'exp', 'mathpow', 'sqrt', 'floordiv', 'mod', 'int', 'sorted', 'random')
RULES = {'pow2': 'py_pow2', 'pow3': 'py_pow', 'pow': 'py_pow', 'sum': 'py_sum', 'round': 'py_round', 'log': 'py_log', 'exp': 'py_exp',
         'mathpow': 'py_math_pow', 'sqrt': 'py_sqrt', 'floordiv': 'py_floordiv', 'mod': 'py_mod', 'int': 'py_int', 'sorted': 'none',
         'random': 'none'}
BASE = ('toolhead.py', 'gcode.py', 'mcu.py', 'stepper.py', 'kinematics/cartesian.py', 'kinematics/extruder.py')
# the R4 kit and the laptop copy of the same pinned source (the latter is visible on the cluster only through jogelab-py.sh --also)
TREE_FALLBACKS = ('/shared/home/hpc/ratos-esp/s2u/klipper/klippy', '/home/joseph/klipper-esp32-full/stage2-groundwork/klipper-src/klippy')
LOAD_CALLS = ('load_object', 'load_config', 'load_config_prefix')
MATH_KINDS = {'log': 'log', 'exp': 'exp', 'pow': 'mathpow', 'sqrt': 'sqrt'}
HEADER = '# modules:'
TABLE = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'numerics_sites.txt')


class Fatal(Exception):
    """exit code 2 with a message"""


# ---------------------------------------------------------------------------------------------------------------- scanning

def read_source(path):
    with open(path, encoding='utf-8', errors='replace', newline=None) as f:
        return f.read()


def scan_source(src, name='<src>'):
    """-> (texts, sites, imports, extra): texts[i] is line i+1 without its comment, stripped; sites[lineno] = kind (the first of the
    line's kinds); imports = module names named by import statements and by load_object/load_config calls with a string literal second
    argument; extra = {"dynamic": a load call has a second argument that is not a string literal, "displays": the strings of list/tuple
    displays that hold two or more plain string literals and nothing else, "cfgs": the plain string literals that end in .cfg,
    "kinds": {lineno: [every kind of the line, in KINDS + ('mathfn',) order]}}."""
    lines = src.split('\n')
    texts = [ln.rstrip('\r') for ln in lines]
    toks = []
    try:
        for tok in tokenize.generate_tokens(io.StringIO(src).readline):
            if tok.type == tokenize.COMMENT:
                row, col = tok.start
                texts[row - 1] = texts[row - 1][:col]
            elif tok.type in (tokenize.NL, tokenize.NEWLINE, tokenize.INDENT, tokenize.DEDENT, tokenize.ENDMARKER,
                              tokenize.FSTRING_START, tokenize.FSTRING_MIDDLE):
                if tok.type == tokenize.NEWLINE:
                    toks.append(tok)
            else:
                toks.append(tok)
    except (tokenize.TokenError, SyntaxError) as e:
        raise Fatal('cannot tokenize %s: %s' % (name, e))
    texts = [t.replace('\t', '    ').strip() for t in texts]
    found = {}
    imports = []
    extra = {'dynamic': False, 'displays': [], 'cfgs': [], 'kinds': {}}
    n = len(toks)

    def at(i):
        return toks[i] if 0 <= i < n else None

    def add(lineno, kind):
        found.setdefault(lineno, set()).add(kind)

    for i, t in enumerate(toks):
        s, p, nx = t.string, at(i - 1), at(i + 1)
        ps = p.string if p is not None else ''
        if t.type == tokenize.OP:
            if s in ('**', '**='):
                operand = p is not None and (p.type in (tokenize.NUMBER, tokenize.STRING, tokenize.FSTRING_END)
                                             or ps in (')', ']', '}')
                                             or (p.type == tokenize.NAME and (not keyword.iskeyword(ps) or ps in ('True', 'False', 'None'))))
                if operand:
                    ex = nx.string if (nx is not None and nx.type == tokenize.NUMBER) else ''
                    add(t.start[0], 'pow2' if ex in ('2', '2.', '2.0') else 'pow3' if ex in ('3', '3.', '3.0') else 'pow')
            elif s in ('//', '//='):
                add(t.start[0], 'floordiv')
            elif s in ('%', '%='):
                add(t.start[0], 'mod')
            elif s == '[' or (s == '(' and not (p is not None and (p.string in (')', ']') or (p.type == tokenize.NAME and not keyword.iskeyword(ps))))):
                els = string_display(toks, i)
                if els is not None:
                    extra['displays'].extend(els)
        elif t.type == tokenize.STRING:
            try:
                if eval_literal(s).endswith('.cfg'):
                    extra['cfgs'].append(eval_literal(s))
            except ValueError:
                pass
        elif t.type == tokenize.NAME:
            stmt_start = p is None or p.type == tokenize.NEWLINE or ps == ';'
            if s in ('sum', 'round', 'pow', 'int', 'sorted') and nx is not None and nx.string == '(' and ps not in ('.', 'def', 'class'):
                add(t.start[0], s)
            elif s == 'math' and ps != '.' and nx is not None and nx.string == '.' and at(i + 2) is not None and at(i + 2).type == tokenize.NAME:
                add(t.start[0], MATH_KINDS.get(at(i + 2).string, 'mathfn'))
            if 'random' in s:
                add(t.start[0], 'random')
            if s in LOAD_CALLS and nx is not None and nx.string == '(':
                depth, j, arg = 0, i + 2, 0
                while j < n and arg < 1:
                    u = toks[j].string
                    if toks[j].type == tokenize.OP:
                        if u in '([{':
                            depth += 1
                        elif u in ')]}':
                            if depth == 0:
                                break
                            depth -= 1
                        elif u == ',' and depth == 0:
                            arg += 1
                    j += 1
                lit, after = at(j), at(j + 1)
                if arg == 1 and lit is not None and lit.type == tokenize.STRING and after is not None and after.string in (',', ')'):
                    try:
                        val = eval_literal(lit.string)
                    except ValueError:
                        val = None
                    if val:
                        imports.append(val)
                elif arg == 1:
                    extra['dynamic'] = True
            elif stmt_start and s == 'import':
                imports.extend(import_names(toks, i + 1))
            elif stmt_start and s == 'from':
                j = i + 1
                mod = ''
                while j < n and toks[j].string != 'import' and toks[j].type != tokenize.NEWLINE:
                    mod += toks[j].string
                    j += 1
                if j < n and toks[j].string == 'import':
                    if mod.strip('.'):
                        imports.append(mod.lstrip('.'))
                    else:
                        imports.extend(import_names(toks, j + 1))
    sites = {}
    for lineno, kinds in found.items():
        extra['kinds'][lineno] = [k for k in KINDS + ('mathfn',) if k in kinds]
        sites[lineno] = extra['kinds'][lineno][0]
    return texts, sites, imports, extra


def string_display(toks, i):
    """the strings of the list or tuple display opened by toks[i] when it holds two or more plain string literals, commas and nothing
    else (a trailing comma is fine), else None"""
    close = {'[': ']', '(': ')'}[toks[i].string]
    els, j = [], i + 1
    while j < len(toks) and toks[j].type == tokenize.STRING:
        try:
            els.append(eval_literal(toks[j].string))
        except ValueError:
            return None
        j += 1
        if j < len(toks) and toks[j].string == ',':
            j += 1
        else:
            break
    if len(els) >= 2 and j < len(toks) and toks[j].string == close:
        return els
    return None


def eval_literal(s):
    """the value of a plain (non-f, non-bytes) string literal token, else ValueError"""
    if not s or s[0] not in '\'"':
        raise ValueError(s)
    q = s[:3] if s[:3] in ('"""', "'''") else s[0]
    return s[len(q):-len(q)]


def import_names(toks, j):
    """names after `import` up to the end of the statement: `a, b.c as d` -> a, b.c (the dotted name, not the alias)"""
    names, cur, skip = [], '', False
    while j < len(toks) and toks[j].type != tokenize.NEWLINE and toks[j].string != ';':
        u = toks[j]
        if u.string == 'as':
            skip = True
        elif u.string == ',':
            if cur:
                names.append(cur)
            cur, skip = '', False
        elif u.type == tokenize.NAME and not skip:
            cur += u.string
        elif u.string == '.' and not skip:
            cur += '.'
        j += 1
    if cur:
        names.append(cur)
    return names


# ---------------------------------------------------------------------------------------------------------------- tree and header

def is_tree(d):
    return bool(d) and os.path.isfile(os.path.join(d, 'toolhead.py'))


def find_tree(flag):
    if flag is not None:
        if is_tree(flag):
            return flag
        raise Fatal('no Klipper tree found')
    kc_inputs = os.environ.get('KC_INPUTS')
    cands = [os.environ.get('KC_KLIPPER'), os.path.join(kc_inputs, 'klipper', 'klippy') if kc_inputs else None] + list(TREE_FALLBACKS)
    for d in cands:
        if is_tree(d):
            return d
    raise Fatal('no Klipper tree found')


def resolve(tree, name):
    """a module name -> ('path', relpath) | ('external', name) | None (no such file); the first existing of <n>.py, extras/<n>.py,
    kinematics/<n>.py. A symlink that leaves the tree is external (lexists: a dangling link is external too, so the answer does not
    depend on where the tree is)."""
    base = name.replace('.', '/')
    root = os.path.realpath(tree)
    for rel in (base + '.py', 'extras/' + base + '.py', 'kinematics/' + base + '.py'):
        p = os.path.join(tree, rel)
        if os.path.lexists(p):
            return classify_path(tree, root, rel, name)
    return None


def classify_path(tree, root, rel, name):
    p = os.path.join(tree, rel)
    real = os.path.realpath(p)
    if real.startswith(root + os.sep):
        return ('path', rel) if os.path.isfile(real) else None
    return ('external', name)


def config_sections(cfg, alt=None, seen=None):
    """section names of a Klipper config file and, recursively, of the files its [include <glob>] lines name (globs relative to the
    including file). At run time the Configurator's `RatOS` directory next to printer.cfg is a symlink to the RatOS configuration tree;
    the copy in $KC_INPUTS/owner has no such link, so an include whose first component is `RatOS` and that matches nothing there is
    retried below ALT (the sibling directory ratos-configuration of the owner directory, contract section 7.3)."""
    seen = set() if seen is None else seen
    real = os.path.realpath(cfg)
    if real in seen or not os.path.isfile(cfg):
        return []
    seen.add(real)
    out = []
    for line in read_source(cfg).split('\n'):
        if not line.startswith('['):
            continue
        end = line.find(']')
        if end < 0:
            continue
        name = line[1:end].strip()
        if name.split(None, 1)[:1] == ['include']:
            pat = name[len('include'):].strip()
            found = sorted(glob.glob(os.path.join(os.path.dirname(cfg), pat)))
            parts = pat.split('/')
            if not found and alt and parts[0] == 'RatOS':
                found = sorted(glob.glob(os.path.join(alt, *parts[1:])))
            for f in found:
                out.extend(config_sections(f, alt, seen))
        elif name:
            out.append(name)
    return out


def modules(tree, owner_dir):
    """the header line: the six base paths, then the resolved paths sorted bytewise, then the external: tokens sorted.

    Beyond the literal calls and imports of the contract rule, two lexical rules follow what the pinned tree loads at run time with no
    literal in the call (needed for homing, thermistor and the other default modules): in a scanned module that has a load call whose
    second argument is not a string literal (Toolhead's list of default modules), the strings of its list and tuple displays name
    modules; and a string literal naming a .cfg file next to the module (extras/temperature_sensors.cfg, read by heaters.py) makes
    the first words of that file's section names candidates like the owner's sections."""
    cfg = os.path.join(owner_dir, 'printer.cfg')
    if not os.path.isfile(cfg):
        raise Fatal('no owner config in %s' % owner_dir)
    root = os.path.realpath(tree)
    paths, ext, queue = list(BASE), set(), list(BASE)
    alt = os.path.join(os.path.dirname(os.path.realpath(owner_dir)), 'ratos-configuration')

    def take(res):
        if res is None:
            return
        if res[0] == 'external':
            ext.add('external:' + res[1])
        elif res[1] not in paths:
            paths.append(res[1])
            queue.append(res[1])

    def candidates(sections):
        for sec in sections:
            w = sec.split()[0]
            rel = 'extras/' + w + '.py'
            if os.path.lexists(os.path.join(tree, rel)):
                take(classify_path(tree, root, rel, w))

    candidates(config_sections(cfg, alt))
    while queue:
        rel = queue.pop(0)
        p = os.path.join(tree, rel)
        if not os.path.isfile(p):
            continue
        _, _, imports, extra = scan_source(read_source(p), rel)
        for name in imports + (extra['displays'] if extra['dynamic'] else []):
            take(resolve(tree, name))
        for c in extra['cfgs']:
            f = os.path.join(os.path.dirname(p), c)
            if os.path.isfile(f):
                candidates(config_sections(f))
    rest = sorted(set(paths) - set(BASE))
    return HEADER + ' ' + ' '.join(list(BASE) + rest + sorted(ext))
    return HEADER + ' ' + ' '.join(list(BASE) + rest + sorted(ext))


# ---------------------------------------------------------------------------------------------------------------- table

def load_table(path):
    """-> (header tokens, [row fields]) of a sites file"""
    try:
        text = read_source(path)
    except OSError as e:
        raise Fatal('cannot read %s: %s' % (path, e))
    tokens, rows = None, []
    for no, line in enumerate(text.split('\n'), 1):
        if not line:
            continue
        if line.startswith(HEADER):
            if tokens is not None:
                raise Fatal('%s:%d: second header line' % (path, no))
            tokens = line[len(HEADER):].split()
        elif line.startswith('#'):
            continue
        else:
            f = line.split('\t')
            if len(f) != 6 or f[1] not in KINDS + ('mathfn',) or f[4] not in ('yes', 'no') or f[0].count(':') != 1 or not f[0].split(':')[1].isdigit():
                raise Fatal('%s:%d: bad row' % (path, no))
            kinds = f[5].split(',')
            if kinds[0] != f[1] or any(k not in KINDS + ('mathfn',) for k in kinds):
                raise Fatal('%s:%d: bad kinds column' % (path, no))
            rows.append(f)
    if tokens is None:
        raise Fatal('%s: no "# modules:" header' % path)
    return tokens, rows


def path_tokens(tokens):
    return [t for t in tokens if not t.startswith('external:')]


def scan_modules(tree, tokens):
    """-> {relpath: (texts, sites, kinds)} for the path tokens (kinds = scan_source's extra['kinds']); a missing file is None"""
    out = {}
    for rel in path_tokens(tokens):
        p = os.path.join(tree, rel)
        if os.path.isfile(p):
            texts, sites, _, extra = scan_source(read_source(p), rel)
            out[rel] = (texts, sites, extra['kinds'])
        else:
            out[rel] = None
    return out


# kinds whose candidate rule is `none` (the committed rows of these kinds carry the rule a port chose)
NO_DEFAULT_RULE = ('mod', 'floordiv', 'int', 'sorted', 'random', 'mathfn')


def candidate_rows(tree, tokens):
    rows = []
    for rel, sc in scan_modules(tree, tokens).items():
        if sc is None:
            continue
        texts, sites, kinds = sc
        for lineno in sorted(sites):
            rule = ','.join('none' if k in NO_DEFAULT_RULE else RULES[k] for k in kinds[lineno])
            rows.append('%s:%d\t%s\t%s\t%s\t%s\t%s' % (rel, lineno, sites[lineno], texts[lineno - 1], rule, 'yes', ','.join(kinds[lineno])))
    return rows


def check(tree, tokens, rows):
    """-> (problem lines, number of rows)"""
    mods = scan_modules(tree, tokens)
    listed = {}
    for f in rows:
        listed[f[0]] = f
    bad = []
    for rel, sc in mods.items():
        if sc is None:
            bad.append('numerics_lint: MISSING %s' % rel)
            continue
        texts, sites, _ = sc
        for lineno in sorted(sites):
            if '%s:%d' % (rel, lineno) not in listed:
                bad.append('numerics_lint: UNLISTED %s:%d %s' % (rel, lineno, texts[lineno - 1]))
    for f in rows:
        rel, lineno = f[0].split(':')
        sc = mods.get(rel)
        if sc is None or int(lineno) > len(sc[0]) or int(lineno) < 1 or sc[0][int(lineno) - 1] != f[2]:
            bad.append('numerics_lint: STALE %s' % f[0])
        elif ','.join(sc[2].get(int(lineno), [])) != f[5]:
            bad.append('numerics_lint: STALE %s kinds' % f[0])
    return bad, len(rows)


# ---------------------------------------------------------------------------------------------------------------- self-test

# SPEC 5.7 plus the thermistor lines, counted per line
REQUIRED = ('toolhead.py:25 46 52 60 616 617', 'kinematics/extruder.py:148 149 234', 'extras/homing.py:58 205',
            'extras/bed_mesh.py:680 721 1315 1404 1409 1493 1498', 'extras/heaters.py:144', 'extras/probe.py:21',
            'extras/thermistor.py:23 24 25 26 53 54 64 65 68')
# one injected expression per kind of KINDS + ('mathfn',) (the line is `inj_<kind> = <expr>`)
INJECT = (('pow2', 'x**2'), ('pow3', 'x**3'), ('pow', 'x**y'), ('sum', 'sum(x)'), ('round', 'round(x, 2)'), ('log', 'math.log(x)'), ('exp', 'math.exp(x)'),
          ('mathpow', 'math.pow(x, y)'), ('sqrt', 'math.sqrt(x)'), ('floordiv', 'x // y'), ('mod', 'x % y'), ('int', 'int(x)'), ('sorted', 'sorted(x)'),
          ('random', 'random.random()'), ('mathfn', 'math.sin(x)'))
# the sites that plan 3 ports through the D7 functions: (file:line, kinds, rule)
D7_ROWS = (('extras/skew_correction.py:16', 'mathfn', 'py_tan,py_acos'), ('extras/skew_correction.py:86', 'mathfn', 'py_degrees'),
           ('extras/skew_correction.py:95', 'mod,mathfn', 'none,py_degrees'), ('extras/force_move.py:11', 'mathfn', 'py_radians'))


def run_cli(args):
    r = subprocess.run([sys.executable, '-I', os.path.abspath(__file__)] + args, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                       universal_newlines=True)
    return r.returncode, r.stdout, r.stderr


def self_test(tree):
    fails = []

    def need(cond, what):
        if not cond:
            fails.append(what)

    tokens, rows = load_table(TABLE)
    keys = set(f[0] for f in rows)
    want = []
    for grp in REQUIRED:
        f, nums = grp.split(':', 1)
        want.extend('%s:%s' % (f, n) for n in nums.split())
    need(len(want) == 29, 'internal: the required list holds %d entries, not 29' % len(want))
    need(tuple(k for k, _ in INJECT) == KINDS + ('mathfn',), 'internal: INJECT does not name every kind in order')
    for k in want:
        need(k in keys, 'the table has no row for %s' % k)
    for m in ('extras/homing.py', 'extras/heaters.py', 'extras/thermistor.py'):
        need(m in tokens, 'the header lacks %s' % m)
    # table v2: six columns on every row, and the four D7 rows with the rules of their ported functions (contract 9 T0.6)
    with open(TABLE, encoding='utf-8', errors='replace') as f:
        raw = [ln.rstrip('\n').split('\t') for ln in f if ln.strip() and not ln.startswith('#')]
    need(raw and all(len(f) == 6 for f in raw), 'the table has %d rows that do not have six columns' % sum(1 for f in raw if len(f) != 6))
    by_loc = {f[0]: f for f in raw}
    for loc, kinds, rule in D7_ROWS:
        f = by_loc.get(loc)
        need(f is not None and len(f) == 6 and f[3] == rule and f[5] == kinds,
             'the D7 row %s is %r, not kinds %s rule %s' % (loc, f, kinds, rule))
    # no marker word in the committed table (built by concatenation, never written whole)
    marks = ('gcode_macro ' + 'Rat' + 'OS', 'RAT' + 'OS_', 'PRIME' + '_BLOB')
    with open(TABLE, encoding='utf-8', errors='replace') as f:
        for no, line in enumerate(f, 1):
            for m in marks:
                need(m not in line, 'numerics_sites.txt:%d holds a marker word' % no)
    with tempfile.TemporaryDirectory(prefix='numerics_lint_') as tmp:
        # an unlisted int( and an unlisted // appended to a copy of one scanned module
        scratch = os.path.join(tmp, 'klippy')
        for rel in path_tokens(tokens):
            src = os.path.join(tree, rel)
            if os.path.isfile(src):
                os.makedirs(os.path.dirname(os.path.join(scratch, rel)), exist_ok=True)
                with open(os.path.join(scratch, rel), 'w', encoding='utf-8') as o:
                    o.write(read_source(src))
        rc, out, _ = run_cli(['--klipper', scratch, '--sites', TABLE])
        need(rc == 0 and out.rstrip('\n').split('\n')[-1].startswith('numerics_lint: ok ('), 'the scratch copy of the tree does not check ok')
        mod = os.path.join(scratch, 'toolhead.py')
        text = read_source(mod)
        if not text.endswith('\n'):
            text += '\n'
        n = text.count('\n')
        # then one line per kind of KINDS + ('mathfn',), each holding that kind alone
        inj = ['inj_%s = %s' % (k, e) for k, e in INJECT]
        with open(mod, 'w', encoding='utf-8') as o:
            o.write(text + 'injected_a = int(injected_x)\ninjected_b = injected_y // injected_z\n' + ''.join(ln + '\n' for ln in inj))
        rc, out, _ = run_cli(['--klipper', scratch, '--sites', TABLE])
        got = out.split('\n')
        need(rc == 1, 'injected sites: exit %d, not 1' % rc)
        need('numerics_lint: UNLISTED toolhead.py:%d injected_a = int(injected_x)' % (n + 1) in got, 'injected int( not UNLISTED')
        need('numerics_lint: UNLISTED toolhead.py:%d injected_b = injected_y // injected_z' % (n + 2) in got, 'injected // not UNLISTED')
        for j, (k, _) in enumerate(INJECT):
            need('numerics_lint: UNLISTED toolhead.py:%d %s' % (n + 3 + j, inj[j]) in got, 'injected %s line not UNLISTED' % k)
        # the same tree with a row per injected line (rule none, kinds = the kind) checks clean
        extra = [['toolhead.py:%d' % (n + 1), 'int', 'injected_a = int(injected_x)', 'none', 'yes', 'int'],
                 ['toolhead.py:%d' % (n + 2), 'floordiv', 'injected_b = injected_y // injected_z', 'none', 'yes', 'floordiv']]
        extra += [['toolhead.py:%d' % (n + 3 + j), k, inj[j], 'none', 'yes', k] for j, (k, _) in enumerate(INJECT)]
        bad = check(scratch, tokens, rows + extra)[0]
        need(not bad, 'the injected tree with a row per injected line has problems: %r' % bad[:3])
        # the reverse checks: a changed kinds column is `STALE <loc> kinds`, a changed text is `STALE <loc>` (no suffix)
        multi = [f for f in rows if len(f) == 6 and ',' in f[5]]
        need(multi, 'the table has no row with two kinds')
        if multi:
            f = multi[0]
            bad = check(scratch, tokens, [f[:5] + [f[1]]])[0]
            need('numerics_lint: STALE %s kinds' % f[0] in bad and 'numerics_lint: STALE %s' % f[0] not in bad,
                 'a changed kinds column is not STALE ... kinds: %r' % bad[:3])
            bad = check(scratch, tokens, [f[:2] + [f[2] + ' x'] + f[3:]])[0]
            need('numerics_lint: STALE %s' % f[0] in bad and 'numerics_lint: STALE %s kinds' % f[0] not in bad,
                 'a changed row text is not STALE: %r' % bad[:3])
        # fixture tree: a load_object chain, an import, a // site and an external symlink
        fx = os.path.join(tmp, 'fx', 'klippy')
        outside = os.path.join(tmp, 'fx', 'outside')
        for d in (os.path.join(fx, 'kinematics'), os.path.join(fx, 'extras'), outside):
            os.makedirs(d)
        for rel in BASE:
            open(os.path.join(fx, rel), 'w').close()

        def put(rel, s):
            with open(os.path.join(fx, rel), 'w') as o:
                o.write(s)
        put('extras/a.py', "def load_config(config):\n    return config.get_printer().load_object(config, 'b')\n")
        put('extras/b.py', 'import c\n')
        put('c.py', 'a = 1\nb = a // 2\n')
        with open(os.path.join(outside, 'e.py'), 'w') as o:
            o.write('y = 5 // 2\n')
        os.symlink(os.path.join(outside, 'e.py'), os.path.join(fx, 'extras', 'e.py'))
        owner = os.path.join(tmp, 'fx', 'owner')
        os.makedirs(owner)
        with open(os.path.join(owner, 'printer.cfg'), 'w') as o:
            o.write('[a]\nx: 1\n[e]\ny: 2\n')
        rc, out, _ = run_cli(['--modules', '--owner-cfg', owner, '--klipper', fx])
        header = out.rstrip('\n')
        need(rc == 0 and header == HEADER + ' ' + ' '.join(BASE + ('c.py', 'extras/a.py', 'extras/b.py', 'external:e')),
             'fixture header is %r (exit %d)' % (header, rc))
        # an include below the Configurator's RatOS link is found in the sibling ratos-configuration directory
        owner2 = os.path.join(tmp, 'fx2', 'owner')
        os.makedirs(owner2)
        os.makedirs(os.path.join(tmp, 'fx2', 'ratos-configuration'))
        with open(os.path.join(owner2, 'printer.cfg'), 'w') as o:
            o.write('[include RatOS/inc.cfg]\n')
        with open(os.path.join(tmp, 'fx2', 'ratos-configuration', 'inc.cfg'), 'w') as o:
            o.write('[a]\n')
        rc, out, _ = run_cli(['--modules', '--owner-cfg', owner2, '--klipper', fx])
        need(rc == 0 and out.rstrip('\n') == HEADER + ' ' + ' '.join(BASE + ('c.py', 'extras/a.py', 'extras/b.py')),
             'fixture include fallback header is %r (exit %d)' % (out, rc))
        # the lexical rules: a display of strings next to a load call without a literal, and a .cfg file read by the module
        fx3 = os.path.join(tmp, 'fx3', 'klippy')
        os.makedirs(os.path.join(fx3, 'kinematics'))
        os.makedirs(os.path.join(fx3, 'extras'))
        for rel in BASE + ('extras/q.py', 'extras/r.py'):
            open(os.path.join(fx3, rel), 'w').close()
        with open(os.path.join(fx3, 'extras', 'm.py'), 'w') as o:
            o.write("def go(printer, config):\n    for n in ['q', 'zz']:\n        printer.load_object(config, n)\n    return 'm.cfg'\n")
        with open(os.path.join(fx3, 'extras', 'm.cfg'), 'w') as o:
            o.write('[r x]\n')
        owner3 = os.path.join(tmp, 'fx3', 'owner')
        os.makedirs(owner3)
        with open(os.path.join(owner3, 'printer.cfg'), 'w') as o:
            o.write('[m]\n')
        rc, out, _ = run_cli(['--modules', '--owner-cfg', owner3, '--klipper', fx3])
        need(rc == 0 and out.rstrip('\n') == HEADER + ' ' + ' '.join(BASE + ('extras/m.py', 'extras/q.py', 'extras/r.py')),
             'fixture lexical-rule header is %r (exit %d)' % (out, rc))
        hf = os.path.join(tmp, 'fx', 'header.txt')
        with open(hf, 'w') as o:
            o.write(header + '\n')
        rc, out, _ = run_cli(['--list', '--klipper', fx, '--sites', hf])
        got = [ln for ln in out.split('\n') if ln and not ln.startswith('#')]
        need(rc == 0 and len(got) == 1 and got[0].startswith('c.py:2\tfloordiv\tb = a // 2\t'), 'fixture --list rows are %r (exit %d)' % (got, rc))
        rc, out, err = run_cli(['--modules', '--owner-cfg', os.path.join(tmp, 'nowhere'), '--klipper', fx])
        need(rc == 2 and 'numerics_lint: no owner config in ' in err, 'a missing owner config is not exit 2')
        rc, out, err = run_cli(['--klipper', os.path.join(tmp, 'nowhere')])
        need(rc == 2 and 'numerics_lint: no Klipper tree found' in err, 'a missing tree is not exit 2')
    if fails:
        for f in fails:
            print('numerics_lint: self-test FAIL: %s' % f)
        return 1
    print('numerics_lint: self-test checks passed (%d entries, header %d tokens)' % (len(want), len(tokens)))
    bad, count = check(tree, tokens, rows)
    for b in bad:
        print(b)
    if bad:
        return 1
    print('numerics_lint: ok (%d sites)' % count)
    return 0


# ---------------------------------------------------------------------------------------------------------------- main

def main(argv):
    mode, klipper, sites, owner = 'check', None, TABLE, None
    i = 0
    while i < len(argv):
        a = argv[i]
        if a in ('--list', '--self-test', '--modules'):
            mode = a[2:]
        elif a in ('--klipper', '--sites', '--owner-cfg') and i + 1 < len(argv):
            i += 1
            if a == '--klipper':
                klipper = argv[i]
            elif a == '--sites':
                sites = argv[i]
            else:
                owner = argv[i]
        else:
            sys.stderr.write('usage: numerics_lint.py [--list | --self-test | --modules --owner-cfg DIR] [--klipper DIR] [--sites FILE]\n')
            return 2
        i += 1
    if sys.version_info < (3, 12):
        raise Fatal('needs Python >= 3.12')
    if mode == 'modules' and owner is None:
        raise Fatal('--modules needs --owner-cfg DIR')
    if mode == 'modules':
        if not os.path.isfile(os.path.join(owner, 'printer.cfg')):
            raise Fatal('no owner config in %s' % owner)
        print(modules(find_tree(klipper), owner))
        return 0
    tree = find_tree(klipper)
    if mode == 'self-test':
        return self_test(tree)
    tokens, rows = load_table(sites)
    if mode == 'list':
        print(HEADER + ' ' + ' '.join(tokens))
        for r in candidate_rows(tree, tokens):
            print(r)
        return 0
    bad, count = check(tree, tokens, rows)
    for b in bad:
        print(b)
    if bad:
        return 1
    print('numerics_lint: ok (%d sites)' % count)
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main(sys.argv[1:]))
    except Fatal as e:
        sys.stderr.write('numerics_lint: %s\n' % e)
        sys.exit(2)
