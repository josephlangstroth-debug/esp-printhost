/* SPDX-License-Identifier: GPL-3.0-only
 * The five D2 synthetic scenarios of the step-generation spike as KCP1 packs (contract 4.9), a line-by-line port of trap() and the scenario
 * bodies of evidence/s2d/spike/harness.c:66-152 that records the calls instead of making them. Every double expression keeps the harness's
 * operand order, so the stored IEEE bits equal what the harness passed to the chelper; cos, sin and sqrt run here, once, and the pack holds
 * only bits. Two flavours of each scenario:
 *   d2_<n>        history expired (steppersync_flush clears history up to move_clock, trapq_finalize_moves after every flush, for the trapqs
 *                 that hold moves: tq, and etq in d2_3 and d2_4): the pack the
 *                 chip runs, where DIRAM cannot hold the 2,000 + 2,000 moves of d2_4 (about 370 KB at 88 bytes each);
 *   d2_<n>_keep   clear argument 0 as in the harness, nothing finalized: the FNV check (kc_p10_replay --fnv) of F3 section 8.
 * The two flavours change no message byte (KP pc checks equal D_pay and D_full).
 *
 *   kc_p10_d2pack --b64    for each scenario and flavour print "=== PACK <name>.kcp1 <bytes>", the pack in base64 (76 columns), "=== END" */
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- a pack under construction */

typedef struct {
    uint8_t* b;
    size_t n, cap;
    uint32_t nrec;
} pk_t;

static void pk_put(pk_t* p, uint8_t v) {
    if (p->n == p->cap) {
        p->cap = p->cap ? p->cap * 2 : 4096;
        p->b = realloc(p->b, p->cap);
        if (!p->b) {
            fprintf(stderr, "kc_p10_d2pack: out of memory\n");
            exit(1);
        }
    }
    p->b[p->n++] = v;
}

static void pk_init(pk_t* p) {
    p->n = 0;
    p->nrec = 0;
    for (int i = 0; i < 12; i++) pk_put(p, 0); /* header room: "KCP1", version, nrecords (pk_end) */
}

static void p8(pk_t* p, uint8_t v) { pk_put(p, v); }
static void p16(pk_t* p, unsigned v) {
    p8(p, (uint8_t)v);
    p8(p, (uint8_t)(v >> 8));
}
static void p32(pk_t* p, uint32_t v) {
    p16(p, v & 0xffffu);
    p16(p, v >> 16);
}
static void p64(pk_t* p, uint64_t v) {
    p32(p, (uint32_t)v);
    p32(p, (uint32_t)(v >> 32));
}
static void pd(pk_t* p, double d) {
    uint64_t bits;
    memcpy(&bits, &d, 8);
    p64(p, bits);
}
static void rec(pk_t* p, uint8_t op) { /* start a record */
    p->nrec++;
    p8(p, op);
}

static void pk_end(pk_t* p) {
    memcpy(p->b, "KCP1", 4);
    p->b[4] = 1;
    p->b[5] = p->b[6] = p->b[7] = 0;
    for (int i = 0; i < 4; i++) p->b[8 + i] = (uint8_t)(p->nrec >> (8 * i));
}

/* ---------------------------------------------------------------- the calls of the harness, as records (opcodes of contract 4.1) */

static void trapq_append_rec(pk_t* p, unsigned tq, const double a[13]) { /* opcode 32 */
    rec(p, 32);
    p16(p, tq);
    for (int i = 0; i < 13; i++) pd(p, a[i]);
}

/* trap() of harness.c:66-74: append a trapezoid start_v -> cruise_v -> end_v over dist with accel; returns the end time */
static double trap(pk_t* p, unsigned tq, double t, double sx, double sy, double sz, double rx, double ry, double rz, double dist,
                   double sv, double cv, double ev, double accel) {
    double ad = (cv * cv - sv * sv) / (2 * accel), dd = (cv * cv - ev * ev) / (2 * accel);
    double cd = dist - ad - dd;
    double at = (cv - sv) / accel, ct = cd / cv, dt = (cv - ev) / accel;
    const double a[13] = {t, at, ct, dt, sx, sy, sz, rx, ry, rz, sv, cv, accel};
    trapq_append_rec(p, tq, a);
    return t + at + ct + dt;
}

/* the extruder trapq append of scenarios 3 and 4, 13 doubles written out as in the harness */
static void append_e(pk_t* p, unsigned tq, double t0, double at, double ct, double dt, double ex, double sv, double cv, double acc) {
    const double a[13] = {t0, at, ct, dt, ex, 0, 0, 1, 1, 0, sv, cv, acc};
    trapq_append_rec(p, tq, a);
}

typedef struct {
    unsigned sk, sc; /* handle ordinals */
} stepper_t;

/* mk() of harness.c:36-41 with its first argument: the kinematics is allocated (cartesian_stepper_alloc / extruder_stepper_alloc are evaluated
 * before the call), then the stepcompress is allocated, filled and bound to it. Handle ordinals are per struct kind, in allocation order. */
