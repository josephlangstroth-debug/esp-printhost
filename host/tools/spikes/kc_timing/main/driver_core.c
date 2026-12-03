/* SPDX-License-Identifier: GPL-3.0-only
 * P10 replay driver core: executes a KCP1 pack (contract 4.9) against the vendored step code through the serialqueue shim and
 * prints the digests of contract 4.8 plus the D_ret line. Shared by the PC build (kc_p10_replay) and the ESP32-S3 image: plain C,
 * all output through printf with PRIu64 formats (no %f: IDF compiles with -Werror=all), doubles read with memcpy from 8 raw bytes. */
#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "driver_core.h"
#include "itersolve.h"
#include "msgblock.h"
#include "pyhelper.h"
#include "serialqueue.h"
#include "stepcompress.h"
#include "trapq.h"

/* Entry points of the kinematics and trdispatch files: __visible functions that no vendored header declares (an implicit
 * declaration is an error under gcc 15 and IDF's -Werror=all). Signatures from kin_extruder.c, kin_shaper.c, trdispatch.c:127-214. */
struct trdispatch;
struct trdispatch_mcu;
extern struct stepper_kinematics* cartesian_stepper_alloc(char axis);
extern struct stepper_kinematics* extruder_stepper_alloc(void);
extern void extruder_stepper_free(struct stepper_kinematics* sk);
extern void extruder_set_pressure_advance(struct stepper_kinematics* sk, double print_time, double pressure_advance,
                                          double smooth_time);
extern struct stepper_kinematics* input_shaper_alloc(void);
extern int input_shaper_set_sk(struct stepper_kinematics* sk, struct stepper_kinematics* orig_sk);
extern int input_shaper_set_shaper_params(struct stepper_kinematics* sk, char axis, int n, double a[], double t[]);
extern double input_shaper_get_step_generation_window(struct stepper_kinematics* sk);
extern struct trdispatch* trdispatch_alloc(void);
extern struct trdispatch_mcu* trdispatch_mcu_alloc(struct trdispatch* td, struct serialqueue* sq, struct command_queue* cq,
                                                   uint32_t trsync_oid, uint32_t set_timeout_msgtag, uint32_t trigger_msgtag,
                                                   uint32_t state_msgtag);
extern void trdispatch_mcu_setup(struct trdispatch_mcu* tdm, uint64_t last_status_clock, uint64_t expire_clock,
                                 uint64_t expire_ticks, uint64_t min_extend_ticks);
extern void trdispatch_start(struct trdispatch* td, uint32_t dispatch_reason);
extern void trdispatch_stop(struct trdispatch* td);

#define KCP_MAXH 64   /* handles per kind (contract 4.1: the tapes allocate far fewer) */
#define KCP_MAXARR 64 /* longest array of a record: a message is at most MESSAGE_MAX bytes, a handle list at most KCP_MAXH */
_Static_assert(KCP_MAXARR <= MESSAGE_MAX, "a serialqueue_send message must fit struct queue_message");

enum { K_SQ, K_CQ, K_SS, K_SC, K_SK, K_TQ, K_TD, K_TDM, K_N };

typedef struct {
    void* tab[K_N][KCP_MAXH]; /* handle ordinal -> object, per struct kind; restarts at each CASE record */
    unsigned cnt[K_N];
    kcp_sha256_t pay, full, batch, ret;
    uint64_t msgs, queue_step, set_next_step_dir, steps, nret;
    uint32_t pysend_base;
    int32_t tag_qs, tag_dir; /* taken from the last stepcompress_fill row */
    int have_tags;
    uint32_t case_id;
    uint64_t gen_ops[KCP_MAXH][KCP_NOPS]; /* soft-double operations of itersolve_generate_steps, per kinematics ordinal (chip only) */
} ctx_t;

static ctx_t g;

/* ---------------------------------------------------------------- VLQ */

