#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Real-chain corpus: the owner's Configurator output, variants, derived chains and the oracle root (plan task 3).

Everything generated here lives under the gitignored host/test/cfg/ref/chains/ (chains) and host/test/cfg/golden/chains/
(the real Klipper result of each chain). Committed: corpus.json (names, kinds, counts), corpus.sha256 (hashes of every
generated file) and this script. No RatOS text is ever written to a committed file.

  python3 -I -X utf8 make_corpus.py --update      build chains and goldens (<name>.json and <name>.pins.json) from the sources, write corpus.json and corpus.sha256
  python3 -I -X utf8 make_corpus.py --pins        rewrite only the <name>.pins.json goldens from the chains on disk (also runs on the cluster)
  python3 -I -X utf8 make_corpus.py --goldens     rewrite only the <name>.json chain goldens from the chains on disk (no Configurator sources needed, runs on the
                                                  cluster) and say per chain whether the file changed; each file is replaced by a rename, never written in place
  python3 -I -X utf8 make_corpus.py --macros      write golden/macros/<name>.json (the macros_raw shape, real configfile) and <name>.tracker.json
                                                  (oracle_specs.py --chain: specs, tracker, errors) for every chain that loads; needs jinja2 (it runs the
                                                  oracle venv python as a subprocess), so run it on the cluster (tools/jogelab-py.sh)
  python3 -I -X utf8 make_corpus.py --macros-worker IN OUT   the same for the chain names listed in IN (one per line); OUT gets one JSON line per
                                                  chain {name, macros, tracker} (tools/jogelab-shard.sh splits the 19 chains over the nodes)
  python3 -I -X utf8 make_corpus.py --macros-install OUT     write the golden/macros files from the joined OUT of --macros-worker
  python3 -I -X utf8 make_corpus.py --check       verify hashes, re-run the oracle on every chain and compare with the goldens, and regenerate golden/macros
                                                  (<name>.json and <name>.tracker.json, as --macros does, in the venv python) and compare them byte for byte;
                                                  --check --no-macros leaves the macros out (a laptop without jinja2)
  python3 -I -X utf8 make_corpus.py --generate    run the Configurator (cluster) for each GENERATED entry that has no chain yet
                                                  (needs ssh jogelab; a failed generation is recorded as kind "failed")