static unsigned g_nsk, g_nsc;

static stepper_t mk(pk_t* p, int cartesian, char axis, double step_dist, uint32_t oid) {
    stepper_t s;
    s.sk = g_nsk++;
    if (cartesian) {
        rec(p, 36), p8(p, (uint8_t)axis); /* cartesian_stepper_alloc(axis) */
    } else {
        rec(p, 37); /* extruder_stepper_alloc() */
    }
    s.sc = g_nsc++;
    rec(p, 12), p32(p, oid);                                                               /* stepcompress_alloc(oid) */
    rec(p, 13), p16(p, s.sc), p32(p, (uint32_t)(0.000025 * 168e6)), p32(p, 1), p32(p, 2); /* stepcompress_fill(sc, max_error, 1, 2) */
    rec(p, 26), p16(p, s.sk), p16(p, s.sc), pd(p, step_dist);                              /* itersolve_set_stepcompress */
    return s;
}

static void set_trapq(pk_t* p, stepper_t s, unsigned tq) { rec(p, 25), p16(p, s.sk), p16(p, tq); }
static void set_position(pk_t* p, stepper_t s, double x, double y, double z) {
    rec(p, 28), p16(p, s.sk), pd(p, x), pd(p, y), pd(p, z);
}

/* The flush loop of flush_all() (harness.c:76-83) plus, for the expire flavour, the history clearing. The harness steps ft by 0.5 until
 * ft >= end + 0.1. The loop flushes every step of all five scenarios (S digest steps equal the F3 counts), so no extra round follows it. */
static void flush_all(pk_t* p, const stepper_t* st, int n, double end, int keep, const unsigned* tqs, int ntq) {
    double ft = 0;
    while (ft < end + 0.1) {
        ft += 0.5;
        for (int i = 0; i < n; i++) rec(p, 22), p16(p, st[i].sk), pd(p, ft); /* itersolve_generate_steps(sk, ft) */
        uint64_t move_clock = (uint64_t)(ft * 168e6);
        rec(p, 11), p16(p, 0), p64(p, move_clock), p64(p, keep ? 0 : move_clock); /* steppersync_flush(ss, move_clock, clear) */
        if (!keep)
            for (int k = 0; k < ntq; k++) rec(p, 33), p16(p, tqs[k]), pd(p, ft - 0.5), pd(p, ft - 0.5); /* trapq_finalize_moves */
    }
}

