#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""screen.py: the determinism screen of the acceptance scenarios (spec 5.8.5, contract 5.1, 5.4 G0 stage 4, Q1, amendments 42, 60, 79).

Runs inside the noble sandbox (host/tools/kc_ref/kc_noble.sh), cwd = the worktree copy root:

  screen.py --scenario <scenario.json> --ref <dir> --seeds 1-5 --jitter-ms 30 --out <dir> [--inputs <KC_INPUTS dir>]
  screen.py summarize --screens <dir> --out <file>
  screen.py summarize --committed <acceptance.json>

The first form runs the scenario once per seed on the real clock (`kc_ref.py --real-time --jitter-ms J --jitter-seed <seed>`, sequentially, each
into <out>/seed<n>/), normalises the result and compares it with the virtual reference <dir> (the normalised output directory of the scenario,
the one that holds m.jsonl) under the pass rule, on the channels m and m2 that the scenario's own `channels` field lists. One stdout line per
seed:

  screen <id> seed <n> class-equal [ok]
  screen <id> seed <n> diverges <class> at index <i> [ok]

A divergence is data, not a failure: <class> is the first failing class of the comparison (a class of m2 reads `m2/<class>`; a whole-channel rule
reads `derived`, `queues` or `m2/rpi`, `m2/queues` and prints index 0). <out>/screen.json is `{"id","seeds","accepted","divergence"}`: accepted
when every seed was class-equal, `divergence` counts per class the seeds in which that class failed. Exit 0 whatever the verdict; 2 usage or
input error; 3 harness error (kc_ref failed, the files could not be normalised or compared): `[FAIL: harness error]` is printed and no
screen.json is left behind.

`summarize --screens <dir>` merges the screen.json of every <dir>/<id>/ (a subdirectory without one is a screen that never finished and is
skipped: the caller counts the ids) into <file>, `{"<id>": {"accepted": <bool>, "divergence": {<class>: <n>}}}` as canonical JSON (sorted keys,
no spaces, one newline); stdout is `acceptance <id> accepted|excluded [ok]` per scenario in sorted id order, then `acceptance <n> scenarios [ok]`.
`summarize --committed <file>` prints `committed <id> accepted|excluded` per entry of a committed acceptance.json, ids sorted. Both exit 3 on a
malformed file.
"""
import argparse
import json
import math
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import kc_scn  # noqa: E402
CMP = os.path.normpath(os.path.join(HERE, '..', 'kc_cmp'))
if CMP not in sys.path:
    sys.path.insert(0, CMP)
import allow as allow_mod  # noqa: E402
import kc_chan  # noqa: E402
import kc_cmp  # noqa: E402
import manifest as manifest_mod  # noqa: E402

KC_REF = os.path.join(HERE, 'kc_ref.py')
CLASS_FAIL = re.compile(r'^kc_cmp (m2?) (\S+)\s+FAIL at class index (\d+): .*\[FAIL: ')
RULE_FAIL = re.compile(r'^kc_cmp (m2?) (\S+) FAIL: .*\[FAIL: ')


class UsageError(Exception):
    pass


class HarnessError(Exception):
    pass


def eprint(msg):
    print('screen: %s' % msg, file=sys.stderr)


def canonical(obj):
    return json.dumps(obj, sort_keys=True, separators=(',', ':'), ensure_ascii=True) + '\n'


def parse_seeds(text):
    """'1-5', '3', '1,4,7-9': positive whole numbers, each once, in the order written."""
    seeds = []
    for part in text.split(','):
        m = re.fullmatch(r'(\d+)(?:-(\d+))?', part)
        if not m:
            raise UsageError('--seeds must look like 1-5 or 1,3,7-9 (got %r)' % text)
        lo = int(m.group(1))
        hi = lo if m.group(2) is None else int(m.group(2))
        if lo < 1 or hi < lo:
            raise UsageError('--seeds: bad range %r' % part)
        seeds += range(lo, hi + 1)
    if len(set(seeds)) != len(seeds):
        raise UsageError('--seeds names a seed twice (%r)' % text)
    return seeds


def failures(lines):
    """[(key, index)] of the failing classes and whole-channel rules of kc_cmp's stdout, in the order printed (m before m2)."""
    out = []
    for line in lines:
        m = CLASS_FAIL.match(line)
        if m:
            out.append((m.group(2) if m.group(1) == 'm' else 'm2/' + m.group(2), int(m.group(3))))
            continue
        m = RULE_FAIL.match(line)
        if m:
            out.append((m.group(2) if m.group(1) == 'm' else 'm2/' + m.group(2), 0))
    return out


def run_seed(scn, args, seed, ref, dict_path, channels):
    """One real run, normalised and compared; returns the list of (class, index) failures ([] = class-equal). Raises HarnessError."""
    out = os.path.join(args.out, 'seed%d' % seed)
    cmd = [sys.executable, KC_REF, '--scenario', args.scenario, '--out', out, '--real-time', '--jitter-ms', repr(args.jitter_ms),
           '--jitter-seed', str(seed), '--channels', ','.join(channels)]
    if args.inputs:
        cmd += ['--inputs', args.inputs]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise HarnessError('kc_ref exit %d: %s' % (r.returncode, r.stderr.strip()[-600:]))
    got = os.path.join(out, scn['id'])
    try:
        kc_chan.normalise_dir(got, dict_path)
        lines, rc = kc_cmp.compare(ref, got, channels)
    except (kc_cmp.Usage, kc_cmp.Stale, kc_chan.ChanError, allow_mod.AllowError, manifest_mod.ManifestError, OSError) as e:
        raise HarnessError('%s: %s' % (type(e).__name__, getattr(e, 'lines', None) or e))
    if rc == 0:
        return []
    found = failures(lines)
    if rc != 1 or not found:
        raise HarnessError('kc_cmp compare exit %d without a failing class:\n%s' % (rc, '\n'.join(lines[-8:])))
    return found


