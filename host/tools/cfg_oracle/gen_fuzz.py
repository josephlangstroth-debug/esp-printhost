# SPDX-License-Identifier: GPL-3.0-only
"""Fuzz case generator for the configuration loader (design 15.2 corpus (4)-(8); plan Task 18).

Every case line carries the SHA-256 of the canonical JSON of the result of Klipper's own code (the oracles of this directory), so the
C++ side (cfg_diff fuzz) compares one hash per case. Canonical JSON here: ensure_ascii, separators ',' ':' and SORTED object keys
(the C++ test kit builds its results as nlohmann::json, whose objects are sorted; arrays keep their order). Deterministic from
random.Random(seed). Run as  python3 -I -X utf8 gen_fuzz.py ...

  --kind reader|getter|glob|pins|save --seeds small|blocks|chain:<name> --count N --seed S --out FILE
  --jobs IN OUT           IN: one JSON job per line {"kind","seeds","count","seed"}; the cases of every job are written to OUT in order
                          (this is the piece tools/jogelab-shard.sh splits over the cluster nodes)
  --make-jobs KIND SEEDS TOTAL PER OUT [BASE]
                          write a job file: SEEDS is a comma list of seed sets ('chain' alone means every real chain of corpus.json); about TOTAL
                          cases in jobs of PER cases each, job seeds BASE, BASE+1, ... (BASE defaults to 1)
  --slice | --check-slice the committed slices vectors/fuzz-slice/<kind>.jsonl (300 cases per kind, synthetic seeds only)
  --explain FILE ID       re-run the oracle for that id and print its full result
  --stats FILE            count the Klipper error classes of a reader file
  --selftest              the edit operations on the plan's hand values, and the determinism of a small batch

Case lines (host/test/cfg/fuzz/<kind>-<seedset>.jsonl are gitignored):
  reader  {"id","seed","target","edits","sha256","ok","err"?,"cls"?,"inexact","sum":{"sections","options","files"},"fsha"}
  getter  {"id","cfg","autosave","objects","calls","sha256"}          (a wrapper case without "expect")
  glob    {"id","files","pattern","sha256"}                           (a key ending in '/' is a directory)
  pins    {"id","chips","ops","sha256"}
  save    {"id","files","main"?,"ops","sha256"} or, for a real chain, {"id","chain","main","ops","sha256"}
Edit descriptors (applied identically by apply_edits here and cfgt::apply_edits in fuzz_apply.cpp, in order, clamped):
  {"op":"ins","pos","text"|"hex"} {"op":"del","pos","len"} {"op":"dup","pos","len","at"} {"op":"rep","pos","len","text"|"hex"}
  {"op":"trunc","pos"} {"op":"swap","i","j"}
"""
import hashlib, json, os, random, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
HOST = os.path.dirname(os.path.dirname(HERE))
CFG = os.path.join(HOST, 'test', 'cfg')
SEEDS = os.path.join(CFG, 'fuzz-seeds')
CHAINS = os.path.join(CFG, 'ref', 'chains')
ORACLE_ROOT = os.path.join(CFG, 'ref', 'oracle-root')
SLICE_DIR = os.path.join(CFG, 'vectors', 'fuzz-slice')
KINDS = ['reader', 'getter', 'glob', 'pins', 'save']
SLICE_COUNT = 300


def canon(obj):
    return json.dumps(obj, ensure_ascii=True, separators=(',', ':'), sort_keys=True)


def sha(obj):
    return hashlib.sha256(canon(obj).encode('ascii')).hexdigest()


def line_of(obj):
    return json.dumps(obj, ensure_ascii=True, separators=(',', ':')) + '\n'


# ---------------------------------------------------------------- edits
def edit_bytes(e):
    return bytes.fromhex(e['hex']) if 'hex' in e else e['text'].encode('utf-8')


def apply_one(data, e):
    op = e['op']
    n = len(data)
    if op == 'swap':
        lines = data.split(b'\n')
        i, j = e['i'] % len(lines), e['j'] % len(lines)
        lines[i], lines[j] = lines[j], lines[i]
        return b'\n'.join(lines)
    pos = min(e['pos'], n)
    if op == 'ins':
        return data[:pos] + edit_bytes(e) + data[pos:]
    if op == 'trunc':
        return data[:pos]
    ln = min(e['len'], n - pos)
    if op == 'del':
        return data[:pos] + data[pos + ln:]
    if op == 'dup':
        at = min(e['at'], n)
        return data[:at] + data[pos:pos + ln] + data[at:]
    if op == 'rep':
        return data[:pos] + edit_bytes(e) + data[pos + ln:]
    raise ValueError(op)


def apply_edits(data, edits):
    for e in edits:
        data = apply_one(data, e)
    return data


# ---------------------------------------------------------------- reader constructs (design 15.2 (4))
def T(s):
    return {'text': s}


def X(h):
    return {'hex': h}


