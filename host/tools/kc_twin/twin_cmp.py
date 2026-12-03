# SPDX-License-Identifier: GPL-3.0-only
# Comparator of the random twin (task P1.17, contract 4.2 and 4.8): the reference of twin_gen.py against a kc_replay run of the same tape.
#
#   twin_cmp.py --ref-m F --got-m F --ref-digest F --got-digest F
#       per case: the ordered S-class payload bytes, then the digest fields msgs queue_step set_next_step_dir steps D_pay (and D_full,
#       D_batch when both sides hold a hash: the reference side has n/a, a real Klipper run has no batch boundaries).
#       prints "twin_cmp: <n> cases equal" (exit 0) or "twin_cmp: FAIL case <k> <what>" (exit 1).
#   twin_cmp.py --self-test            two outcomes (n/a against a hash: equal; a D_pay difference: FAIL), then "twin_cmp: self-test ok"
# Exit 2 on a usage error or an unreadable or malformed file. Standard library only.
import argparse
import json
import re
import sys

S_NAMES = ('queue_step', 'set_next_step_dir', 'reset_step_clock')
COUNT_FIELDS = ('msgs', 'queue_step', 'set_next_step_dir', 'steps')
HASH_FIELDS = ('D_pay', 'D_full', 'D_batch')
DIGEST_RE = re.compile(r'^digest scenario=(\S+) case=(\d+) ((?:\w+=\S+ ?)+)$')


class Bad(Exception):
    pass


def s_bytes(lines):
    """{case: [payload hex, ...]} of the S-class records (phase R and a step message name) of M-record lines, in file order."""
    out = {}
    for n, ln in enumerate(lines, 1):
        if not ln.strip():
            continue
        try:
            r = json.loads(ln)
            if r.get('phase') == 'R' and r['name'] in S_NAMES:
                out.setdefault(int(r.get('case', 0)), []).append(r['bytes'])
        except (ValueError, KeyError, TypeError, AttributeError) as e:
            raise Bad('M record line %d is malformed (%s)' % (n, e))
    return out


def digests(lines):
    """{case: {field: text}} of the 'digest ...' lines (other lines, such as dict_sha256=ok, are ignored)."""
    out = {}
    for ln in lines:
        if not ln.startswith('digest '):
            continue
        m = DIGEST_RE.match(ln.rstrip('\n'))
        if not m:
            raise Bad('malformed digest line: %s' % ln.rstrip('\n'))
        fields = dict(p.split('=', 1) for p in m.group(3).split())
        for f in COUNT_FIELDS + ('D_pay',):
            if f not in fields:
                raise Bad('digest line without %s: %s' % (f, ln.rstrip('\n')))
        out[int(m.group(2))] = fields
    return out


def compare(ref_m, got_m, ref_dg, got_dg):
    """(ok, text) for the four inputs given as lists of lines."""
    rm, gm = s_bytes(ref_m), s_bytes(got_m)
    rd, gd = digests(ref_dg), digests(got_dg)
    if not rd:
        raise Bad('the reference digest has no digest line')
    for k in sorted(set(rd) | set(gd)):
        if k not in rd or k not in gd:
            return False, 'twin_cmp: FAIL case %d digest line missing on the %s side' % (k, 'reference' if k not in rd else 'replay')
        rb, gb = rm.get(k, []), gm.get(k, [])
        if rb != gb:
            j = next((i for i in range(min(len(rb), len(gb))) if rb[i] != gb[i]), min(len(rb), len(gb)))
            return False, ('twin_cmp: FAIL case %d bytes (reference %d messages, replay %d; first difference at message %d)'
                           % (k, len(rb), len(gb), j))
        for f in COUNT_FIELDS + ('D_pay',):
            if rd[k][f] != gd[k][f]:
                return False, 'twin_cmp: FAIL case %d %s' % (k, f)
        for f in HASH_FIELDS[1:]:
            a, b = rd[k].get(f, 'n/a'), gd[k].get(f, 'n/a')
            if a != 'n/a' and b != 'n/a' and a != b:
                return False, 'twin_cmp: FAIL case %d %s' % (k, f)
    return True, 'twin_cmp: %d cases equal' % len(rd)


def read_lines(path):
    try:
        with open(path, 'rb') as f:
            return f.read().decode('ascii').splitlines()
    except (OSError, UnicodeDecodeError) as e:
        raise Bad('cannot read %s (%s)' % (path, e))


def self_test():
    h, h2 = 'a' * 64, 'b' * 64
    m = ['{"i":0,"q":null,"phase":"R","py":false,"name":"set_next_step_dir","bytes":"150e00","args":[],"case":0}',
         '{"i":1,"q":null,"phase":"R","py":false,"name":"queue_step","bytes":"160e0102","args":[],"case":0}']
    base = 'digest scenario=twin-x case=0 msgs=2 queue_step=1 set_next_step_dir=1 steps=2 D_pay=%s ' % h
    ref_dg = [base + 'D_full=n/a D_batch=n/a']
    # n/a against a hash: equal
    ok1, t1 = compare(m, m, ref_dg, ['dict_sha256=ok', base + 'D_full=%s D_batch=%s' % (h2, h2)])
    print(t1)
    # a D_pay difference: FAIL case 0 D_pay
    ok2, t2 = compare(m, m, ref_dg, [base.replace(h, h2) + 'D_full=n/a D_batch=n/a'])
    print(t2)
    # not printed: a byte difference, a missing case and two different real hashes
    ok3, t3 = compare(m, m[:1], ref_dg, ref_dg)
    ok4, t4 = compare(m, m, ref_dg, [])
    ok5, t5 = compare(m, m, [base + 'D_full=%s D_batch=n/a' % h], [base + 'D_full=%s D_batch=n/a' % h2])
    good = (ok1 and t1 == 'twin_cmp: 1 cases equal' and not ok2 and t2 == 'twin_cmp: FAIL case 0 D_pay' and not ok3 and ' bytes ' in t3
            and not ok4 and 'missing' in t4 and not ok5 and t5 == 'twin_cmp: FAIL case 0 D_full')
    print('twin_cmp: self-test ok' if good else 'twin_cmp: self-test FAILED')
    return 0 if good else 1


def main(argv):
    ap = argparse.ArgumentParser(prog='twin_cmp.py', add_help=False)
    for o in ('--ref-m', '--got-m', '--ref-digest', '--got-digest'):
        ap.add_argument(o)
    ap.add_argument('--self-test', action='store_true')
    try:
        a = ap.parse_args(argv)
    except SystemExit:
        a = None
    if a is not None and a.self_test:
        return self_test()
    if a is None or None in (a.ref_m, a.got_m, a.ref_digest, a.got_digest):
        print('usage: twin_cmp.py --ref-m F --got-m F --ref-digest F --got-digest F | --self-test', file=sys.stderr)
        return 2
    try:
        ok, text = compare(read_lines(a.ref_m), read_lines(a.got_m), read_lines(a.ref_digest), read_lines(a.got_digest))
    except Bad as e:
        print('twin_cmp: %s' % e, file=sys.stderr)
        return 2
    print(text)
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