int kcp_vlq_decode(const uint8_t* p, size_t n, int32_t* out) {
    if (n == 0) return 0;
    uint32_t c = p[0], v = c & 0x7fu;
    size_t i = 1;
    if ((c & 0x60u) == 0x60u) v |= 0xffffffe0u; /* sign extension, parse_int of msgproto */
    while (c & 0x80u) {
        if (i >= n || i >= 5) return 0;
        c = p[i++];
        v = (v << 7) | (c & 0x7fu);
    }
    *out = (int32_t)v;
    return (int)i;
}

/* ---------------------------------------------------------------- digest */

static void put_le(kcp_sha256_t* c, uint64_t v, unsigned k) {
    uint8_t b[8];
    for (unsigned i = 0; i < k; i++) b[i] = (uint8_t)(v >> (8 * i));
    kcp_sha256_update(c, b, k);
}

static void digest_reset(void) {
    kcp_sha256_init(&g.pay);
    kcp_sha256_init(&g.full);
    kcp_sha256_init(&g.batch);
    kcp_sha256_init(&g.ret);
    g.msgs = g.queue_step = g.set_next_step_dir = g.steps = g.nret = 0;
    g.pysend_base = kcp_shim_pysends();
}

/* one send_batch member: [len:1][payload] into D_pay and D_batch, plus [min_clock:8 LE][req_clock:8 LE] into D_full (contract 3.6) */
static void on_member(void* user, const struct queue_message* qm) {
    (void)user;
    uint8_t len = (uint8_t)qm->len;
    kcp_sha256_update(&g.pay, &len, 1);
    kcp_sha256_update(&g.pay, qm->msg, (size_t)qm->len);
    kcp_sha256_update(&g.batch, &len, 1);
    kcp_sha256_update(&g.batch, qm->msg, (size_t)qm->len);
    kcp_sha256_update(&g.full, &len, 1);
    kcp_sha256_update(&g.full, qm->msg, (size_t)qm->len);
    put_le(&g.full, qm->min_clock, 8);
    put_le(&g.full, qm->req_clock, 8);
    g.msgs++;
    if (g.have_tags) {
        int32_t v[4] = {0, 0, 0, 0}; /* tag, then for queue_step: oid interval count add */
        int32_t tag;
        int used = kcp_vlq_decode(qm->msg, (size_t)qm->len, &tag);
        if (used > 0) {
            if (tag == g.tag_qs) {
                g.queue_step++;
                size_t off = (size_t)used;
                int ok = 1;
                for (int k = 0; k < 4 && ok; k++) {
                    used = off < (size_t)qm->len ? kcp_vlq_decode(qm->msg + off, (size_t)qm->len - off, &v[k]) : 0;
                    if (used <= 0) ok = 0;
                    else off += (size_t)used;
                }
                if (ok) g.steps += v[2] < 0 ? (uint64_t)(-(int64_t)v[2]) : (uint64_t)v[2]; /* |count| */
            } else if (tag == g.tag_dir) {
                g.set_next_step_dir++;
            }
        }
    }
}

static void on_batch_end(void* user) {
    (void)user;
    static const uint8_t ff = 0xff;
    kcp_sha256_update(&g.batch, &ff, 1);
}

/* print the digest and rets lines of the case that ends; the contexts are unusable afterwards (digest_reset starts the next case) */
static void case_done(const char* scenario) {
    uint8_t d[32];
    char hp[65], hf[65], hb[65], hr[65];
    kcp_sha256_final(&g.pay, d);
    kcp_sha256_hex(d, hp);
    kcp_sha256_final(&g.full, d);
    kcp_sha256_hex(d, hf);
    kcp_sha256_final(&g.batch, d);
    kcp_sha256_hex(d, hb);
    kcp_sha256_final(&g.ret, d);
    kcp_sha256_hex(d, hr);
    printf("digest scenario=%s case=%" PRIu32 " msgs=%" PRIu64 " queue_step=%" PRIu64 " set_next_step_dir=%" PRIu64 " steps=%" PRIu64
           " D_pay=%s D_full=%s D_batch=%s\n",
           scenario, g.case_id, g.msgs, g.queue_step, g.set_next_step_dir, g.steps, hp, hf, hb);
    printf("rets scenario=%s case=%" PRIu32 " n=%" PRIu64 " pysends=%" PRIu32 " D_ret=%s\n", scenario, g.case_id, g.nret,
           kcp_shim_pysends() - g.pysend_base, hr);
}