HDR = '\n#*# <---------------------- SAVE_CONFIG ---------------------->\n#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.\n#*#\n'
LEXICAL = [
    T('#c\n'), T(' # c\n'), T('x: 1#glued\n'), T('x: 1 # spaced\n'), T(';c\n'), T(' ;c\n'), T('x: 1;glued\n'), T('x: 1 ; spaced\n'),
    T('\r\n'), T('\r'), T('\ufeff'), T('\x00'), T('\x0c'), T('\x1c'), T('\xa0'), T('\u2028'), T('\x0b'), T('\x85'), T('\u3000'),
    T('\ufeff[bom]\n'), T('[a]\x0cx: 1\n'), T('\xa0[a]\n'), T('x:\xa0\n'), T('\xa0x: 1\n'),
    X('ff'), X('c3'), X('c328'), X('e282'), X('f09f'), X('eda080'), X('c080'), X('f4908080'),
    T('[a] junk\n'), T('[b] c]\n'), T('[]\n'), T('[DEFAULT]\n'), T('[a]]\n'), T(' [x]\n'), T('[ a ]\n'), T('[A]\n'), T('[a b]\n'), T('[ ]\n'),
    T('[include]\n'), T('[include ]\n'), T('[include  x]\n'), T('[x]y\n'), T('[x\n'), T(']\n'), T('[\n'), T('[a][b]\n'),
    T('a = 1: 2\n'), T('a: 1 = 2\n'), T('= v\n'), T(': v\n'), T('novalue\n'), T('a:\n'), T('a:\n\tb\n'), T('k: v\n\tcont\n  cont2\n'),
    T('k:\n\t# c\n\t; c\n\n\tv\n'), T('k: \n\tv\n'), T('k:v\n   \n\tw\n'), T('\tindented_name: 1\n'), T(' x = y\n'), T('x\ty: 1\n'),
    T('dup: 1\ndup: 2\n'), T('[dupsec]\n[dupsec]\n'), T('Key: A\nkey: b\n'), T('a b = c\n'), T('é: 1\n'), T('[é]\n'), T('x: é\n'),
    T('aliases:\n\ta=PA1,\n\t#c\n\n\tb=PA2\n'), T('gcode:\n\tG28\n\t; c\n\n\tM117\n'), T('gcode:\n  G28\n\n  M117\n'),
]
SYNTH_INCLUDES = [
    T('[include inc/a.cfg]\n'), T('[include ../x.cfg]\n'), T('[include inc/up.cfg]\n'), T('[include /v/inc/a.cfg]\n'),
    T('[include /v/inc/abs.cfg]\n'), T('[include inc/*.cfg]\n'), T('[include inc/glob/g?.cfg]\n'), T('[include inc/glob/g[ab].cfg]\n'),
    T('[include inc/glob/g[!a].cfg]\n'), T('[include inc/.*.cfg]\n'), T('[include inc/*/*.cfg]\n'), T('[include inc/**/*.cfg]\n'),
    T('[include inc/**]\n'), T('[include inc/magic*/f.cfg]\n'), T('[include inc/nope_*.cfg]\n'), T('[include inc/dir.cfg]\n'),
    T('[include inc/empty]\n'), T('[include inc/missing.cfg]\n'), T('[include printer.cfg]\n'), T('[include inc/self.cfg]\n'),
    T('[include inc/loop1.cfg]\n'), T('[include inc/dia_l.cfg]\n[include inc/dia_r.cfg]\n'), T(' [include inc/a.cfg]\n'),
    T('\t[include inc/a.cfg]\n'), T('[include inc/a.cfg]'), T('[include inc/bad.cfg]\n'), T('[include inc/nohead.cfg]\n'),
    T('[include inc/crlf.cfg]\n'), T('[include inc/bom.cfg]\n'), T('[include inc/latin.cfg]\n'), T('[include inc/uni.cfg]\n'),
    T('[include inc/nonl.cfg]\nx: 1\n'), T('[include deep/d01.cfg]\n'), T('[include inc/a.cfg]\nx: 1\n'), T('k: v\n  [include inc/a.cfg]\n'),
    T('[include inc/a.cfg] # c\n'), T('[include inc/a.cfg]x\n'), T('[include   inc/b.cfg   ]\n'), T('[include inc/glob/[]\n'),
    T('[include inc/glob/[a\n'), T('[include inc/glob/g[a-b].cfg]\n'), T('[include inc/-dash.cfg]\n'), T('[include inc/*dash*]\n'),
    T('[include inc/glob/*/]\n'), T('[include inc/glob/]\n'), T('[include inc/./a.cfg]\n'), T('[include inc//a.cfg]\n'),
    T('[include inc/sub/../a.cfg]\n'), T('[include inc/glob/../b.cfg]\n'), T('[include inc/uni*.cfg]\n'), T('[include inc/?.cfg]\n'),
]
AUTOSAVE = [
    T(HDR + '#*# [a]\n#*# x = 1\n'), T(HDR), T(HDR[:-1]), T(HDR.rstrip('\n')), T(HDR + '#*# [a]\n#*# x = 1'), T('#*# stray\n' + HDR + '#*# [a]\n#*# x = 1\n'),
    T(HDR + '#*# [a]\n#*# x = 1\n' + HDR + '#*# [b]\n#*# y = 2\n'), T(HDR + '#*#x\n'), T(HDR + '#*# [a]\n#*#x = 1\n'),
    T(HDR + '#*# [a]\n#*# ; semi\n#*# x = 1 ; t\n'), T(HDR + '#*# [a]\n#*# my-opt = 1\n'), T(HDR + '#*# [delta]\n#*# first = 5\n'),
    T(HDR + '#*# [alpha]\n#*# opt_a = 7\n'), T(HDR + '#*# [DEFAULT]\n#*# d = 1\n#*# [a]\n#*# k = 2\n'), T(HDR + '#*# [a]\n#*# x = 1\n#*#\n#*# [b]\n'),
    T(HDR + '#*# [a]\n#*# x = multi\n#*# \tline\n'), T(HDR + 'plain text after\n'), T(HDR + '\n\n#*# [a]\n#*# x = 1\n'),
    T('#*# <---------------------- SAVE_CONFIG ---------------------->\n#*# DO NOT EDIT THIS BLOCK OR BELOW. The contents are auto-generated.\n#*#\n#*# [a]\n#*# x = 1\n'),
    T('\n#*# <---------------------- SAVE_CONFIG ---------------------->\n'), T('#*#\n'), T('#*# [a]\n'),
]
BOARD_PINS = [
    T('[board_pins x]\naliases: a=PA1,\n\tb=PA2\n'), T('[board_pins]\nmcu: mcu\naliases: a=PA1\n'),
    T('[board_pins y]\nmcu: mcu,mcu2\naliases:\n\ta=PA1\n\n\t#c\n\tb=PA2\n'), T('[board_pins z]\naliases_foo: a=PA1\n'),
    T('[board_pins w]\naliases: bad\n'), T('[board_pins v]\nreserved: PA1\naliases: a=<GND>\n'),
]
CHAIN_INCLUDE_KINDS = ['file', 'dirstar', 'dirall', 'dir', 'missing', 'self', 'parent', 'dotstar', 'nonl']