/* scenario() of harness.c:85-152 */
static void gen(pk_t* p, int which, int keep) {
    pk_init(p);
    g_nsk = g_nsc = 0;
    rec(p, 0), p32(p, 0), p8(p, 't'), p32(p, 0); /* serialqueue_alloc(0, 't', 0): sq0 */
    rec(p, 3);                                   /* serialqueue_alloc_commandqueue: cq0 */
    rec(p, 30);                                  /* trapq_alloc: tq0 */
    rec(p, 30);                                  /* trapq_alloc: etq = tq1 */
    const unsigned tq = 0, etq = 1;
    stepper_t st[3];
    int n = 0;
    double t = 1.0;
    unsigned used_tq[2] = {tq, etq};
    int nused = 1;
    if (which == 0) { /* X homing 275 mm @50 */
        st[0] = mk(p, 1, 'x', 1 / 320.0, 1);
        n = 1;
        set_trapq(p, st[0], tq);
        t = trap(p, tq, 1.0, 0, 0, 0, 1, 0, 0, 275, 0, 50, 0, 3000);
    } else if (which == 1) { /* Z homing 275 mm @15 accel 200 */
        st[0] = mk(p, 1, 'z', 1 / 3200.0, 1);
        n = 1;
        set_trapq(p, st[0], tq);
        t = trap(p, tq, 1.0, 0, 0, 0, 0, 0, 1, 275, 0, 15, 0, 200);
    } else if (which == 2) { /* diagonal travel 100 mm @200, accel 3000: X and Y */
        st[0] = mk(p, 1, 'x', 1 / 320.0, 1);
        st[1] = mk(p, 1, 'y', 1 / 320.0, 2);
        n = 2;
        set_trapq(p, st[0], tq);
        set_trapq(p, st[1], tq);
        double r = sqrt(0.5), px = 10, py = 10;
        set_position(p, st[0], px, py, 0);
        set_position(p, st[1], px, py, 0);
        for (int k = 0; k < 10; k++) {
            double sg = (k % 2) ? -1 : 1;
            t = trap(p, tq, t, px, py, 0, sg * r, sg * r, 0, 100, 0, 200, 0, 3000);
            px += sg * 100 * r;
            py += sg * 100 * r;
        }
    } else if (which == 3) { /* print: 40 mm squares at 60 mm/s, junction 5 mm/s, X,Y + E with PA */
        st[0] = mk(p, 1, 'x', 1 / 320.0, 1);
        st[1] = mk(p, 1, 'y', 1 / 320.0, 2);
        st[2] = mk(p, 0, 0, 1 / 2298.03, 3);
        n = 3;
        nused = 2;
        set_trapq(p, st[0], tq);
        set_trapq(p, st[1], tq);
        set_trapq(p, st[2], etq);
        rec(p, 39), p16(p, st[2].sk), pd(p, 0.0), pd(p, 0.03), pd(p, 0.02); /* extruder_set_pressure_advance(sk, 0.0, 0.03, 0.02) */
        double ex = 0;
        double xs[4] = {1, 0, -1, 0}, ys[4] = {0, 1, 0, -1};
        double x = 10, y = 10, tt = t;
        set_position(p, st[0], x, y, 0);
        set_position(p, st[1], x, y, 0);
        for (int k = 0; k < 40; k++) {
            int d = k % 4;
            double ratio = 0.01;
            double t0 = tt;
            tt = trap(p, tq, tt, x, y, 0, xs[d], ys[d], 0, 40, 5, 60, 5, 3000);
            /* extruder trapq: x=E pos, y flag */
            double acc = 3000 * ratio, sv = 5 * ratio, cv = 60 * ratio;
            double ad = (60. * 60 - 25) / (2 * 3000.), dd = ad, cd = 40 - ad - dd;
            append_e(p, etq, t0, (60 - 5) / 3000.0, cd / 60, (60 - 5) / 3000.0, ex, sv, cv, acc);
            ex += 40 * ratio;
            x += 40 * xs[d];
            y += 40 * ys[d];
        }
        t = tt;
    } else if (which == 4) { /* print with many short segments: 0.5 mm @ 60 mm/s (curves), junction speed 30 */
        st[0] = mk(p, 1, 'x', 1 / 320.0, 1);
        st[1] = mk(p, 1, 'y', 1 / 320.0, 2);
        st[2] = mk(p, 0, 0, 1 / 2298.03, 3);
        n = 3;
        nused = 2;
        set_trapq(p, st[0], tq);
        set_trapq(p, st[1], tq);
        set_trapq(p, st[2], etq);
        rec(p, 39), p16(p, st[2].sk), pd(p, 0.0), pd(p, 0.03), pd(p, 0.02);
        double ex = 0, x = 50, y = 50, tt = t, ang = 0;
        set_position(p, st[0], x, y, 0);
        set_position(p, st[1], x, y, 0);
        for (int k = 0; k < 2000; k++) {
            double rx = cos(ang), ry = sin(ang);
            ang += 0.02;
            double t0 = tt, ratio = 0.0165;
            tt = trap(p, tq, tt, x, y, 0, rx, ry, 0, 0.5, 40, 40, 40, 3000);
            append_e(p, etq, t0, 0, 0.5 / 40, 0, ex, 40 * ratio, 40 * ratio, 0);
            ex += 0.5 * ratio;
            x += 0.5 * rx;
            y += 0.5 * ry;
        }
        t = tt;
    }
    rec(p, 8), p16(p, 0), p16(p, (unsigned)n); /* steppersync_alloc(sq0, [sc...], n, 500) */
    for (int i = 0; i < n; i++) p16(p, st[i].sc);
    p32(p, 500);
    rec(p, 10), p16(p, 0), pd(p, 0.0), pd(p, 168e6); /* steppersync_set_time(ss0, 0.0, 168e6) */
    flush_all(p, st, n, t, keep, used_tq, nused);
    pk_end(p);
}

/* ---------------------------------------------------------------- base64 output */

static void b64(const uint8_t* b, size_t n) {
    static const char tab[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t col = 0;
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)b[i] << 16;
        if (i + 1 < n) v |= (uint32_t)b[i + 1] << 8;
        if (i + 2 < n) v |= b[i + 2];
        char q[4] = {tab[(v >> 18) & 63], tab[(v >> 12) & 63], i + 1 < n ? tab[(v >> 6) & 63] : '=', i + 2 < n ? tab[v & 63] : '='};
        fwrite(q, 1, 4, stdout);
        col += 4;
        if (col == 76) {
            putchar('\n');
            col = 0;
        }
    }
    if (col) putchar('\n');
}

int main(int argc, char** argv) {
    if (argc != 2 || strcmp(argv[1], "--b64") != 0) {
        fprintf(stderr, "usage: %s --b64\n", argc > 0 ? argv[0] : "kc_p10_d2pack");
        return 2;
    }
    for (int which = 0; which < 5; which++) {
        for (int keep = 0; keep < 2; keep++) {
            pk_t p = {0, 0, 0, 0};
            gen(&p, which, keep);
            printf("=== PACK d2_%d%s.kcp1 %zu\n", which, keep ? "_keep" : "", p.n);
            b64(p.b, p.n);
            printf("=== END\n");
            free(p.b);
        }
    }
    return 0;
}