/* D_ret: the return value of a row that returns one (contract amendment 47) */
static void ret32(int32_t v) {
    put_le(&g.ret, (uint32_t)v, 4);
    g.nret++;
}

static void ret64(uint64_t v) {
    put_le(&g.ret, v, 8);
    g.nret++;
}

static void retd(double d) {
    uint64_t bits;
    memcpy(&bits, &d, 8);
    ret64(bits);
}

/* ---------------------------------------------------------------- pack reader */

typedef struct {
    const uint8_t* p;
    size_t n, i;
    int bad;
} rd_t;

static uint64_t rle(rd_t* r, unsigned k) {
    if (r->bad || r->n - r->i < k) {
        r->bad = 1;
        return 0;
    }
    uint64_t v = 0;
    for (unsigned j = 0; j < k; j++) v |= (uint64_t)r->p[r->i + j] << (8 * j);
    r->i += k;
    return v;
}

static uint8_t r8(rd_t* r) { return (uint8_t)rle(r, 1); }
static uint32_t r32(rd_t* r) { return (uint32_t)rle(r, 4); }
static uint64_t r64(rd_t* r) { return rle(r, 8); }

static double rdbl(rd_t* r) {
    uint64_t bits = rle(r, 8);
    double d;
    memcpy(&d, &bits, 8);
    return d;
}

/* The object that stands for a handle first seen as an argument (contract 4.1: a handle is created when first seen as an argument or
 * a return value; the pack holds no allocation row for it, so the driver makes a default object of its kind: its parameters are
 * not in the pack). Kinds that need other objects get fresh default ones. */
static void* make_placeholder(int kind) {
    static struct stepcompress* no_sc[1] = {NULL};
    switch (kind) {
    case K_SQ:
        return kcp_shim_sq_new();
    case K_CQ:
        return serialqueue_alloc_commandqueue();
    case K_SS:
        return steppersync_alloc(kcp_shim_sq_new(), no_sc, 0, 0);
    case K_SC:
        return stepcompress_alloc(0);
    case K_SK:
        return cartesian_stepper_alloc('x');
    case K_TQ:
        return trapq_alloc();
    case K_TD:
        return trdispatch_alloc();
    case K_TDM:
        return trdispatch_mcu_alloc(trdispatch_alloc(), kcp_shim_sq_new(), serialqueue_alloc_commandqueue(), 0, 0, 0, 0);
    default:
        return NULL;
    }
}

/* handle argument of struct kind `kind`: 0xFFFF is NULL. Ordinals are numbered by first appearance (contract 4.1), so the ordinal
 * that equals the number of handles of the kind so far is a handle first seen here and gets a placeholder object; any other ordinal
 * that names no live object (a gap, one already freed, >= 64) is a malformed pack. */
static void* rh(rd_t* r, int kind, unsigned* ord) {
    unsigned o = (unsigned)rle(r, 2);
    if (ord) *ord = o;
    if (r->bad || o == 0xffffu) return NULL;
    if (o >= KCP_MAXH) {
        r->bad = 1;
        return NULL;
    }
    if (o == g.cnt[kind]) {
        void* obj = make_placeholder(kind);
        if (!obj) {
            r->bad = 1;
            return NULL;
        }
        g.tab[kind][g.cnt[kind]++] = obj;
        return obj;
    }
    if (o > g.cnt[kind] || !g.tab[kind][o]) {
        r->bad = 1;
        return NULL;
    }
    return g.tab[kind][o];
}

/* length prefix of an array argument */
static unsigned rcount(rd_t* r) {
    unsigned n = (unsigned)rle(r, 2);
    if (n > KCP_MAXARR) r->bad = 1;
    return r->bad ? 0 : n;
}

/* store the handle returned by an alloc row; the ordinal is the next free one of its kind. Returns 0, or 1 for a malformed pack. */
static int put_handle(int kind, void* obj) {
    if (g.cnt[kind] >= KCP_MAXH) return 1;
    g.tab[kind][g.cnt[kind]++] = obj;
    return 0;
}