def chain_files(chain_dir):
    out = []
    for d, ds, names in os.walk(chain_dir):
        ds.sort()
        for n in sorted(names):
            out.append(os.path.relpath(os.path.join(d, n), chain_dir).replace(os.sep, '/'))
    return out


def chain_include(rng, files):
    kind = rng.choice(CHAIN_INCLUDE_KINDS)
    f = rng.choice(files)
    d = f.rsplit('/', 1)[0] if '/' in f else '.'
    if kind == 'file':
        return T('[include %s]\n' % f)
    if kind == 'dirstar':
        return T('[include %s/*.cfg]\n' % d)
    if kind == 'dirall':
        return T('[include %s/*]\n' % d)
    if kind == 'dir':
        return T('[include %s]\n' % d)
    if kind == 'missing':
        return T('[include nonexistent_%s.cfg]\n' % rng.randint(0, 9))
    if kind == 'self':
        return T('[include printer.cfg]\n')
    if kind == 'parent':
        return T('[include ../%s]\n' % f)
    if kind == 'dotstar':
        return T('[include %s/.*]\n' % d)
    return T('[include %s]' % f)


def random_bytes(rng):
    return X(bytes(rng.randrange(256) for _ in range(rng.randint(1, 4))).hex())


def gen_edits(rng, data, constructs, chain_files_=None):
    edits = []
    for _ in range(rng.randint(1, 4)):
        n = len(data)
        r = rng.random()
        if rng.random() < 0.6 and n:
            pos = data.rfind(b'\n', 0, rng.randint(0, n)) + 1  # a line start
        else:
            pos = rng.randint(0, n)
        if r < 0.10:  # the byte-level layer
            kind = rng.choice(['ins', 'rep', 'del', 'dup'])
        else:
            kind = rng.choices(['ins', 'rep', 'del', 'dup', 'trunc', 'swap'], [35, 20, 15, 10, 5, 15])[0]
        if kind in ('ins', 'rep'):
            c = random_bytes(rng) if r < 0.10 else rng.choice(constructs)
            e = {'op': kind, 'pos': pos}
            if kind == 'rep':
                e['len'] = rng.randint(0, 40)
            e.update(c)
        elif kind == 'del':
            e = {'op': 'del', 'pos': pos, 'len': rng.randint(1, 60)}
        elif kind == 'dup':
            e = {'op': 'dup', 'pos': pos, 'len': rng.randint(1, 80), 'at': rng.randint(0, n)}
        elif kind == 'trunc':
            e = {'op': 'trunc', 'pos': rng.randint(max(0, n - 200), n)}
        else:
            e = {'op': 'swap', 'i': rng.randint(0, 400), 'j': rng.randint(0, 400)}
        edits.append(e)
        data = apply_one(data, e)
    return edits, data


# ---------------------------------------------------------------- seeds
_support = None


def support():
    global _support
    if _support is None:
        with open(os.path.join(SEEDS, 'support.json'), encoding='ascii') as f:
            _support = json.load(f)
    return _support


def seed_text(name):
    with open(os.path.join(SEEDS, name + '.cfg'), 'rb') as f:
        return f.read()


def file_value(data):
    """A case file value: text when the bytes are UTF-8, else {"hex"}."""
    try:
        return data.decode('utf-8')
    except UnicodeDecodeError:
        return {'hex': data.hex()}


def chain_paths(name):
    if name == 'oracle-root':
        return ORACLE_ROOT, 'RatOS.cfg'
    return os.path.join(CHAINS, name), 'printer.cfg'


def chain_names():
    with open(os.path.join(HERE, 'corpus.json'), encoding='utf-8') as f:
        return [e['name'] for e in json.load(f)['entries'] if e.get('ok', True)]


_cf_cache = {}


def chain_target_pool(name):
    if name not in _cf_cache:
        d, main = chain_paths(name)
        files = chain_files(d)
        weights = [3 if (f == main or 'board' in f.lower() or 'macro' in f.lower()) else 1 for f in files]
        _cf_cache[name] = (files, weights)
    return _cf_cache[name]


# ---------------------------------------------------------------- oracle runs
def err_class(text):
    for k in ('Unable to open config file', "Include file '", 'Recursive include of config file', 'Source contains parsing errors',
              'File contains no section headers'):
        if k in text:
            return k
    return 'other'


def reader_oracle(line):
    """The full oracle result of a reader case line (after the '/v' mapping of the scratch path)."""
    import common, oracle_reader
    seeds, target, edits = line['seed'], line['target'], line['edits']
    if seeds.startswith('chain:'):
        d, main = chain_paths(seeds[6:])
        with open(os.path.join(d, target), 'rb') as f:
            data = f.read()
        return oracle_reader.run_edit_case(d, target, apply_edits(data, edits), main)
    files = dict(support())
    files['/v/printer.cfg'] = file_value(seed_text(seeds))
    key = '/v/' + target
    raw = files[key]
    raw = bytes.fromhex(raw['hex']) if isinstance(raw, dict) else raw.encode('utf-8')
    files[key] = file_value(apply_edits(raw, edits))
    with common.VRoot(files) as vr:
        res = oracle_reader.load_real(vr.real('/v/printer.cfg'), vr.to_v)
        return json.loads(canon(res).replace(vr.root, '/v'))


def reader_line(line):
    res = reader_oracle(line)
    out = dict(line)
    out['sha256'] = sha(res)
    out['ok'] = res['ok']
    if not res['ok']:
        out['err'] = res['error']['text']
        out['cls'] = res['error']['class']
        out['inexact'] = any(ord(c) > 127 for c in res['error']['text'])
    else:
        out['inexact'] = False
    out['sum'] = {'sections': len(res['sections']), 'options': sum(len(s['options']) for s in res['sections']), 'files': len(res['files'])}
    out['fsha'] = sha(res['files'])
    return out


