# SPDX-License-Identifier: GPL-3.0-only
# Virtual time for the reference runs: a PollReactor whose clock is a number (`now`) that only the poll call advances, a poll object that
# injects the scenario's G-code into a pipe at its arrival instant, and the Feed that holds the schedule. Contract 3.3 "VTB rules" 1-6
# (the rules the C++ VirtualPoller implements identically); starting material is poc/kc_ref_poc.py (F2 8.2).
#
#   Feed(ready_to_feed, chunks, eof_at, rounding)   chunks = [(at, bytes)], `at` and `eof_at` in seconds after t0 = ready_t0 + ready_to_feed;
#                                                   eof_at None = the instant of the last chunk. Owns the pipe: .rfd (read end), .wfd.
#                                                   .ready_t0 is None until the ready hook sets it (nothing arrives before that).
#   VPoll(vr)                                       the replacement for PollReactor._poll (register/modify/unregister/poll)
#   VirtualReactor(gc_checking=False)               PollReactor with .now as its clock; plain attributes set after construction by the
#                                                   launcher: limit (None), feed (None), cost_ms (0.0), cost_per_1000_steps_ms (0.0),
#                                                   feed_rounding ('exact'); .limit_hit is set before LimitReached is raised
#   LimitReached                                    the clock would pass `limit` (kc_ref exits 4)
#
# This module imports `reactor` (and so `chelper`) at module level but calls chelper.get_ffi() only in VirtualReactor.__init__ (through
# PollReactor.__init__), so a stub chelper on sys.path is enough to import it (contract amendment 23). It never reads a wall clock.
import fcntl
import math
import os
import select

import reactor


class LimitReached(Exception):
    pass


class Feed:
    def __init__(self, ready_to_feed, chunks, eof_at=None, rounding=None):
        self.ready_to_feed = float(ready_to_feed)
        self.chunks = sorted(((float(at), bytes(data)) for at, data in chunks), key=lambda c: c[0])      # stable: equal times keep order
        last = self.chunks[-1][0] if self.chunks else 0.0
        self.eof_at = last if eof_at is None else float(eof_at)
        if self.eof_at < last:
            raise ValueError('eof_at %r is before the last chunk at %r' % (self.eof_at, last))
        self.rounding = rounding            # None: the reactor's feed_rounding decides
        self.ready_t0 = None
        self.rfd, self.wfd = os.pipe()
        try:
            fcntl.fcntl(self.wfd, fcntl.F_SETPIPE_SZ, 1 << 20)       # a blocking write of a big chunk must not wait for a reader
        except OSError:
            pass
        self._events = [(at, data) for at, data in self.chunks] + [(self.eof_at, None)]      # data None = EOF
        self._next = 0

    def _arrival(self, k):
        return (self.ready_t0 + self.ready_to_feed) + self._events[k][0]

    def next_arrival(self):
        """Absolute time of the next event not yet injected, or None (before ready, or all injected)."""
        if self.ready_t0 is None or self._next >= len(self._events):
            return None
        return self._arrival(self._next)

    def inject_due(self, now):
        """VTB 1: write every chunk due at or before `now`, then close the write end when the EOF time is reached."""
        while self.ready_t0 is not None and self._next < len(self._events) and self._arrival(self._next) <= now:
            data = self._events[self._next][1]
            self._next += 1
            if data is None:
                os.close(self.wfd)
                self.wfd = None
            elif data:
                os.write(self.wfd, data)

    def close(self):
        for name in ('rfd', 'wfd'):
            fd = getattr(self, name)
            if fd is not None:
                setattr(self, name, None)
                try:
                    os.close(fd)
                except OSError:
                    pass


class VPoll:
    """Stands in for select.poll on a VirtualReactor. Real descriptors (the async-callback pipe, the G-code pipe) are polled by a real
    select.poll with a zero timeout, so registration filters behave like select.poll: an fd that is unregistered, or modified without
    POLLIN, is never reported, and its data stays readable (VTB 1)."""

    def __init__(self, vr):
        self.vr = vr
        self._p = select.poll()

    def register(self, fd, *flags):
        self._p.register(fd, *flags)

    def modify(self, fd, flags):
        self._p.modify(fd, flags)

    def unregister(self, fd):
        self._p.unregister(fd)

    def _advance(self, t):
        vr = self.vr
        if vr.limit is not None and t > vr.limit:
            vr.limit_hit = True
            raise LimitReached('the virtual clock would pass %r s (now %r, next %r)' % (vr.limit, vr.now, t))
        vr.now = t

    def poll(self, ms):
        vr = self.vr
        feed = vr.feed
        if feed is not None:
            feed.inject_due(vr.now)                                   # VTB 1: everything due at or before now, on every poll
        ready = self._p.poll(0)
        if ready or ms <= 0:                                          # VTB 1 and 2
            return ready
        end = vr.now + ms / 1000.0                                    # VTB 3: a division, never ms * 0.001
        a = feed.next_arrival() if feed is not None else None
        if a is None or a > end:
            self._advance(end)
            return []
        rounding = feed.rounding if feed.rounding is not None else vr.feed_rounding
        if rounding == 'ms':
            self._advance(vr.now + math.ceil((a - vr.now) * 1000.) / 1000.0)
        else:
            self._advance(a)                                          # exact arrival, no rounding
        feed.inject_due(vr.now)
        return self._p.poll(0)                                        # reported only while the fd is registered with POLLIN


class VirtualReactor(reactor.PollReactor):
    def __init__(self, gc_checking=False):
        reactor.PollReactor.__init__(self, gc_checking)
        self.now = 0.0                                                # VTB 5: the clock starts at 0.0
        self.limit = None
        self.limit_hit = False
        self.feed = None
        self.cost_ms = 0.0
        self.cost_per_1000_steps_ms = 0.0
        self.feed_rounding = 'exact'
        self.monotonic = self._virtual_monotonic                      # the only way the clock is read
        self._poll = VPoll(self)

    def _virtual_monotonic(self):
        return self.now