static void drop_handle(int kind, unsigned ord) {
    if (ord < KCP_MAXH) g.tab[kind][ord] = NULL;
}

static void tables_reset(void) {
    memset(g.tab, 0, sizeof g.tab);
    memset(g.cnt, 0, sizeof g.cnt);
}

/* ---------------------------------------------------------------- one record */

#define CHK()                  \
    do {                       \
        if (rd->bad) return 4; \
    } while (0)

/* returns 0, 3 (row outside the replay set) or 4 (malformed) */
static int exec_record(rd_t* rd, const kcp_hooks_t* hooks, const char* scenario) {
    uint8_t op = r8(rd);
    CHK();
    switch (op) {
    case 0: { /* serialqueue_alloc(int fd, char type, int client) */
        (void)r32(rd);
        (void)r8(rd);
        (void)r32(rd);
        CHK();
        return put_handle(K_SQ, kcp_shim_sq_new()) ? 4 : 0;
    }
    case 1: { /* serialqueue_exit: no-op */
        (void)rh(rd, K_SQ, NULL);
        CHK();
        return 0;
    }
    case 2: {
        unsigned o;
        struct serialqueue* sq = rh(rd, K_SQ, &o);
        CHK();
        kcp_shim_sq_free(sq);
        drop_handle(K_SQ, o);
        return 0;
    }
    case 3:
        return put_handle(K_CQ, serialqueue_alloc_commandqueue()) ? 4 : 0;
    case 4: {
        unsigned o;
        struct command_queue* cq = rh(rd, K_CQ, &o);
        CHK();
        serialqueue_free_commandqueue(cq);
        drop_handle(K_CQ, o);
        return 0;
    }
    case 5: { /* serialqueue_send(sq, cq, u8[] msg, len, min, req, notify) */
        struct serialqueue* sq = rh(rd, K_SQ, NULL);
        struct command_queue* cq = rh(rd, K_CQ, NULL);
        unsigned n = rcount(rd);
        uint8_t msg[KCP_MAXARR];
        for (unsigned i = 0; i < n; i++) msg[i] = r8(rd);
        uint64_t mn = r64(rd), rq = r64(rd), nid = r64(rd);
        CHK();
        serialqueue_send(sq, cq, msg, (int)n, mn, rq, nid);
        return 0;
    }
    case 6: {
        struct serialqueue* sq = rh(rd, K_SQ, NULL);
        double freq = rdbl(rd), conv_time = rdbl(rd);
        uint64_t conv_clock = r64(rd), last_clock = r64(rd);
        CHK();
        serialqueue_set_clock_est(sq, freq, conv_time, conv_clock, last_clock);
        return 0;
    }
    case 7:
    case 21:
    case 35: /* serialqueue_get_stats, stepcompress_extract_old, trapq_extract_old: not replayable */
        return 3;
    case 8: { /* steppersync_alloc(sq, sc[] list, sc_num, move_num) */
        struct serialqueue* sq = rh(rd, K_SQ, NULL);
        unsigned n = rcount(rd);
        struct stepcompress* list[KCP_MAXARR];
        for (unsigned i = 0; i < n; i++) {
            list[i] = rh(rd, K_SC, NULL);
            if (!list[i]) rd->bad = 1;
        }
        int32_t move_num = (int32_t)r32(rd);
        CHK();
        return put_handle(K_SS, steppersync_alloc(sq, list, (int)n, move_num)) ? 4 : 0;
    }
    case 9: {
        unsigned o;
        struct steppersync* ss = rh(rd, K_SS, &o);
        CHK();
        steppersync_free(ss);
        drop_handle(K_SS, o);
        return 0;
    }
    case 10: {
        struct steppersync* ss = rh(rd, K_SS, NULL);
        double off = rdbl(rd), freq = rdbl(rd);
        CHK();
        steppersync_set_time(ss, off, freq);
        return 0;
    }
    case 11: {
        struct steppersync* ss = rh(rd, K_SS, NULL);
        uint64_t mc = r64(rd), cc = r64(rd);
        CHK();
        ret32(steppersync_flush(ss, mc, cc));
        return 0;
    }
    case 12: {
        uint32_t oid = r32(rd);
        CHK();
        return put_handle(K_SC, stepcompress_alloc(oid)) ? 4 : 0;
    }
    case 13: {
        struct stepcompress* sc = rh(rd, K_SC, NULL);
        uint32_t max_error = r32(rd);
        int32_t qs = (int32_t)r32(rd), dir = (int32_t)r32(rd);
        CHK();
        stepcompress_fill(sc, max_error, qs, dir);
        g.tag_qs = qs;
        g.tag_dir = dir;
        g.have_tags = 1;
        return 0;
    }
    case 14: {
        struct stepcompress* sc = rh(rd, K_SC, NULL);
        uint32_t inv = r32(rd);
        CHK();
        stepcompress_set_invert_sdir(sc, inv);
        return 0;
    }
    case 15: {
        unsigned o;
        struct stepcompress* sc = rh(rd, K_SC, &o);
        CHK();
        stepcompress_free(sc);
        drop_handle(K_SC, o);
        return 0;
    }
    case 16: {
        struct stepcompress* sc = rh(rd, K_SC, NULL);
        uint64_t lsc = r64(rd);
        CHK();
        ret32(stepcompress_reset(sc, lsc));
        return 0;
    }
    case 17: {
        struct stepcompress* sc = rh(rd, K_SC, NULL);
        uint64_t clk = r64(rd);
        int64_t pos = (int64_t)r64(rd);
        CHK();
        ret32(stepcompress_set_last_position(sc, clk, pos));
        return 0;
    }
    case 18: {
        struct stepcompress* sc = rh(rd, K_SC, NULL);
        uint64_t clk = r64(rd);
        CHK();
        ret64((uint64_t)stepcompress_find_past_position(sc, clk));
        return 0;
    }
    case 19: {
        struct stepcompress* sc = rh(rd, K_SC, NULL);
        unsigned n = rcount(rd);
        uint32_t data[KCP_MAXARR];
        for (unsigned i = 0; i < n; i++) data[i] = r32(rd);
        CHK();
        ret32(stepcompress_queue_msg(sc, data, (int)n));
        return 0;
    }
    case 20: {
        struct stepcompress* sc = rh(rd, K_SC, NULL);
        uint64_t req = r64(rd);
        unsigned n = rcount(rd);
        uint32_t data[KCP_MAXARR];
        for (unsigned i = 0; i < n; i++) data[i] = r32(rd);
        CHK();
        ret32(stepcompress_queue_mq_msg(sc, req, data, (int)n));
        return 0;
    }
    case 22: {
        unsigned o;
        struct stepper_kinematics* sk = rh(rd, K_SK, &o);
        double ft = rdbl(rd);
        CHK();
        uint64_t before[KCP_NOPS], after[KCP_NOPS];
        int counted = hooks && hooks->ops_read && o < KCP_MAXH;
        if (counted) hooks->ops_read(before);
        int32_t rv = itersolve_generate_steps(sk, ft);
        if (counted) {
            hooks->ops_read(after);
            for (int i = 0; i < KCP_NOPS; i++) g.gen_ops[o][i] += after[i] - before[i];
        }
        ret32(rv);
        return 0;
    }
    case 23: {
        struct stepper_kinematics* sk = rh(rd, K_SK, NULL);
        double ft = rdbl(rd);
        CHK();
        retd(itersolve_check_active(sk, ft));
        return 0;
    }
    case 24: {
        struct stepper_kinematics* sk = rh(rd, K_SK, NULL);
        char axis = (char)r8(rd);
        CHK();
        ret32(itersolve_is_active_axis(sk, axis));
        return 0;
    }
    case 25: {
        struct stepper_kinematics* sk = rh(rd, K_SK, NULL);
        struct trapq* tq = rh(rd, K_TQ, NULL);
        CHK();
        itersolve_set_trapq(sk, tq);
        return 0;
    }
    case 26: {
        struct stepper_kinematics* sk = rh(rd, K_SK, NULL);
        struct stepcompress* sc = rh(rd, K_SC, NULL);
        double dist = rdbl(rd);
        CHK();
        itersolve_set_stepcompress(sk, sc, dist);
        return 0;
    }
    case 27: {
        struct stepper_kinematics* sk = rh(rd, K_SK, NULL);
        double x = rdbl(rd), y = rdbl(rd), z = rdbl(rd);
        CHK();
        retd(itersolve_calc_position_from_coord(sk, x, y, z));
        return 0;
    }
    case 28: {
        struct stepper_kinematics* sk = rh(rd, K_SK, NULL);
        double x = rdbl(rd), y = rdbl(rd), z = rdbl(rd);
        CHK();
        itersolve_set_position(sk, x, y, z);
        return 0;
    }
    case 29: {
        struct stepper_kinematics* sk = rh(rd, K_SK, NULL);
        CHK();
        retd(itersolve_get_commanded_pos(sk));
        return 0;
    }
    case 30:
        return put_handle(K_TQ, trapq_alloc()) ? 4 : 0;
    case 31: {
        unsigned o;
        struct trapq* tq = rh(rd, K_TQ, &o);
        CHK();
        trapq_free(tq);
        drop_handle(K_TQ, o);
        return 0;
    }
    case 32: {
        struct trapq* tq = rh(rd, K_TQ, NULL);
        double a[13];
        for (int i = 0; i < 13; i++) a[i] = rdbl(rd);
        CHK();
        trapq_append(tq, a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11], a[12]);
        return 0;
    }
    case 33: {
        struct trapq* tq = rh(rd, K_TQ, NULL);
        double pt = rdbl(rd), clr = rdbl(rd);
        CHK();
        trapq_finalize_moves(tq, pt, clr);
        return 0;
    }
    case 34: {
        struct trapq* tq = rh(rd, K_TQ, NULL);
        double pt = rdbl(rd), x = rdbl(rd), y = rdbl(rd), z = rdbl(rd);
        CHK();
        trapq_set_position(tq, pt, x, y, z);
        return 0;
    }
    case 36: {
        char axis = (char)r8(rd);
        CHK();
        return put_handle(K_SK, cartesian_stepper_alloc(axis)) ? 4 : 0;
    }
    case 37:
        return put_handle(K_SK, extruder_stepper_alloc()) ? 4 : 0;
    case 38: {
        unsigned o;
        struct stepper_kinematics* sk = rh(rd, K_SK, &o);
        CHK();
        extruder_stepper_free(sk);
        drop_handle(K_SK, o);
        return 0;
    }
    case 39: {
        struct stepper_kinematics* sk = rh(rd, K_SK, NULL);
        double pt = rdbl(rd), pa = rdbl(rd), st = rdbl(rd);
        CHK();
        extruder_set_pressure_advance(sk, pt, pa, st);
        return 0;
    }
    case 40:
        return put_handle(K_SK, input_shaper_alloc()) ? 4 : 0;
    case 41: {
        struct stepper_kinematics* sk = rh(rd, K_SK, NULL);
        struct stepper_kinematics* orig = rh(rd, K_SK, NULL);
        CHK();
        ret32(input_shaper_set_sk(sk, orig));
        return 0;
    }
    case 42: { /* input_shaper_set_shaper_params(sk, char axis, int n, double a[], double t[]): n is the length of both arrays */
        struct stepper_kinematics* sk = rh(rd, K_SK, NULL);
        char axis = (char)r8(rd);
        double a[KCP_MAXARR], t[KCP_MAXARR];
        unsigned na = rcount(rd);
        for (unsigned i = 0; i < na; i++) a[i] = rdbl(rd);
        unsigned nt = rcount(rd);
        for (unsigned i = 0; i < nt; i++) t[i] = rdbl(rd);
        CHK();
        if (na != nt) return 4;
        ret32(input_shaper_set_shaper_params(sk, axis, (int)na, a, t));
        return 0;
    }
    case 43: {
        struct stepper_kinematics* sk = rh(rd, K_SK, NULL);
        CHK();
        retd(input_shaper_get_step_generation_window(sk));
        return 0;
    }
    case 44:
        return put_handle(K_TD, trdispatch_alloc()) ? 4 : 0;
    case 45: {
        struct trdispatch* td = rh(rd, K_TD, NULL);
        struct serialqueue* sq = rh(rd, K_SQ, NULL);
        struct command_queue* cq = rh(rd, K_CQ, NULL);
        uint32_t oid = r32(rd), t_timeout = r32(rd), t_trigger = r32(rd), t_state = r32(rd);
        CHK();
        return put_handle(K_TDM, trdispatch_mcu_alloc(td, sq, cq, oid, t_timeout, t_trigger, t_state)) ? 4 : 0;
    }
    case 46: {
        struct trdispatch_mcu* tdm = rh(rd, K_TDM, NULL);
        uint64_t lsc = r64(rd), ec = r64(rd), et = r64(rd), me = r64(rd);
        CHK();
        trdispatch_mcu_setup(tdm, lsc, ec, et, me);
        return 0;
    }
    case 47: {
        struct trdispatch* td = rh(rd, K_TD, NULL);
        uint32_t reason = r32(rd);
        CHK();
        trdispatch_start(td, reason);
        return 0;
    }
    case 48: {
        struct trdispatch* td = rh(rd, K_TD, NULL);
        CHK();
        trdispatch_stop(td);
        return 0;
    }
    case 0xf0: /* READY: no replay meaning */
        return 0;
    case 0xf1: /* GLINE i */
        (void)r32(rd);
        CHK();
        return 0;
    case 0xf2: { /* CASE id: the case that ends prints its lines; the next starts with empty tables and digests */
        uint32_t id = r32(rd);
        CHK();
        case_done(scenario);
        tables_reset();
        digest_reset();
        g.case_id = id;
        return 0;
    }
    default:
        return 4;
    }
}