def gen_reader(seeds, rng, count, jid):
    cases = []
    if seeds.startswith('chain:'):
        name = seeds[6:]
        d, main = chain_paths(name)
        files, weights = chain_target_pool(name)
        constructs = LEXICAL + [chain_include(rng, files) for _ in range(40)] + AUTOSAVE + BOARD_PINS
        constructs = [c for c in constructs if '/v/' not in c.get('text', '')]
        for k in range(count):
            target = rng.choices(files, weights)[0]
            with open(os.path.join(d, target), 'rb') as f:
                data = f.read()
            edits, _ = gen_edits(rng, data, constructs)
            cases.append(reader_line({'id': '%s-%s-%d' % ('reader', seeds, jid * 100000 + k), 'seed': seeds, 'target': target, 'edits': edits}))
        return cases
    constructs = LEXICAL + SYNTH_INCLUDES + AUTOSAVE + BOARD_PINS
    sup = support()
    for k in range(count):
        if rng.random() < 0.15:  # a support file is the target
            target = rng.choice([p[3:] for p in sup if not p.endswith('/') and isinstance(sup[p], str)])
            data = sup['/v/' + target].encode('utf-8')
        else:
            target = 'printer.cfg'
            data = seed_text(seeds)
        edits, _ = gen_edits(rng, data, constructs)
        cases.append(reader_line({'id': '%s-%s-%d' % ('reader', seeds, jid * 100000 + k), 'seed': seeds, 'target': target, 'edits': edits}))
    return cases


# ---------------------------------------------------------------- getter
INT_POOL = ['0', '1', '-1', '+5', '007', '12', '-12', '1_000', '1__0', '_1', '1_', '0x10', '0b1', '0o7', '1e3', '1.5', '1.', ' 7 ', '\t8', '', ' ',
            '1,5', '1 2', '99999', '2147483648', '-2147483649', '9223372036854775807', '-9223372036854775808', '123456789012345678']
FLOAT_POOL = INT_POOL + ['.5', '-.5', '1e-3', '1E5', '2.5e+2', 'nan', '-nan', 'NaN', 'inf', '-inf', 'Inf', 'infinity', '-Infinity', '+inf', '1e400',
                         '-1e400', '1e-400', '0.0', '-0.0', '1_0.5', '1._5', '1.5_', '.', 'e5', '1e', '3.14159']
BOOL_POOL = ['true', 'True', 'TRUE', 'false', 'False', '1', '0', 'yes', 'no', 'on', 'off', 'y', 'n', 't', 'f', '', ' ', '2', 'enabled', 'On', 'oFF', 'None']
STR_POOL = ['hello', ' padded ', 'a b', 'with,comma', 'a,b,c', '1,2,3', ' 1 , 2 ,3', 'x:y', 'tab\tinside', 'é', '\xa0nbsp\xa0', '\u2028ls', '',
            'a;b', 'a#b', 'multi\nline', 'trailing,', ',leading', ',,', 'A,B', 'one\n two\n three', '1.5,2.5', 'a,b\nc,d', '%(x)s', '$x', '{x}']
CHOICE_KEYS = ['a', 'b', 'c', '1', '2', '3', 'on', 'off']
OPT_NAMES = ['x', 'y', 'z', 'k1', 'k2', 'name', 'Mixed', 'my-opt', 'a_b']
SEC_NAMES = ['a', 'b', 'c', 'stepper_x', 'stepper_y', 'extruder', 'extruder1', 'gcode_macro M1', 'heater_bed', 'Mixed Case']


def tv_int(rng):
    return {'int': str(rng.choice([0, 1, -1, 2, 5, 10, -10, 100, 2 ** 31, -(2 ** 31), 2 ** 62, rng.randint(-50, 50)]))}


def tv_float(rng):
    return {'float': repr(rng.choice([0.0, -0.0, 0.5, 1.0, -1.0, 2.5, 100.0, 1e-9, 1e300, float('inf'), float('-inf'), float('nan'),
                                      float(rng.randint(-50, 50)), rng.uniform(-10, 10)]))}


def tv_num(rng):
    return tv_int(rng) if rng.random() < 0.5 else tv_float(rng)


def tv_default(rng, kind):
    c = rng.random()
    if c < 0.45:
        return {'required': True}
    if c < 0.60:
        return {'none': True}
    if kind == 'int':
        return tv_int(rng) if c < 0.85 else tv_float(rng)
    if kind == 'float':
        return tv_float(rng) if c < 0.8 else tv_int(rng)
    if kind == 'bool':
        return {'bool': rng.random() < 0.5} if c < 0.9 else tv_int(rng)
    return {'str': rng.choice(STR_POOL)} if c < 0.9 else tv_int(rng)


def bound(rng, p=0.3):
    return tv_num(rng) if rng.random() < p else None


