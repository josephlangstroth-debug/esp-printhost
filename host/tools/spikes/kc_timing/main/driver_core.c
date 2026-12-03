/* SPDX-License-Identifier: GPL-3.0-only
 * P10 replay driver core: executes a KCP1 pack (contract 4.9) against the vendored step code through the serialqueue shim and
 * prints the digests of contract 4.8 plus the D_ret line. Shared by the PC build (kc_p10_replay) and the ESP32-S3 image: plain C,
 * all output through printf with PRIu64 formats (no %f: IDF compiles with -Werror=all), doubles read with memcpy from 8 raw bytes. */
#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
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

/* What a stepper kinematics ordinal is, for the operation-count labels (contract 5.4 GCH): cartesian_stepper_alloc(axis) is X, Y or Z,
 * extruder_stepper_alloc is E, and an input_shaper_alloc object takes the label of the object given to input_shaper_set_sk. */
enum { SK_NONE, SK_CART, SK_EXTR, SK_SHAPER };
enum { AX_X, AX_Y, AX_Z, AX_E, AX_N };

typedef struct {
    uint64_t ops[KCP_NOPS]; /* soft-double operations of itersolve_generate_steps calls on kinematics objects of this axis */
    uint64_t steps;         /* sum of the queue_step counts of this axis' stepcompress objects */
    int seen;               /* at least one itersolve_generate_steps call */
} axis_ops_t;

typedef struct {
    void* tab[K_N][KCP_MAXH]; /* handle ordinal -> object, per struct kind; restarts at each CASE record */
    unsigned cnt[K_N];
    /* the same ordinals' labels; restart at each CASE record with the tables (ordinals restart, so nothing here may outlive a case) */
    uint8_t sk_kind[KCP_MAXH];   /* SK_* */
    uint8_t sk_axis[KCP_MAXH];   /* AX_X..AX_Z of an SK_CART object */
    uint16_t sk_orig1[KCP_MAXH]; /* SK_SHAPER: ordinal + 1 of the object given to input_shaper_set_sk, 0 none */
    uint16_t sc_sk1[KCP_MAXH];   /* stepcompress ordinal -> ordinal + 1 of the kinematics given to itersolve_set_stepcompress, 0 none */
    uint32_t sc_oid[KCP_MAXH];   /* stepcompress ordinal -> its oid */
    kcp_sha256_t pay, full, batch, ret;
    uint64_t msgs, queue_step, set_next_step_dir, steps, nret;
    uint32_t pysend_base;
    int32_t tag_qs, tag_dir; /* taken from the last stepcompress_fill row */
    int have_tags;
    uint32_t case_id;
    /* operation counts (chip only), summed over the whole run: keyed by axis, not by ordinal, so a CASE record (ordinals restart)
     * can neither leave one case's counts under another case's label nor lose them */
    axis_ops_t ax[AX_N];
    int shaper;                  /* a generate call ran on an input shaper object */
    uint32_t td_setup, td_start, td_stop; /* trdispatch_mcu_setup, trdispatch_start, trdispatch_stop rows executed (Q14) */
    uint64_t run_ops0[KCP_NOPS]; /* counters at the start of the run */
} ctx_t;

static ctx_t g;

/* ---------------------------------------------------------------- operation-count labels */

/* ordinal o of kind K_SK was just created by cartesian_stepper_alloc(ch), extruder_stepper_alloc, input_shaper_alloc (or as a placeholder) */
static void note_sk(unsigned o, int kind, char ch) {
    if (o >= KCP_MAXH) return;
    g.sk_kind[o] = (uint8_t)kind;
    if (kind == SK_CART) {
        char c = (char)(ch | 0x20); /* 'x', 'y', 'z' (an upper-case letter is the same axis) */
        if (c >= 'x' && c <= 'z') g.sk_axis[o] = (uint8_t)(AX_X + (c - 'x'));
        else g.sk_kind[o] = SK_NONE;
    }
}