Sources: the Configurator output of the stage-2 workspace (STAGE below; outside every repository, see its README.txt),
the pinned tree (fetch_tree.py) and host/test/ratos/ref/config (fetch_refs.py).
Each chain directory is real (no symlink): printer.cfg, RatOS.cfg, ratos-variables.cfg (and whatever else the Configurator
wrote) plus RatOS/, a copy of the *.cfg files of the tree (the other 563 files of the tree are images, scripts and JSON that
the reader never opens; copying all 286 MB into 20 scratch trees in RAM would not pay).
"""
import hashlib, json, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), 'ratos_oracle'))
import common, fetch_tree, oracle_pins, oracle_reader
import contexts

HOST = common.HOST
CHAINS = os.path.join(HOST, 'test', 'cfg', 'ref', 'chains')
ORACLE_ROOT = os.path.join(HOST, 'test', 'cfg', 'ref', 'oracle-root')
TREE = fetch_tree.TREE
GOLDEN = os.path.join(HOST, 'test', 'cfg', 'golden', 'chains')
GOLDEN_MACROS = os.path.join(HOST, 'test', 'cfg', 'golden', 'macros')
VENV_PY = os.path.join(HOST, 'tools', 'ratos_oracle', '.venv', 'bin', 'python')
CORPUS_JSON = os.path.join(HERE, 'corpus.json')
CORPUS_SHA = os.path.join(HERE, 'corpus.sha256')
REF_CONFIG = os.path.join(HOST, 'test', 'ratos', 'ref', 'config')
STAGE = os.environ.get('CFG_STAGE', os.path.expanduser('~/klipper-esp32-full/stage2-groundwork/configurator'))

STORED = [
    ('owner', "the owner's own answers (SKR 2 F429, LGX Lite on E1, Dragonfly, physical X/Y endstops, SuperPINDA, 2-pin fans)"),
    ('baseline', 'the owner answers with the wizard default 4-pin part fan'),
    ('variant-extruder-e0', 'baseline with the extruder motor on slot E0'),
    ('variant-hotend-rapido-uhf', 'baseline with the Rapido UHF hotend'),
]
DERIVED = [('owner', '+include'), ('owner', '+block'), ('owner', '+crlf'),
           ('baseline', '+include'), ('baseline', '+block'), ('baseline', '+crlf')]
DERIVED_WHAT = {
    '+include': 'printer.cfg gets a last line including a custom directory glob; the directory exists and is empty',
    '+block': 'printer.cfg gets an autosave block written by the real ConfigAutoSave (probe z offset, input shaper frequency, PID heater values)',
    '+crlf': 'every line end of printer.cfg is CR LF (a Windows upload)',
}
# (name, overrides file in STAGE/choices, the answers in words)
GENERATED = [
    ('gen-sensorless-x', 'sensorless X endstop, owner answers otherwise'),
    ('gen-sensorless-y', 'sensorless Y endstop, owner answers otherwise'),
    ('gen-accel-sbc', 'X and Y accelerometers wired to the host computer'),
    ('gen-accel-controlboard', 'X and Y accelerometers wired to the control board'),
    ('gen-toolboard', 'a toolboard (EBB36) carries the toolhead'),
    ('gen-filament-sensor', 'a filament sensor on the control board'),
    ('gen-3z-toolboard-ebb42', 'a toolboard (EBB42) so the control board uses its 3-Z file'),
    ('gen-4pin-fans', 'part, hotend and controller fans all 4-pin'),
]
BLOCK_SETS = [('probe', 'z_offset', '0.825'), ('input_shaper', 'shaper_freq_x', '56.4'),
              ('extruder', 'control', 'pid'), ('extruder', 'pid_kp', '22.865')]


def sha_file(p):
    return fetch_tree.sha256_file(p)


def rm(p):
    if os.path.isdir(p) and not os.path.islink(p):
        shutil.rmtree(p)
    elif os.path.lexists(p):
        os.remove(p)


def copy_tree_cfg(dst):
    """RatOS/ of a chain: the *.cfg files of the tree, same relative paths."""
    for rel in fetch_tree.walk(TREE):
        if rel.endswith('.cfg'):
            d = os.path.join(dst, rel)
            os.makedirs(os.path.dirname(d), exist_ok=True)
            shutil.copyfile(os.path.join(TREE, rel), d)


def copy_dir(src, dst):
    rm(dst)
    shutil.copytree(src, dst, symlinks=False)


def build_stored(name):
    d = os.path.join(CHAINS, name)
    rm(d)
    os.makedirs(d)
    src = os.path.join(STAGE, 'out', name)
    if not os.path.isdir(src):
        raise SystemExit('missing %s' % src)
    for f in sorted(os.listdir(src)):
        shutil.copyfile(os.path.join(src, f), os.path.join(d, f))
    copy_tree_cfg(os.path.join(d, 'RatOS'))


def ensure_ratos_dir(d):
    rd = os.path.join(d, 'RatOS')
    rm(rd)
    copy_tree_cfg(rd)


def build_oracle_root():
    rm(ORACLE_ROOT)
    shutil.copytree(REF_CONFIG, ORACLE_ROOT, symlinks=False)
    with open(os.path.join(ORACLE_ROOT, 'RatOS.cfg'), 'w', encoding='utf-8', newline='') as f:
        f.write(contexts.root_config_text())


def build_derived(base, kind):
    name = base + kind
    d = os.path.join(CHAINS, name)
    copy_dir(os.path.join(CHAINS, base), d)
    pc = os.path.join(d, 'printer.cfg')
    with open(pc, 'rb') as f:
        data = f.read()
    if kind == '+include':
        if not data.endswith(b'\n'):
            data += b'\n'
        data += b'[include custom/*.cfg]\n'
        os.makedirs(os.path.join(d, 'custom'))
    elif kind == '+crlf':
        data = data.replace(b'\r\n', b'\n').replace(b'\n', b'\r\n')
    elif kind == '+block':
        scratch = common.scratch_dir()
        try:
            work = os.path.join(scratch, 'c')
            shutil.copytree(d, work)
            text = common.real_save(os.path.join(work, 'printer.cfg'), BLOCK_SETS, [])
            data = text.encode('utf-8')
        finally:
            shutil.rmtree(scratch, ignore_errors=True)
    with open(pc, 'wb') as f:
        f.write(data)


def run_chain(chain_dir, main):
    """The real reader over a scratch copy of the whole chain (texts map the scratch path to /v)."""
    scratch = common.scratch_dir()
    try:
        base = os.path.join(scratch, 'c')
        shutil.copytree(chain_dir, base)
        return oracle_reader.load_real(os.path.join(base, main), lambda t: t.replace(base, '/v'))
    finally:
        shutil.rmtree(scratch, ignore_errors=True)


def counts(res):
    secs = res['sections']
    names = [s['name'] for s in secs]
    return {
        'files_read': len(res['files']),
        'sections': len(secs),
        'options': sum(len(s['options']) for s in secs),
        'macros': sum(1 for n in names if n.startswith('gcode_macro ')),
        'delayed': sum(1 for n in names if n.startswith('delayed_gcode ')),
        'kinds': len(set(n.split(None, 1)[0] for n in names)),
        'ok': res['ok'],
        'error_class': None if res['error'] is None else res['error']['class'],
    }


def generated_files(name):
    """Paths (relative to CHAINS) of every file whose hash goes into corpus.sha256: all but the tree copy RatOS/."""
    root = CHAINS if name != 'oracle-root' else os.path.dirname(ORACLE_ROOT)
    d = os.path.join(root, name)
    out = []
    for rel in fetch_tree.walk(d):
        if name != 'oracle-root' and rel.startswith('RatOS/'):
            continue
        out.append(rel)
    return d, out


def main_of(name):
    return 'RatOS.cfg' if name == 'oracle-root' else 'printer.cfg'


def chain_dir(name):
    return ORACLE_ROOT if name == 'oracle-root' else os.path.join(CHAINS, name)


def read_corpus():
    try:
        with open(CORPUS_JSON, encoding='utf-8') as f:
            return json.load(f)
    except OSError:
        return {'entries': []}


def entry_list():
    """(name, kind, choices words) of every entry that has a chain on disk, in corpus order."""
    out = [(n, 'stored', w) for n, w in STORED]
    out.append(('oracle-root', 'oracle-root', 'the synthetic root configuration of the macro oracle over host/test/ratos/ref/config'))
    out += [(b + k, 'derived', DERIVED_WHAT[k] + ' (of %s)' % b) for b, k in DERIVED]
    out += [(n, 'generated', w) for n, w in GENERATED if os.path.isdir(os.path.join(CHAINS, n))]
    return out


def do_update():
    problems = fetch_tree.verify(TREE)
    if problems:
        raise SystemExit('tree differs from ratos_tree.sha256 (run fetch_tree.py): %s' % problems[0])
    os.makedirs(CHAINS, exist_ok=True)
    os.makedirs(GOLDEN, exist_ok=True)
    for n, _ in STORED:
        build_stored(n)
    build_oracle_root()
    for n, _ in GENERATED:
        d = os.path.join(CHAINS, n)
        if os.path.isdir(d):
            ensure_ratos_dir(d)
    for b, k in DERIVED:
        build_derived(b, k)
    old = read_corpus()
    entries, shas = [], []
    for name, kind, words in entry_list():
        res = run_chain(chain_dir(name), main_of(name))
        with open(os.path.join(GOLDEN, name + '.json'), 'w', encoding='utf-8', newline='\n') as f:
            f.write(common.canon(res) + '\n')
        with open(os.path.join(GOLDEN, name + '.pins.json'), 'w', encoding='utf-8', newline='\n') as f:
            f.write(common.canon(oracle_pins.run_chain(chain_dir(name), main_of(name))) + '\n')
        e = {'name': name, 'kind': kind, 'choices': words}
        e.update(counts(res))
        entries.append(e)
        d, rels = generated_files(name)
        pre = 'chains/%s/' % name if name != 'oracle-root' else 'oracle-root/'
        for rel in rels:
            shas.append('%s  %s%s' % (sha_file(os.path.join(d, rel)), pre, rel))
        print('%-28s %-11s files %3d sections %3d options %4d ok %s' % (name, kind, e['files_read'], e['sections'], e['options'], e['ok']))
    for e in old.get('entries', []):
        if e.get('kind') == 'failed' and e['name'] not in [x['name'] for x in entries]:
            entries.append(e)
    write_corpus(entries, shas)


def do_pins():
    """Rewrite only golden/chains/<name>.pins.json from the chains on disk (no Configurator sources needed, so it runs on the cluster)."""
    os.makedirs(GOLDEN, exist_ok=True)
    for name, kind, words in entry_list():
        res = oracle_pins.run_chain(chain_dir(name), main_of(name))
        with open(os.path.join(GOLDEN, name + '.pins.json'), 'w', encoding='utf-8', newline='\n') as f:
            f.write(common.canon(res) + '\n')
        n_alias = sum(len(c['aliases']) for c in res['state'].values())
        n_res = sum(len(c['reserved']) for c in res['state'].values())
        print('%-28s chips %d objects %d aliases %d reserved %d tracker %d error %s' % (
            name, len(res['chips']), len(res['objects']), n_alias, n_res, len(res['tracker']), res['error']))


def do_goldens():
    """Rewrite only golden/chains/<name>.json (the reader results, warnings included) from the chains on disk. A new file replaces the old one by
    rename, so another worktree that shares the old inode through a hard link keeps its bytes."""
    os.makedirs(GOLDEN, exist_ok=True)
    for name, kind, words in entry_list():
        res = run_chain(chain_dir(name), main_of(name))
        path = os.path.join(GOLDEN, name + '.json')
        text = common.canon(res) + '\n'
        try:
            with open(path, encoding='utf-8') as f:
                same = f.read() == text
        except OSError:
            same = False
        tmp = path + '.new'
        with open(tmp, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
        os.replace(tmp, path)
        print('%-28s warnings %d %s' % (name, len(res['warnings']), 'unchanged' if same else 'CHANGED'))


def macros_for(name):
    """(macros_raw text, tracker file text) of one chain from the real configfile and the real GCodeMacro and DelayedGcode classes,
    each in its own venv-python subprocess (they need jinja2)."""
    def run(args):
        r = subprocess.run([VENV_PY, '-I', '-X', 'utf8'] + args, capture_output=True, text=True, timeout=1800)
        if r.returncode != 0:
            raise SystemExit('%s: %s' % (name, (r.stdout + r.stderr).strip()[-400:]))
        return r.stdout
    scratch = common.scratch_dir()
    try:
        out = os.path.join(scratch, 'macros_raw.json')
        run([os.path.join(HERE, 'export_chain_macros.py'), chain_dir(name), out, main_of(name)])
        with open(out, encoding='utf-8') as f:
            raw = f.read()
    finally:
        shutil.rmtree(scratch, ignore_errors=True)
    tracker = run([os.path.join(HERE, 'oracle_specs.py'), '--chain', chain_dir(name), main_of(name)])
    return raw, tracker


def chain_loaded(name):
    try:
        with open(os.path.join(GOLDEN, name + '.json'), encoding='utf-8') as f:
            return json.load(f)['ok']
    except OSError:
        return False


def macros_worker_lines(names):
    for name in names:
        if not chain_loaded(name):
            print('%s: skipped (the chain does not load)' % name, file=sys.stderr)
            continue
        raw, tracker = macros_for(name)
        yield json.dumps({'name': name, 'macros': raw, 'tracker': tracker}, ensure_ascii=True, separators=(',', ':'))


def install_macros(lines):
    os.makedirs(GOLDEN_MACROS, exist_ok=True)
    n = 0
    for line in lines:
        if not line.strip():
            continue
        e = json.loads(line)
        for suffix, text in ((e['name'] + '.json', e['macros']), (e['name'] + '.tracker.json', e['tracker'])):
            with open(os.path.join(GOLDEN_MACROS, suffix), 'w', encoding='utf-8', newline='\n') as f:
                f.write(text)
        doc = json.loads(e['macros'])
        trk = json.loads(e['tracker'])
        print('%-28s macros %3d delayed %d tracker %4d errors %d' % (e['name'], len(doc['macros']), len(doc['delayed']), len(trk['tracker']), len(trk['errors'])))
        n += 1
    print('macros goldens: %d chains' % n)


def do_macros():
    install_macros(list(macros_worker_lines([n for n, _, _ in entry_list()])))


def write_corpus(entries, shas):
    doc = {'tree_commit': fetch_tree.COMMIT, 'python': common.PYVER, 'entries': entries}
    with open(CORPUS_JSON, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(doc, f, indent=1)
        f.write('\n')
    with open(CORPUS_SHA, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# SHA-256 of every generated corpus file except the RatOS/ tree copies (those are checked by ratos_tree.sha256)\n')
        f.write('\n'.join(sorted(shas, key=lambda s: s.split('  ', 1)[1])) + '\n')


def check_macros_goldens(names, bad):
    """Regenerate golden/macros for every chain that loads and compare with the files on disk (the files are gitignored and unhashed, so this is
    their only verification), and flag files for chains that no longer exist."""
    n = 0
    for name in names:
        if not chain_loaded(name):
            continue
        raw, tracker = macros_for(name)
        for suffix, text in ((name + '.json', raw), (name + '.tracker.json', tracker)):
            try:
                with open(os.path.join(GOLDEN_MACROS, suffix), encoding='utf-8') as f:
                    if f.read() != text:
                        bad.append('macros golden differs: ' + suffix)
            except OSError:
                bad.append('macros golden missing: ' + suffix)
        n += 1
    known = set()
    for name in names:
        known.update((name + '.json', name + '.tracker.json'))
    try:
        for fn in sorted(os.listdir(GOLDEN_MACROS)):
            if fn not in known:
                bad.append('macros golden of no chain: ' + fn)
    except OSError:
        bad.append('golden/macros is missing')
    print('macros goldens regenerated and compared: %d chains' % n)


def do_check(with_macros=True):
    problems = fetch_tree.verify(TREE)
    if problems:
        raise SystemExit('tree differs from ratos_tree.sha256: %s' % problems[0])
    bad = []
    want = {}
    with open(CORPUS_SHA, encoding='utf-8') as f:
        for line in f:
            if line.startswith('#') or not line.strip():
                continue
            sha, p = line.rstrip('\n').split('  ', 1)
            want[p] = sha
    for name, kind, words in entry_list():
        d, rels = generated_files(name)
        pre = 'chains/%s/' % name if name != 'oracle-root' else 'oracle-root/'
        for rel in rels:
            k = pre + rel
            if k not in want:
                bad.append('not in corpus.sha256: ' + k)
            elif sha_file(os.path.join(d, rel)) != want.pop(k):
                bad.append('sha256 differs: ' + k)
        # the RatOS/ copy must equal the tree
        if name != 'oracle-root':
            for rel in fetch_tree.walk(os.path.join(d, 'RatOS')):
                if sha_file(os.path.join(d, 'RatOS', rel)) != sha_file(os.path.join(TREE, rel)):
                    bad.append('RatOS/%s differs from the tree in %s' % (rel, name))
    for k in want:
        if not k.startswith('chains/') or os.path.isdir(os.path.join(CHAINS, k.split('/')[1])):
            bad.append('listed but missing: ' + k)
    doc = read_corpus()
    byname = {e['name']: e for e in doc['entries']}
    for name, kind, words in entry_list():
        e = byname.get(name)
        res = run_chain(chain_dir(name), main_of(name))
        c = counts(res)
        if e is None:
            bad.append('not in corpus.json: ' + name)
            continue
        for k, v in c.items():
            if e.get(k) != v:
                bad.append('%s: %s is %r in corpus.json, %r now' % (name, k, e.get(k), v))
        try:
            with open(os.path.join(GOLDEN, name + '.json'), encoding='utf-8') as f:
                if f.read().rstrip('\n') != common.canon(res):
                    bad.append('golden differs: ' + name)
        except OSError:
            bad.append('golden missing: ' + name)
        try:
            with open(os.path.join(GOLDEN, name + '.pins.json'), encoding='utf-8') as f:
                if f.read().rstrip('\n') != common.canon(oracle_pins.run_chain(chain_dir(name), main_of(name))):
                    bad.append('pins golden differs: ' + name)
        except OSError:
            bad.append('pins golden missing: ' + name)
        print('%-28s %-11s files %3d sections %3d options %4d macros %3d delayed %d kinds %d ok %s' % (
            name, kind, c['files_read'], c['sections'], c['options'], c['macros'], c['delayed'], c['kinds'], c['ok']))
    if with_macros:
        check_macros_goldens([n for n, _, _ in entry_list()], bad)
    if bad:
        print('\n'.join(bad[:30]))
        raise SystemExit('corpus: %d problems' % len(bad))
    n_gen = sum(1 for e in doc['entries'] if e['kind'] == 'generated')
    n_der = sum(1 for e in doc['entries'] if e['kind'] == 'derived')
    n_fail = sum(1 for e in doc['entries'] if e['kind'] == 'failed')
    print('corpus ok: %d entries (%d generated, %d derived, %d failed)' % (len(doc['entries']), n_gen, n_der, n_fail))


def do_generate():
    doc = read_corpus()
    entries = [e for e in doc.get('entries', []) if e.get('kind') != 'failed']
    failed = {e['name']: e for e in doc.get('entries', []) if e.get('kind') == 'failed'}
    os.makedirs(CHAINS, exist_ok=True)
    for name, words in GENERATED:
        d = os.path.join(CHAINS, name)
        if os.path.isdir(d):
            continue
        ov = os.path.join(STAGE, 'choices', name + '.overrides.json')
        ch = os.path.join(STAGE, 'choices', name + '.choices.json')
        try:
            for cmd in (['--choices', 'v-minion', ov, ch], [ch, d]):
                r = subprocess.run([os.path.join(STAGE, 'generate.sh')] + cmd, capture_output=True, text=True, timeout=1800)
                if r.returncode != 0:
                    lines = [l for l in (r.stdout + r.stderr).splitlines() if l.strip()]
                    raise RuntimeError(lines[-1][:200] if lines else 'exit %d' % r.returncode)
            if not os.path.isfile(os.path.join(d, 'printer.cfg')) or not os.path.isfile(os.path.join(d, 'RatOS.cfg')):
                raise RuntimeError('no printer.cfg or RatOS.cfg written')
            nsec = sum(1 for l in open(os.path.join(d, 'printer.cfg'), encoding='utf-8') if l.startswith('['))
            print('%s: generated, printer.cfg has %d section lines' % (name, nsec))
        except Exception as e:
            rm(d)
            failed[name] = {'name': name, 'kind': 'failed', 'choices': words, 'error': str(e)}
            print('%s: FAILED: %s' % (name, e))
    entries += list(failed.values())
    doc['entries'] = entries
    with open(CORPUS_JSON, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(doc, f, indent=1)
        f.write('\n')


if __name__ == '__main__':
    a = sys.argv[1:]
    if a == ['--update']:
        do_update()
    elif a == ['--check']:
        do_check()
    elif a == ['--check', '--no-macros']:
        do_check(False)
    elif a == ['--goldens']:
        do_goldens()
    elif a == ['--pins']:
        do_pins()
    elif a == ['--macros']:
        do_macros()
    elif len(a) == 3 and a[0] == '--macros-worker':
        with open(a[1], encoding='utf-8') as f:
            names = [l.strip() for l in f if l.strip()]
        with open(a[2], 'w', encoding='utf-8', newline='\n') as f:
            for line in macros_worker_lines(names):
                f.write(line + '\n')
    elif len(a) == 2 and a[0] == '--macros-install':
        with open(a[1], encoding='utf-8') as f:
            install_macros(f.read().splitlines())
    elif a == ['--generate']:
        do_generate()
    else:
        sys.exit(__doc__)