def gen_call(rng, sections):
    op = rng.choices(['get', 'getint', 'getfloat', 'getboolean', 'getchoice', 'getlists', 'has_section', 'prefix_options', 'prefix_sections',
                      'deprecate', 'runtime_warning'], [12, 20, 20, 10, 10, 10, 3, 4, 4, 3, 2])[0]
    c = {'section': rng.choice(sections), 'op': op, 'option': rng.choice(OPT_NAMES), 'default': {'required': True}, 'note': rng.random() < 0.85}
    if op == 'get':
        c['default'] = tv_default(rng, 'str')
    elif op == 'getint':
        c['default'] = tv_default(rng, 'int')
        c['minval'], c['maxval'] = bound(rng), bound(rng)
    elif op == 'getfloat':
        c['default'] = tv_default(rng, 'float')
        c['minval'], c['maxval'], c['above'], c['below'] = bound(rng), bound(rng), bound(rng, 0.2), bound(rng, 0.2)
    elif op == 'getboolean':
        c['default'] = tv_default(rng, 'bool')
    elif op == 'getchoice':
        c['default'] = tv_default(rng, 'str')
        keys = rng.sample(CHOICE_KEYS, rng.randint(1, 4))
        if rng.random() < 0.3:
            c['choices'] = [[{'int': k}, {'str': 'v' + k}] for k in ['1', '2', '3'][:rng.randint(1, 3)]]
        elif rng.random() < 0.15:
            c['choices'] = [[{'none': True}, {'str': 'n'}]] + [[{'str': k}, {'str': k.upper()}] for k in keys]
        else:
            c['choices'] = [[{'str': k}, {'str': k.upper()}] for k in keys]
    elif op == 'getlists':
        c['default'] = tv_default(rng, 'str') if rng.random() < 0.7 else {'tuple': [{'int': '1'}, {'int': '2'}]}
        c['seps'] = rng.choice([[','], ['\n'], [',', '\n'], ['\n', ','], [';'], [' '], [',', ';']])
        c['count'] = rng.choice([None, None, 1, 2, 3])
        c['elem'] = rng.choice(['str', 'int', 'float'])
    elif op == 'has_section':
        c['option'] = rng.choice(sections + ['zzz', 'A', ''])
    elif op in ('prefix_options', 'prefix_sections'):
        c['option'] = rng.choice(['', 'x', 'k', 'step', 'stepper', 'Stepper', 'extruder', 'gcode_macro', 'a', 'my', 'Mixed', 'y_'])
    elif op == 'deprecate':
        c['value'] = rng.choice([None, None, '1', 'v', ''])
    else:
        c['message'] = rng.choice(['warn one', 'w', 'with "quote"', 'é'])
    return c


def gen_getter_case(rng, jid, k):
    nsec = rng.randint(1, 3)
    sections = rng.sample(SEC_NAMES, nsec)
    if 'a' not in sections and rng.random() < 0.6:
        sections[0] = 'a'
    cfg = ''
    if rng.random() < 0.2:
        cfg += '[DEFAULT]\n%s: %s\n' % (rng.choice(OPT_NAMES), rng.choice(INT_POOL[:12] + STR_POOL[:6]))
    pool = INT_POOL + FLOAT_POOL + BOOL_POOL + STR_POOL
    for s in sections:
        cfg += '[%s]\n' % s
        for o in rng.sample(OPT_NAMES, rng.randint(0, 5)):
            v = rng.choice(pool)
            v = v.replace('\n', '\n\t')
            cfg += '%s %s %s\n' % (o, rng.choice([':', '=', ':', '=', ' :']), v)
    autosave = ''
    if rng.random() < 0.25:
        autosave = '[%s]\n%s = %s\n' % (rng.choice(sections + ['zz']), rng.choice(OPT_NAMES), rng.choice(INT_POOL[:10]))
    objects = rng.sample(sections + ['zz', 'a', 'b'], rng.randint(0, 3))
    calls = [gen_call(rng, sections) for _ in range(rng.randint(1, 8))]
    return {'id': 'getter-%d' % (jid * 100000 + k), 'cfg': cfg, 'autosave': autosave, 'objects': objects, 'calls': calls}


def getter_result(case):
    import oracle_wrapper
    return oracle_wrapper.run_case(case)


def gen_getter(seeds, rng, count, jid):
    out = []
    k = 0
    while len(out) < count:
        case = gen_getter_case(rng, jid, k)
        k += 1
        try:
            res = getter_result(case)
        except Exception:  # the file does not load for Klipper (a case of the reader fuzz, not of the getters)
            continue
        case['sha256'] = sha(res)
        out.append(case)
    return out


# ---------------------------------------------------------------- glob
GL_NAMES = ['a', 'b', 'ab', 'a.cfg', 'b.cfg', '-x', '.h', '.h.cfg', '_u', 'é', 'é.cfg', 'a-b.cfg', 'a_b', 'A', 'c.txt', 'x', 'a.b.c']
GL_ATOMS = ['*', '?', '[ab]', '[!a]', '[a-c]', '[]]', '[!]]', '[', ']', '[a', '*.cfg', '.*', '?.cfg', '*/', 'a*', '*b', '[a-]', '[-a]', '[^a]', 'é', '?é', '**', '.', '..', '[.]']


def gen_glob_case(rng, jid, k):
    names = rng.sample(GL_NAMES, rng.randint(1, 8))
    files, dirs = {}, []
    for n in names:
        if rng.random() < 0.3:
            files['/v/%s/' % n] = ''
            for m in rng.sample(GL_NAMES, rng.randint(0, 3)):
                files['/v/%s/%s' % (n, m)] = ''
        else:
            files['/v/' + n] = ''
    while True:
        parts = []
        for _ in range(rng.randint(1, 3)):
            parts.append(''.join(rng.choice(GL_ATOMS + GL_NAMES) for _ in range(rng.randint(1, 3))))
        depth = 0  # a pattern that leaves /v by '..' reads the scratch directory's parent (other jobs' files): not reproducible, not a loader input
        for p in parts:
            depth += -1 if p == '..' else 0 if p == '.' else 1
            if depth < 0:
                break
        if depth >= 0:
            break
    pat = '/v/' + '/'.join(parts)
    if rng.random() < 0.2:
        pat += '/'
    return {'id': 'glob-%d' % (jid * 100000 + k), 'files': files, 'pattern': pat}


def glob_result(case):
    import common, glob as pyglob
    with common.VRoot(case['files']) as vr:
        real = vr.root + case['pattern'][2:]
        return [vr.to_v(g) for g in sorted(pyglob.glob(real))]


def gen_glob(seeds, rng, count, jid):
    out = []
    for k in range(count):
        case = gen_glob_case(rng, jid, k)
        case['sha256'] = sha(glob_result(case))
        out.append(case)
    return out