/* the axis (AX_*) of kinematics ordinal o of the current case, -1 when it has none (no allocation row, or a shaper that has not been
 * given its original object); a shaper takes the label of its original, which may itself be a shaper */
static int sk_label(unsigned o) {
    for (int depth = 0; depth < 4 && o < KCP_MAXH; depth++) {
        switch (g.sk_kind[o]) {
        case SK_CART:
            return g.sk_axis[o];
        case SK_EXTR:
            return AX_E;
        case SK_SHAPER:
            if (!g.sk_orig1[o]) return -1;
            o = (unsigned)g.sk_orig1[o] - 1;
            break;
        default:
            return -1;
        }
    }
    return -1;
}

/* a queue_step message of oid with count steps was delivered: add them to the axis of the stepcompress object that has that oid */
static void note_steps(uint32_t oid, uint64_t count) {
    for (unsigned i = 0; i < g.cnt[K_SC]; i++) {
        if (g.sc_oid[i] != oid || !g.sc_sk1[i]) continue;
        int a = sk_label((unsigned)g.sc_sk1[i] - 1);
        if (a >= 0) {
            g.ax[a].steps += count;
            return;
        }
    }
}

/* one itersolve_generate_steps call on kinematics ordinal o took after - before operations. A call on an object without a label is
 * left out of the axes, so it ends up in ops-other */
static void note_generate(unsigned o, const uint64_t before[KCP_NOPS], const uint64_t after[KCP_NOPS]) {
    int a = sk_label(o);
    if (o < KCP_MAXH && g.sk_kind[o] == SK_SHAPER) g.shaper = 1;
    if (a < 0) return;
    g.ax[a].seen = 1;
    for (int i = 0; i < KCP_NOPS; i++) g.ax[a].ops[i] += after[i] - before[i];
}

static uint64_t ops_sum(const uint64_t v[KCP_NOPS], int from, int to) {
    uint64_t s = 0;
    for (int i = from; i <= to; i++) s += v[i];
    return s;
}

/* the counter lines of contract 5.4 GCH: one "ops" line per axis seen, "ops-note", "ops-other" (all operations of the run that no
 * labelled itersolve_generate_steps call accounts for). cmp = eq..unord, conv = the eight int/double conversions plus negation. */
static void ops_report(const char* scenario, const uint64_t run_ops1[KCP_NOPS]) {
    static const char names[AX_N] = {'X', 'Y', 'Z', 'E'};
    uint64_t in_axes = 0, run_total = 0, run0_total = 0;
    for (int a = 0; a < AX_N; a++) {
        const axis_ops_t* x = &g.ax[a];
        if (!x->seen) continue;
        uint64_t cmp = ops_sum(x->ops, KO_EQ, KO_UNORD);
        uint64_t conv = ops_sum(x->ops, KO_I2D, KO_D2U) + x->ops[KO_NEG];
        uint64_t total = x->ops[KO_ADD] + x->ops[KO_SUB] + x->ops[KO_MUL] + x->ops[KO_DIV] + cmp + conv;
        uint64_t ps = x->steps ? total * 100u / x->steps : 0;
        printf("ops scenario=%s axis=%c steps=%" PRIu64 " adddf3=%" PRIu64 " subdf3=%" PRIu64 " muldf3=%" PRIu64 " divdf3=%" PRIu64
               " cmp=%" PRIu64 " conv=%" PRIu64 " total=%" PRIu64 " per_step=%" PRIu64 ".%02" PRIu64 "\n",
               scenario, names[a], x->steps, x->ops[KO_ADD], x->ops[KO_SUB], x->ops[KO_MUL], x->ops[KO_DIV], cmp, conv, total, ps / 100u,
               ps % 100u);
        in_axes += total;
    }
    printf("ops-note scenario=%s shaper=%s\n", scenario, g.shaper ? "yes" : "no");
    run_total = ops_sum(run_ops1, 0, KCP_NOPS - 1);
    run0_total = ops_sum(g.run_ops0, 0, KCP_NOPS - 1);
    printf("ops-other scenario=%s total=%" PRIu64 "\n", scenario, run_total - run0_total - in_axes);
    printf("trdispatch-rows scenario=%s mcu_setup=%" PRIu32 " start=%" PRIu32 " stop=%" PRIu32 "\n", scenario, g.td_setup, g.td_start, g.td_stop);
}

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
                if (ok) {
                    uint64_t cnt = v[2] < 0 ? (uint64_t)(-(int64_t)v[2]) : (uint64_t)v[2]; /* |count| */
                    g.steps += cnt;
                    note_steps((uint32_t)v[0], cnt); /* v[0] is the oid */
                }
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