def screen(args):
    try:
        seeds = parse_seeds(args.seeds)
        if not (math.isfinite(args.jitter_ms) and args.jitter_ms >= 0):
            raise UsageError('--jitter-ms must be a finite number of at least 0')
        try:
            kc_scn.validate(args.scenario)
            scn = kc_scn.load(args.scenario)
        except kc_scn.ScnError as e:
            raise UsageError(str(e))
        if not os.path.isfile(os.path.join(args.ref, 'm.jsonl')):
            raise UsageError('--ref %s holds no m.jsonl' % args.ref)
    except UsageError as e:
        eprint(e)
        return 2
    inputs = args.inputs or os.environ.get('KC_INPUTS', '/shared/home/hpc/ratos-esp/kc/inputs')
    dict_path = os.path.join(inputs, 'dict', '%s.dict' % scn['dict'])
    if not os.path.isfile(dict_path):
        eprint('missing input %s' % dict_path)
        return 2
    channels = [c for c in scn['channels'] if c in ('m', 'm2')]
    if not channels:
        eprint('%s lists neither m nor m2 in channels' % scn['id'])
        return 2
    sid = scn['id']
    os.makedirs(args.out, exist_ok=True)
    verdict = os.path.join(args.out, 'screen.json')
    if os.path.lexists(verdict):
        os.unlink(verdict)                          # an earlier run's verdict must never outlive a run that died
    divergence = {}
    for seed in seeds:
        try:
            found = run_seed(scn, args, seed, args.ref, dict_path, channels)
        except HarnessError as e:
            print('screen %s seed %d [FAIL: harness error]' % (sid, seed), flush=True)
            eprint(e)
            return 3
        if not found:
            print('screen %s seed %d class-equal [ok]' % (sid, seed), flush=True)
            continue
        print('screen %s seed %d diverges %s at index %d [ok]' % (sid, seed, found[0][0], found[0][1]), flush=True)
        for key in dict.fromkeys(k for k, _ in found):
            divergence[key] = divergence.get(key, 0) + 1
    with open(verdict, 'w', encoding='ascii') as f:
        f.write(canonical({'id': sid, 'seeds': seeds, 'accepted': not divergence, 'divergence': divergence}))
    return 0


def read_acceptance_entry(where, v):
    if (not isinstance(v, dict) or not isinstance(v.get('accepted'), bool) or not isinstance(v.get('divergence'), dict)
            or not all(isinstance(c, int) and not isinstance(c, bool) for c in v['divergence'].values())):
        raise HarnessError('%s: not {"accepted": <bool>, "divergence": {<class>: <n>}}' % where)
    return {'accepted': v['accepted'], 'divergence': v['divergence']}


def read_json(path):
    try:
        with open(path, 'rb') as f:
            return json.loads(f.read().decode('utf-8'))
    except (OSError, ValueError) as e:
        raise HarnessError('cannot read %s: %s' % (path, e))


def verdict_word(accepted):
    return 'accepted' if accepted else 'excluded'


def by_name(ids):
    return sorted(ids, key=lambda s: s.encode())


def summarize(args):
    try:
        if args.committed is not None:
            data = read_json(args.committed)
            if not isinstance(data, dict):
                raise HarnessError('%s: not an object of scenario ids' % args.committed)
            for sid in by_name(data):
                print('committed %s %s' % (sid, verdict_word(read_acceptance_entry('%s: %s' % (args.committed, sid), data[sid])['accepted'])))
            return 0
        if not os.path.isdir(args.screens):
            eprint('%s is not a directory' % args.screens)
            return 2
        merged = {}
        for sid in by_name(os.listdir(args.screens)):
            path = os.path.join(args.screens, sid, 'screen.json')
            if not os.path.isfile(path):
                continue                            # a screen that never finished; the caller checks the ids against the corpus
            d = read_json(path)
            if not isinstance(d, dict) or d.get('id') != sid:
                raise HarnessError('%s: "id" is not %r' % (path, sid))
            merged[sid] = read_acceptance_entry(path, d)
        with open(args.out, 'w', encoding='ascii') as f:
            f.write(canonical(merged))
        for sid in by_name(merged):
            print('acceptance %s %s [ok]' % (sid, verdict_word(merged[sid]['accepted'])))
        print('acceptance %d scenarios [ok]' % len(merged))
        return 0
    except HarnessError as e:
        eprint(e)
        return 3


class _Parser(argparse.ArgumentParser):
    def error(self, message):
        self.print_usage(sys.stderr)
        eprint(message)
        raise SystemExit(2)


def main(argv=None):
    argv = sys.argv[1:] if argv is None else list(argv)
    try:
        if argv[:1] == ['summarize']:
            p = _Parser(prog='screen.py summarize')
            g = p.add_mutually_exclusive_group(required=True)
            g.add_argument('--screens')
            g.add_argument('--committed')
            p.add_argument('--out')
            a = p.parse_args(argv[1:])
            if (a.screens is None) != (a.out is None):
                p.error('--screens and --out go together, --committed stands alone')
            return summarize(a)
        p = _Parser(prog='screen.py', description=__doc__.split('\n')[0])
        p.add_argument('--scenario', required=True)
        p.add_argument('--ref', required=True)
        p.add_argument('--seeds', default='1-5')
        p.add_argument('--jitter-ms', type=float, default=30.0)
        p.add_argument('--out', required=True)
        p.add_argument('--inputs')
        return screen(p.parse_args(argv))
    except SystemExit as e:
        return e.code if isinstance(e.code, int) else 2


if __name__ == '__main__':
    sys.exit(main())