# ---------------------------------------------------------------- pins
PIN_NAMES = ['PA1', 'PB2', 'PC13', 'a', 'b', 'c', 'x1', 'GND', '<GND>', '<1>', 'pin with space', 'a=b', 'PA1,PA2', 'mcu:PA1', 'é', '']
PIN_DESCS = ['PA1', '^PA1', '!PA1', '^!PA1', '!^PA1', '~PA1', '~!PA1', '!~PA1', 'PA1 ', ' PA1', '^ PA1', '!  PA1', 'mcu:PA1', 'mcu2:^!PB3', '<GND>',
             'a', 'b', 'c', 'x:y:z', '^', '!', '^^PA1', '!!PA1', 'mcu:', ':PA1', 'x1', 'zzz:PA1', 'mcu:a', '^a', '!b', 'mcu: PA1', 'M CU:PA1']
CHIPS = ['mcu', 'mcu2', 'rpi', 'm']


def gen_pins_case(rng, jid, k):
    chips = rng.sample(CHIPS, rng.randint(1, 3))
    ops = []
    for _ in range(rng.randint(1, 10)):
        op = rng.choices(['alias', 'reserve', 'parse', 'lookup', 'setup', 'allow_multi', 'reset', 'claim', 'update_command', 'register_chip'],
                         [22, 8, 12, 14, 10, 6, 4, 6, 6, 3])[0]
        chip = rng.choice(chips + ['nochip'] if rng.random() < 0.05 else chips)
        if op == 'alias':
            o = {'op': op, 'chip': chip, 'alias': rng.choice(PIN_NAMES), 'pin': rng.choice(PIN_NAMES)}
        elif op == 'reserve':
            o = {'op': op, 'chip': chip, 'pin': rng.choice(PIN_NAMES), 'name': rng.choice(['fan', 'led', 'a', 'x y', ''])}
        elif op in ('parse', 'lookup'):
            o = {'op': op, 'desc': rng.choice(PIN_DESCS), 'invert': rng.random() < 0.3, 'pullup': rng.random() < 0.3}
            if op == 'lookup':
                o['share'] = rng.choice([None, None, 'a', 'b', 'endstop'])
                if o['pullup'] and rng.random() < 0.3:
                    o['pullup'] = rng.choice([True, False])
        elif op == 'setup':
            o = {'op': op, 'type': rng.choice(['digital_out', 'endstop', 'pwm', 'adc']), 'desc': rng.choice(PIN_DESCS)}
        elif op == 'allow_multi':
            o = {'op': op, 'desc': rng.choice(PIN_DESCS)}
        elif op == 'reset':
            o = {'op': op, 'chip': chip, 'pin': rng.choice(PIN_NAMES)}
        elif op == 'claim':  # a name with a space is two words in update_command's pattern: out of claim()'s contract (README, E1)
            o = {'op': op, 'chip': chip, 'name': rng.choice([n for n in PIN_NAMES if ' ' not in n])}
        elif op == 'update_command':
            o = {'op': op, 'chip': chip, 'cmd': rng.choice([' pin=PA1 x=1', ' pin=a pin=b', 'pin=PA1', ' PIN=a', ' pin=<GND>', ' x=pin=PA1', ' pin=!a', ' pin=^PA1 ',
                                                           ' pin=', ' pin', 'xpin=PA1', ' pin=a=b', ' pin=PA1pin=PB2', ''])}
        else:
            o = {'op': op, 'name': rng.choice(CHIPS + ['é'])}
        ops.append(o)
    return {'id': 'pins-%d' % (jid * 100000 + k), 'chips': chips, 'ops': ops}


def pins_result(case):
    import oracle_pins
    return oracle_pins.run_pins_case(case)


def gen_pins(seeds, rng, count, jid):
    out = []
    for k in range(count):
        case = gen_pins_case(rng, jid, k)
        case['sha256'] = sha(pins_result(case))
        out.append(case)
    return out


# ---------------------------------------------------------------- save
SAVE_SEC = ['stepper_x', 'extruder', 'a', 'b', 'printer', 'heater_bed', 'DEFAULT', 'my sec', 'delta', 'alpha', 'new_one', 'gcode_macro M1']
SAVE_OPT = ['a', 'Opt', 'x_y', 'my-opt', 'pid_kp', 'speed', 'first', 'second', 'k', 'shared', 'control', 'position_endstop']
SAVE_VAL = [{'int': '1'}, {'int': '-7'}, {'float': '0.1'}, {'float': '1e-07'}, {'float': 'inf'}, {'float': 'nan'}, {'str': 'text'}, {'str': ''}, {'str': ' sp '},
            {'str': 'a;b'}, {'str': 'a#b'}, {'str': 'multi\nline'}, {'str': 'multi\n\nblank'}, {'str': '[x]'}, {'str': 'é'}, {'str': '#*# tricky'}, {'str': 'x\r\ny'},
            {'bool': True}, {'bool': False}, {'none': True}, {'tuple': [{'int': '1'}, {'str': 'a'}]}, {'tuple': []}]
SAVE_TOPS = [
    '[stepper_x]\nstep_pin: PA1\n\n[extruder]\nnozzle_diameter: 0.4\ncontrol: pid\n',
    '[a]\nx = 1\nk: v\n\n[b]\nshared = top\n',
    '[delta]\nfirst: 1\nsecond = 2\n\n[DEFAULT]\nshared = d\n',
    '[a]\nx = 1\n[b]\n',
    '',
    '# only a comment\n',
    '[my sec]\nopt: 1\n\tcont\n[alpha]\nopt_a: 1\n',
]
SAVE_BLOCKS = ['', '', '', '[a]\nk = 5\n', '[delta]\nfirst = 11\nmy-opt = 3.5\n', '[a]\nx = 9\n\n[new_one]\nq = 1\n', '[extruder]\ncontrol = pid\nz = 2\n']