/* ---------------------------------------------------------------- trapq head-sentinel guard (contract amendment 85)
 *
 * The vendored kin_extruder.c pa_range_integrate (and the same walk in kin_shaper.c) steps back with list_prev_entry() while the start of
 * its integration window is negative. When the first move of a trapq starts at print_time 1.0 + half the smoothing time or earlier,
 * trapq_append puts a null move in front of it that starts less than half a smoothing time after time 0, and the first
 * itersolve_generate_steps call generates steps "just past stepper activity" on that null move; there the window reaches back past the
 * head sentinel: list_prev_entry(head sentinel) is container_of(&tq->moves.root, struct move, node), the list root inside struct trapq
 * read as the node of a fake struct move whose other 80 bytes (offsetof(struct move, node)) are whatever precedes the trapq allocation in
 * the heap. In the D2 runs glibc and musl on the PC happened to give zeros or denormals there, which add nothing; the ESP32-S3 heap had a NaN in
 * half_accel, which made the extruder generate spurious steps (d2_3: 37914 steps on the chip, 37896 on the PC).
 *
 * No vendored file may change, so every trapq the driver allocates (opcode 30 and a handle first seen as an argument) gets a real, calloc'd
 * all-zero struct move as the predecessor of its head sentinel:
 *     guard->node.prev = &tail->node, guard->node.next = &head->node, head->node.prev = &guard->node
 * The walk then reads zeros, which is exactly the arithmetic the PC did, and the next step back reaches the tail sentinel (move_t =
 * NEVER_TIME), which ends it. The expected digests and the F3 reference stay valid and the result no longer depends on the heap. The link is
 * undone before trapq_free: its list_del of the head sentinel would otherwise leave the list root pointing at freed memory.
 * Rule for the stage-2 core (contract amendment 85): every trapq the core allocates gets the same guard, or the core proves that its first
 * move starts after 1.0 + half the smoothing time; the ESP heap makes this a real failure, not a theoretical one. */

/* Test hooks (the selftest of pc_main.c only): how a trapq is allocated and released, and whether it gets the guard. The defaults are the
 * production behaviour: trapq_alloc, trapq_free, guard on. */
static struct trapq* (*tq_alloc_fn)(void) = trapq_alloc;
static void (*tq_free_fn)(struct trapq*) = trapq_free;
static int tq_guard_on = 1;

void kcp_test_trapq_hooks(struct trapq* (*alloc_fn)(void), void (*free_fn)(struct trapq*), int guard) {
    tq_alloc_fn = alloc_fn ? alloc_fn : trapq_alloc;
    tq_free_fn = free_fn ? free_fn : trapq_free;
    tq_guard_on = guard;
}

static struct trapq* tq_new(void) {
    struct trapq* tq = tq_alloc_fn();
    if (!tq || !tq_guard_on) return tq;
    struct move* head = list_first_entry(&tq->moves, struct move, node);
    struct move* tail = list_last_entry(&tq->moves, struct move, node);
    struct move* guard = calloc(1, sizeof *guard);
    if (!guard) {
        tq_free_fn(tq);
        return NULL;
    }
    guard->node.prev = &tail->node;
    guard->node.next = &head->node;
    head->node.prev = &guard->node;
    return tq;
}

