#!/usr/bin/env python3
# g3_gen.py SEED > script.trace : a random but always-terminating G3 trace script (see g3_trace.py for the format)
import random, sys
seed = int(sys.argv[1]); r = random.Random(seed)
def ms(lo, hi): return '%.3f' % (r.randint(lo, hi) / 1000.)
nt = r.randint(3, 7)
names = ['T%d' % i for i in range(nt)]
out = ['clock 0.0', 'maxpoll 3000', 'mutex M', 'comp C1', 'comp C2']
bodies = {}
def tsel(allow_never=True):
    k = r.random()
    if k < 0.30: return '+' + ms(1, 40)
    if k < 0.55: return 'm+' + ms(0, 40)
    if k < 0.70: return '@' + ms(1, 150)
    if k < 0.80: return 'now'
    return 'never' if allow_never else '+' + ms(1, 40)
def op(depth=0):
    k = r.random(); n = r.choice(names)
    if k < 0.12: return ['log x%d' % r.randint(0, 99)]
    if k < 0.34: return ['pause ' + tsel()]
    if k < 0.46: return ['lock M'] + (['pause ' + tsel(False)] if r.random() < .6 else []) + ['unlock M']
    if k < 0.58: return ['wait C%d %s dflt' % (r.randint(1, 2), tsel())]
    if k < 0.68: return ['complete C%d %d' % (r.randint(1, 2), r.randint(0, 9))]
    if k < 0.76: return ['upd %s %s' % (n, tsel())]
    if k < 0.82: return ['unreg ' + n]
    if k < 0.90 and depth < 1: return ['regtimer %s_%d %s LEAF' % (n, r.randint(0, 3), tsel(False))]
    if k < 0.94: return ['regcb CB%d %s LEAFCB' % (r.randint(0, 2), tsel(False))]
    if k < 0.97: return ['testlock M']
    return ['state']
for n in names:
    b = ['log start']
    for _ in range(r.randint(1, 5)): b += op()
    ret = r.random()
    b.append('return never' if ret < 0.6 else 'return +' + ms(1, 60))
    bodies['B' + n] = b
    out.append('timer %s @%s B%s' % (n, ms(0, 60), n))
out.append('timer STOP @0.400 BSTOP')
bodies['BSTOP'] = ['end', 'return never']
bodies['LEAF'] = ['log leaf', 'return never']
bodies['LEAFCB'] = ['log leafcb', 'result 3']
for k in range(r.randint(0, 3)):
    out.append('inject %d complete C%d %d' % (r.randint(2, 30), r.randint(1, 2), r.randint(0, 9)))
for name, b in bodies.items():
    out.append('body ' + name)
    for line in b: out.append('  ' + line)
    out.append('end_body')
print('\n'.join(out))