def gen_save_ops(rng, sections):
    ops = []
    for _ in range(rng.randint(1, 6)):
        if rng.random() < 0.18:
            ops.append({'op': 'remove_section', 'section': rng.choice(sections + SAVE_SEC)})
        else:
            ops.append({'op': 'set', 'section': rng.choice(sections + SAVE_SEC), 'option': rng.choice(SAVE_OPT), 'value': rng.choice(SAVE_VAL)})
    return ops


def synth_save_case(rng, jid, k, seeds):
    if seeds == 'blocks':
        text = seed_text('blocks').decode('utf-8')
    elif seeds == 'small':
        text = seed_text('small').decode('utf-8')
    else:
        text = rng.choice(SAVE_TOPS) + (HDR + ''.join(('#*# ' + l if l else '#*#') + '\n' for l in rng.choice(SAVE_BLOCKS).split('\n')[:-1]) if rng.random() < 0.4 else '')
    text = ''.join(l for l in text.splitlines(True) if not l.startswith('[include'))
    sections = re.findall(r'^\[([^\]]+)\]', text, re.M)
    return {'id': 'save-%d' % (jid * 100000 + k), 'files': {'/v/printer.cfg': text}, 'ops': gen_save_ops(rng, sections)}


_chain_save = {'dir': None, 'root': None}


def chain_save_result(chain, main, ops):
    """The real ConfigAutoSave over a persistent scratch copy of the chain; the main file is restored and the backup removed afterwards."""
    import shutil, common, oracle_save, oracle_wrapper
    d, _ = chain_paths(chain)
    if _chain_save['dir'] != d:
        if _chain_save['root']:
            shutil.rmtree(_chain_save['root'], ignore_errors=True)
        _chain_save['root'] = common.scratch_dir()
        shutil.copytree(d, os.path.join(_chain_save['root'], 'c'), dirs_exist_ok=True)
        _chain_save['dir'] = d
    base = os.path.join(_chain_save['root'], 'c')
    path = os.path.join(base, main)
    with open(path, 'rb') as f:
        saved = f.read()
    before = set(os.listdir(os.path.dirname(path)))
    cf = oracle_save.cf
    try:
        printer = common.FakePrinter(path)
        auto = cf.ConfigAutoSave(printer)
        auto.load_main_config()
        results = []
        for op in ops:
            if op['op'] == 'set':
                try:
                    auto.set(op['section'], op['option'], str(oracle_wrapper.from_json(op['value'])))
                    results.append(0)
                except ValueError:
                    results.append(-1)
            else:
                auto.remove_section(op['section'])
                results.append(0)

        class GCmd:
            error = common.FakePrinter.command_error
        ok, error = True, None
        try:
            auto.cmd_SAVE_CONFIG(GCmd())
        except common.FakePrinter.command_error as e:
            ok, error = False, str(e).replace(base, '/v')
        with open(path, 'rb') as f:
            text = f.read().decode('utf-8').replace(base, '/v')
        return {'ok': ok, 'error': error, 'set_results': results, 'text': text}
    finally:
        with open(path, 'wb') as f:
            f.write(saved)
        for n in set(os.listdir(os.path.dirname(path))) - before:
            os.remove(os.path.join(os.path.dirname(path), n))


def save_proj(res):
    r = res['reload']
    rl = {'ok': r['ok'], 'sections': r['sections'], 'defaults': r['defaults']}
    if not r['ok']:
        rl['error'] = {'class': r['error']['class'], 'text': r['error']['text']}
    out = {k: res[k] for k in ('ok', 'error', 'set_results', 'pending', 'files', 'restart')}
    out['reload'] = rl
    return out


def save_result(case):
    if 'chain' in case:
        return chain_save_result(case['chain'], case['main'], case['ops'])
    import oracle_save
    return save_proj(oracle_save.run_case(case))


def gen_save(seeds, rng, count, jid):
    out = []
    for k in range(count):
        if seeds.startswith('chain:'):
            name = seeds[6:]
            _, main = chain_paths(name)
            secs = ['extruder', 'stepper_x', 'stepper_y', 'printer', 'heater_bed', 'fan', 'probe', 'bed_mesh', 'virtual_sdcard', 'mcu', 'gcode_macro INVENTED_MACRO']
            case = {'id': 'save-%s-%d' % (seeds, jid * 100000 + k), 'chain': name, 'main': main, 'ops': gen_save_ops(rng, secs)}
        else:
            case = synth_save_case(rng, jid, k, seeds)
        case['sha256'] = sha(save_result(case))
        out.append(case)
    return out


GENERATORS = {'reader': gen_reader, 'getter': gen_getter, 'glob': gen_glob, 'pins': gen_pins, 'save': gen_save}


def run_job(job):
    rng = random.Random('%s/%s/%d' % (job['kind'], job['seeds'], job['seed']))
    return GENERATORS[job['kind']](job['seeds'], rng, job['count'], job['seed'])


