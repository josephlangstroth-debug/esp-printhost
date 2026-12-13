#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Differential of the virtual poller: vtime.VPoll (a real select.poll over real pipes, P0) runs scripted sequences, and vp_cpp.cpp (tool kc_vp_run)
# replays the same sequences through ph::kc::VirtualPoller and ph::kc::Feed (P2); the two outputs must be byte equal (G3 stage 4).
#   python vp_py.py NSCN OUTDIR ALLOW_EMPTY ALLOW_MOD ALLOW_NULL_EOF
# Writes OUTDIR/spec.txt (the sequences), OUTDIR/py.txt (the Python results) and OUTDIR/feat.txt (four lines "FEAT <name> <n>": the number of
# sequences whose generated program holds the corner case: empty = an empty chunk, modify_after_eof = a modify of the feed registration after the
# end of input was injected, null_eof = a feed built without an end time, hup_without_in = a poll that reported the hang-up of a registration
# without the in flag). The generator counts them, the comparison does not, so that a run whose corner generators never fire cannot pass as equal.
# A feed without an end time ends at its last chunk in Python; the spec carries that time as eof, the mapping a caller of the C++ Feed makes.
import os, random, select, struct, sys, types
sys.dont_write_bytecode = True
ch = types.ModuleType('chelper')
ch.get_ffi = lambda: (None, types.SimpleNamespace(get_monotonic=lambda: 0.0))
sys.modules['chelper'] = ch
sys.path.insert(0, os.path.join(os.environ['KC_INPUTS'], 'klipper', 'klippy'))
sys.path.insert(0, os.path.join(os.environ['KC_SRC'], 'host', 'tools', 'kc_ref'))
import vtime

def bits(x): return '%016x' % struct.unpack('<Q', struct.pack('<d', float(x)))[0]
def hx(x): return float(x).hex()

nscn, outdir = int(sys.argv[1]), sys.argv[2]
allow_empty, allow_mod, allow_null_eof = int(sys.argv[3]), int(sys.argv[4]), int(sys.argv[5])
spec = open(os.path.join(outdir, 'spec.txt'), 'w')
res = open(os.path.join(outdir, 'py.txt'), 'w')
POLLIN, POLLHUP = select.POLLIN, select.POLLHUP
MS = [0, 0, 1, 2, 3, 9, 13, 18, 100, 250, 1000]
FEATURES = ['empty', 'modify_after_eof', 'null_eof', 'hup_without_in']
count = dict((name, 0) for name in FEATURES)

for sid in range(1, nscn + 1):
    r = random.Random(1000 + sid)
    rn = random.Random(5000 + sid)          # its own stream: the switch for the null end time leaves the other draws as they are
    has = dict((name, False) for name in FEATURES)
    t0 = r.choice([0.0, 0.1, 0.25, 1.0, 3.7])
    rtf = r.choice([0.0, 0.5, 2.5, 5.0])
    rounding = r.random() < 0.4
    nch = r.randint(0, 5)
    ats, last = [], 0.0
    for _ in range(nch):
        last = round(last + r.choice([0.0, 0.001, 0.0004, 0.0123, 0.25, 0.5, 1.7]) + (r.random() * 0.01 if r.random() < 0.3 else 0.0), 6)
        ats.append(last)
    chunks = []
    for at in ats:
        n = r.randint(1, 20)
        if allow_empty and r.random() < 0.2:
            n = 0
        chunks.append((at, bytes([65 + (len(chunks) % 26)]) * n))
    has['empty'] = any(len(data) == 0 for _, data in chunks)
    lastat = ats[-1] if ats else 0.0
    eof = lastat + r.choice([0.0, 0.0, 0.0005, 0.3, 2.0])
    null_eof = bool(allow_null_eof) and rn.random() < 0.2
    if null_eof:
        eof = lastat                         # what the reference derives itself, and what a caller of the C++ Feed passes
        has['null_eof'] = True
    reg0 = 1 if r.random() < 0.8 else 0
    spec.write('SCN %d %s %s %d %s %d %d\n' % (sid, hx(t0), hx(rtf), 1 if rounding else 0, hx(eof), reg0, len(chunks)))
    for at, data in chunks:
        spec.write('CH %s %d\n' % (hx(at), len(data)))
    res.write('SCN %d\n' % sid)

    vr = vtime.VirtualReactor()
    vr.now = t0
    feed = vtime.Feed(rtf, chunks, None if null_eof else eof, None)
    feed.ready_t0 = t0
    vr.feed = feed
    vr.feed_rounding = 'ms' if rounding else 'exact'
    os.set_blocking(feed.rfd, False)
    ar, aw = os.pipe()
    os.set_blocking(ar, False)
    os.set_blocking(aw, False)
    poll = vr._poll
    poll.register(ar, POLLIN | POLLHUP)
    regd = False
    in_on = True
    if reg0:
        poll.register(feed.rfd, POLLIN | POLLHUP)
        regd = True
    pending_read = False
    for _ in range(r.randint(8, 40)):
        if pending_read:
            pending_read = False
            if r.random() < 0.85:
                n = r.choice([1, 3, 4096])
                try:
                    data = os.read(feed.rfd, n)
                except BlockingIOError:
                    data = b''
                spec.write('read %d\n' % n)
                res.write('R %d %d\n' % (n, len(data)))
                continue
        k = r.random()
        if k < 0.55:
            ms = r.choice(MS) if r.random() < 0.85 else r.randint(1, 1000)
            ev = poll.poll(ms)
            names = ''
            for fd, mask in ev:
                if fd == ar:
                    names += 'A'
                    os.read(ar, 4096)
                elif fd == feed.rfd:
                    names += 'F'
                    if (mask & POLLHUP) and not (mask & POLLIN) and not in_on:
                        has['hup_without_in'] = True
                else:
                    names += '?'
            spec.write('poll %d\n' % ms)
            res.write('P %d %s %s\n' % (ms, bits(vr.now), names or '-'))
            if 'F' in names:
                pending_read = True
        elif k < 0.63:
            s = r.choice([0.001, 0.0004, 0.3, r.random() * 0.05])
            vr.now = vr.now + s
            spec.write('adv %s\n' % hx(s))
            res.write('T %s\n' % bits(vr.now))
        elif k < 0.71:
            os.write(aw, b'.')
            spec.write('wake\n')
        elif k < 0.79:
            if regd:
                poll.unregister(feed.rfd)
                regd = False
                spec.write('unreg\n')
            else:
                poll.register(feed.rfd, POLLIN | POLLHUP)
                regd = True
                in_on = True
                spec.write('reg\n')
        elif allow_mod and regd and k < 0.9:
            b = r.random() < 0.5
            if feed.wfd is None:             # the end of input has been injected: the write end is closed
                has['modify_after_eof'] = True
            poll.modify(feed.rfd, POLLHUP | (POLLIN if b else 0))
            in_on = b
            spec.write('mod %d\n' % (1 if b else 0))
    res.write('END %d %s\n' % (sid, bits(vr.now)))
    for name in FEATURES:
        if has[name]:
            count[name] += 1
    feed.close()
    os.close(ar)
    os.close(aw)

spec.close()
res.close()
with open(os.path.join(outdir, 'feat.txt'), 'w') as f:
    for name in FEATURES:
        f.write('FEAT %s %d\n' % (name, count[name]))