static void tq_release(struct trapq* tq) {
    struct move* head = list_first_entry(&tq->moves, struct move, node);
    if (head->node.prev != &tq->moves.root) { /* guarded: take the guard out again and free it */
        struct move* guard = list_prev_entry(head, node);
        head->node.prev = &tq->moves.root;
        free(guard);
    }
    tq_free_fn(tq);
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
        return tq_new();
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
        if (kind == K_SK) note_sk(g.cnt[K_SK] - 1, SK_CART, 'x'); /* the placeholder is cartesian_stepper_alloc('x') */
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
    memset(g.sk_kind, 0, sizeof g.sk_kind);
    memset(g.sk_axis, 0, sizeof g.sk_axis);
    memset(g.sk_orig1, 0, sizeof g.sk_orig1);
    memset(g.sc_sk1, 0, sizeof g.sc_sk1);
    memset(g.sc_oid, 0, sizeof g.sc_oid);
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
        if (put_handle(K_SC, stepcompress_alloc(oid))) return 4;
        g.sc_oid[g.cnt[K_SC] - 1] = oid;
        return 0;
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
        int counted = hooks && hooks->ops_read;
        if (counted) hooks->ops_read(before);
        int32_t rv = itersolve_generate_steps(sk, ft);
        if (counted) {
            hooks->ops_read(after);
            note_generate(o, before, after);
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
        unsigned osk, osc;
        struct stepper_kinematics* sk = rh(rd, K_SK, &osk);
        struct stepcompress* sc = rh(rd, K_SC, &osc);
        double dist = rdbl(rd);
        CHK();
        itersolve_set_stepcompress(sk, sc, dist);
        if (osc < KCP_MAXH && osk < KCP_MAXH) g.sc_sk1[osc] = (uint16_t)(osk + 1);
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
        return put_handle(K_TQ, tq_new()) ? 4 : 0;
    case 31: {
        unsigned o;
        struct trapq* tq = rh(rd, K_TQ, &o);
        CHK();
        tq_release(tq);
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
        if (put_handle(K_SK, cartesian_stepper_alloc(axis))) return 4;
        note_sk(g.cnt[K_SK] - 1, SK_CART, axis);
        return 0;
    }
    case 37:
        if (put_handle(K_SK, extruder_stepper_alloc())) return 4;
        note_sk(g.cnt[K_SK] - 1, SK_EXTR, 0);
        return 0;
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
        if (put_handle(K_SK, input_shaper_alloc())) return 4;
        note_sk(g.cnt[K_SK] - 1, SK_SHAPER, 0);
        return 0;
    case 41: {
        unsigned osk, oorig;
        struct stepper_kinematics* sk = rh(rd, K_SK, &osk);
        struct stepper_kinematics* orig = rh(rd, K_SK, &oorig);
        CHK();
        int32_t rv = input_shaper_set_sk(sk, orig);
        if (rv == 0 && osk < KCP_MAXH && oorig < KCP_MAXH) {
            g.sk_kind[osk] = SK_SHAPER;
            g.sk_orig1[osk] = (uint16_t)(oorig + 1);
        }
        ret32(rv);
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
        g.td_setup++;
        return 0;
    }
    case 47: {
        struct trdispatch* td = rh(rd, K_TD, NULL);
        uint32_t reason = r32(rd);
        CHK();
        trdispatch_start(td, reason);
        g.td_start++;
        return 0;
    }
    case 48: {
        struct trdispatch* td = rh(rd, K_TD, NULL);
        CHK();
        trdispatch_stop(td);
        g.td_stop++;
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
    if (hooks && hooks->ops_read) hooks->ops_read(g.run_ops0);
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
    if (hooks && hooks->ops_read) {
        uint64_t run_ops1[KCP_NOPS];
        hooks->ops_read(run_ops1);
        ops_report(scenario, run_ops1);
    }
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