# ---------------------------------------------------------------- slices, explain, stats
def slice_jobs(kind):
    return [{'kind': kind, 'seeds': s, 'count': SLICE_COUNT // 2 if kind == 'reader' or kind == 'save' else SLICE_COUNT, 'seed': 777 + i}
            for i, s in enumerate(['small', 'blocks'] if kind in ('reader', 'save') else ['small'])]


def slice_text(kind):
    return ''.join(line_of(c) for j in slice_jobs(kind) for c in run_job(j))


def cmd_slice(check):
    os.makedirs(SLICE_DIR, exist_ok=True)
    bad = 0
    for kind in KINDS:
        data = slice_text(kind)
        path = os.path.join(SLICE_DIR, kind + '.jsonl')
        if check:
            try:
                same = open(path, encoding='ascii').read() == data
            except OSError:
                same = False
            print('%s slice: %s (%d cases)' % (kind, 'ok' if same else 'DIFFERS', data.count('\n')))
            bad += 0 if same else 1
        else:
            with open(path, 'w', encoding='ascii') as f:
                f.write(data)
            print('%s slice: %d cases' % (kind, data.count('\n')))
    if bad:
        sys.exit(1)


def find_line(path, cid):
    with open(path, encoding='ascii') as f:
        for l in f:
            if json.loads(l)['id'] == cid:
                return json.loads(l)
    sys.exit('id %s not found in %s' % (cid, path))


def kind_of(path, line):
    base = os.path.basename(path)
    for k in KINDS:
        if base.startswith(k):
            return k
    return line['id'].split('-')[0]


def cmd_explain(path, cid):
    line = find_line(path, cid)
    kind = kind_of(path, line)
    if kind == 'reader':
        res = reader_oracle(line)
    elif kind == 'getter':
        res = getter_result(line)
    elif kind == 'glob':
        res = glob_result(line)
    elif kind == 'pins':
        res = pins_result(line)
    else:
        res = save_result(line)
    print(json.dumps(res, ensure_ascii=True, sort_keys=True, indent=1))
    print('sha256 in the file: %s, recomputed: %s' % (line['sha256'], sha(res)))


def cmd_stats(path):
    counts, multi, ok, n = {}, 0, 0, 0
    with open(path, encoding='ascii') as f:
        for l in f:
            c = json.loads(l)
            n += 1
            if c['ok']:
                ok += 1
                continue
            k = err_class(c['err'])
            counts[k] = counts.get(k, 0) + 1
            if k == 'Source contains parsing errors' and c['err'].count('\n\t[line') >= 2:
                multi += 1
    print('%s: %d cases, ok=%d error=%d' % (os.path.basename(path), n, ok, n - ok))
    for k in sorted(counts):
        print('%6d  %s' % (counts[k], k))
    print('%6d  parsing errors with at least two bad lines' % multi)


def cmd_make_jobs(kind, seeds, total, per, out, base):
    sets = []
    for s in seeds.split(','):
        sets += ['chain:' + n for n in chain_names()] if s == 'chain' else [s]
    per_set = -(-total // len(sets))
    jobs = []
    for s in sets:
        left = per_set
        while left > 0:
            n = min(per, left)
            jobs.append({'kind': kind, 'seeds': s, 'count': n, 'seed': base + len(jobs)})
            left -= n
    with open(out, 'w', encoding='ascii') as f:
        for j in jobs:
            f.write(json.dumps(j, separators=(',', ':')) + '\n')
    print('%s %s: %d jobs, %d cases -> %s' % (kind, seeds, len(jobs), sum(j['count'] for j in jobs), out))


def cmd_jobs(inp, out):
    n = 0
    with open(inp, encoding='utf-8') as f, open(out, 'w', encoding='ascii') as w:
        for l in f:
            if l.strip():
                for c in run_job(json.loads(l)):
                    w.write(line_of(c))
                    n += 1
    print('gen_fuzz: %d cases -> %s' % (n, out), file=sys.stderr)


def selftest():
    a = b'a\nb\nc'
    assert apply_one(a, {'op': 'ins', 'pos': 1, 'text': 'X'}) == b'aX\nb\nc'
    assert apply_one(a, {'op': 'del', 'pos': 1, 'len': 2}) == b'a\nc'
    assert apply_one(a, {'op': 'dup', 'pos': 0, 'len': 2, 'at': 4}) == b'a\nb\na\nc'
    assert apply_one(a, {'op': 'rep', 'pos': 2, 'len': 1, 'text': 'Z'}) == b'a\nZ\nc'
    assert apply_one(a, {'op': 'trunc', 'pos': 3}) == b'a\nb'
    assert apply_one(a, {'op': 'swap', 'i': 0, 'j': 2}) == b'c\nb\na'
    assert apply_one(a, {'op': 'del', 'pos': 99, 'len': 5}) == a
    assert apply_one(a, {'op': 'swap', 'i': 0, 'j': 5}) == apply_one(a, {'op': 'swap', 'i': 0, 'j': 2})
    j = {'kind': 'pins', 'seeds': 'small', 'count': 20, 'seed': 3}
    assert run_job(j) == run_job(j)
    print('selftest ok')


def main(argv):
    if argv == ['--selftest']:
        return selftest()
    if argv == ['--slice']:
        return cmd_slice(False)
    if argv == ['--check-slice']:
        return cmd_slice(True)
    if len(argv) == 3 and argv[0] == '--explain':
        return cmd_explain(argv[1], argv[2])
    if len(argv) == 2 and argv[0] == '--stats':
        return cmd_stats(argv[1])
    if len(argv) in (6, 7) and argv[0] == '--make-jobs':
        return cmd_make_jobs(argv[1], argv[2], int(argv[3]), int(argv[4]), argv[5], int(argv[6]) if len(argv) == 7 else 1)
    if len(argv) == 3 and argv[0] == '--jobs':
        return cmd_jobs(argv[1], argv[2])
    opts = {}
    it = iter(argv)
    for a in it:
        if a in ('--kind', '--seeds', '--count', '--seed', '--out'):
            opts[a[2:]] = next(it)
        else:
            sys.exit(__doc__)
    if set(opts) != {'kind', 'seeds', 'count', 'seed', 'out'} or opts['kind'] not in KINDS:
        sys.exit(__doc__)
    cases = run_job({'kind': opts['kind'], 'seeds': opts['seeds'], 'count': int(opts['count']), 'seed': int(opts['seed'])})
    os.makedirs(os.path.dirname(os.path.abspath(opts['out'])), exist_ok=True)
    with open(opts['out'], 'w', encoding='ascii') as f:
        for c in cases:
            f.write(line_of(c))
    if opts['kind'] == 'reader':
        ok = sum(1 for c in cases if c['ok'])
        print('reader %s: %d cases, ok=%d error=%d' % (opts['seeds'], len(cases), ok, len(cases) - ok))
    else:
        print('%s %s: %d cases' % (opts['kind'], opts['seeds'], len(cases)))


if __name__ == '__main__':
    main(sys.argv[1:])