int kcp_run(const uint8_t* pack, size_t len, const char* scenario, const kcp_hooks_t* hooks) {
    memset(&g, 0, sizeof g);
    kcp_shim_reset();
    digest_reset();
    kcp_shim_set_batch_cb(on_member, NULL);
    kcp_shim_set_batch_end_cb(on_batch_end, NULL);
    if (!pack || len < 12 || memcmp(pack, "KCP1", 4) != 0) {
        printf("kcp: scenario=%s malformed pack: bad magic or short header\n", scenario);
        return 4;
    }
    rd_t hd = {pack + 4, 8, 0, 0};
    uint32_t version = r32(&hd), nrec = r32(&hd);
    if (version != 1) {
        printf("kcp: scenario=%s malformed pack: version %" PRIu32 "\n", scenario, version);
        return 4;
    }
    rd_t rd = {pack + 12, len - 12, 0, 0};
    for (uint32_t k = 0; k < nrec; k++) {
        int rc = exec_record(&rd, hooks, scenario);
        if (rc) {
            printf("kcp: scenario=%s record %" PRIu32 ": %s\n", scenario, k,
                   rc == 3 ? "row outside the replay set" : "malformed pack");
            return rc;
        }
    }
    if (rd.i != rd.n) {
        printf("kcp: scenario=%s malformed pack: %lu trailing bytes\n", scenario, (unsigned long)(rd.n - rd.i));
        return 4;
    }
    case_done(scenario);
    uint32_t errors = kcp_shim_error_count();
    if (errors) printf("errorf scenario=%s count=%" PRIu32 "\n", scenario, errors);
    return errors ? 1 : 0;
}

struct stepcompress* kcp_last_sc(unsigned i) { return i < KCP_MAXH ? (struct stepcompress*)g.tab[K_SC][i] : NULL; }

int kcp_trdispatch_probe(void) {
    struct trdispatch* td = trdispatch_alloc();
    trdispatch_start(td, 1);
    trdispatch_stop(td);
    printf("trdispatch probe ok\n");
    return 0;
}
