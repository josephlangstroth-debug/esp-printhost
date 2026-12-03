/* SPDX-License-Identifier: GPL-3.0-only
 * Entry point of the PC build of the P10 replay driver (kc_p10_replay, x86-64 and aarch64):
 *   kc_p10_replay [--selftest] [--selftest-ops] [--fnv] <pack.kcp1>...
 * Replays each pack (scenario id = file name without .kcp1) and returns the worst exit code of kcp_run; 2 is usage.
 * --fnv adds, after each pack, the FNV-1a history lines of the D2 check (harness.c report()). */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "driver_core.h"
#include "list.h"
#include "msgblock.h"
#include "serialqueue.h"
#include "stepcompress.h"
#include "trapq.h"

/* ---------------------------------------------------------------- selftest helpers */

static int fail(const char* name, const char* what) {
    printf("selftest %s FAIL %s\n", name, what);
    return 1;
}

/* A KCP1 pack under construction: header room first, little-endian fields appended, pk_end fills in the header. */
typedef struct {
    uint8_t b[2048];
    size_t n;
    uint32_t nrec;
} pk_t;

static void pk_init(pk_t* p) {
    memset(p->b, 0, 12);
    p->n = 12;
    p->nrec = 0;
}
static void p8(pk_t* p, uint8_t v) { p->b[p->n++] = v; }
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
static void prec(pk_t* p, uint8_t op) { /* start a record */
    p->nrec++;
    p8(p, op);
}
static size_t pk_end(pk_t* p) {
    memcpy(p->b, "KCP1", 4);
    p->b[4] = 1;
    p->b[8] = (uint8_t)p->nrec;
    return p->n;
}

/* stdout captured into a temporary file, so the driver's printf output can be checked and the selftest output stays pristine */
typedef struct {
    FILE* tf;
    int saved;
} cap_t;

static int cap_begin(cap_t* c) {
    fflush(stdout);
    c->tf = tmpfile();
    c->saved = dup(1);
    if (c->tf && c->saved >= 0 && dup2(fileno(c->tf), 1) >= 0) return 0;
    if (c->tf) fclose(c->tf);
    if (c->saved >= 0) close(c->saved);
    return -1;
}

static void cap_end(cap_t* c, char* out, size_t cap) {
    fflush(stdout);
    dup2(c->saved, 1);
    close(c->saved);
    rewind(c->tf);
    size_t got = fread(out, 1, cap - 1, c->tf);
    out[got] = 0;
    fclose(c->tf);
}

/* kcp_run with its output captured into out (NUL terminated); returns kcp_run's code, -1 if capturing failed */
static int run_captured(const uint8_t* pack, size_t len, const char* scenario, char* out, size_t cap) {
    cap_t c;
    if (cap_begin(&c) != 0) return -1;
    int rc = kcp_run(pack, len, scenario, NULL);
    cap_end(&c, out, cap);
    return rc;
}

/* ---------------------------------------------------------------- the checks */

static int check_vlq(void) {
    static const struct {
        uint8_t b[5];
        size_t n;
        int32_t want;
        int used;
    } v[] = {
        {{0x00}, 1, 0, 1},
        {{0x7f}, 1, -1, 1},
        {{0x5f}, 1, 95, 1},
        {{0x80, 0x60}, 2, 96, 2},
        {{0xff, 0x5f}, 2, -33, 2},
        {{0x87, 0xff, 0xff, 0xff, 0x7f}, 5, 0x7fffffff, 5},
    };
    for (size_t i = 0; i < sizeof v / sizeof v[0]; i++) {
        int32_t got = 12345;
        int used = kcp_vlq_decode(v[i].b, v[i].n, &got);
        if (used != v[i].used || got != v[i].want) return fail("vlq", "decode");
    }
    static const uint8_t trunc[] = {0x80};
    int32_t got = 0;
    if (kcp_vlq_decode(trunc, 1, &got) != 0) return fail("vlq", "truncated input accepted");
    printf("selftest vlq ok\n");
    return 0;
}

static uint64_t g_seen_min;
static int g_seen_n;
static void clamp_cb(void* user, const struct queue_message* qm) {
    (void)user;
    g_seen_min = qm->min_clock;
    g_seen_n++;
}

/* one message through serialqueue_send_batch; returns how many the callback saw */
static int send_one_batch(uint64_t min_clock, uint64_t req_clock) {
    uint32_t data[1] = {1};
    struct queue_message* qm = message_alloc_and_encode(data, 1);
    qm->min_clock = min_clock;
    qm->req_clock = req_clock;
    struct list_head list;
    list_init(&list);
    list_add_tail(&qm->node, &list);
    struct command_queue* cq = serialqueue_alloc_commandqueue();
    g_seen_n = 0;
    serialqueue_send_batch(NULL, cq, &list);
    serialqueue_free_commandqueue(cq);
    return g_seen_n;
}

static int check_clamp(void) {
    kcp_shim_set_batch_cb(clamp_cb, NULL);
    if (send_one_batch(0, 10000000000ULL) != 1 || g_seen_min != 7852516352ULL) return fail("clamp", "min_clock is not req_clock - 2^31");
    if (send_one_batch(0, (uint64_t)BACKGROUND_PRIORITY_CLOCK) != 1 || g_seen_min != 0) return fail("clamp", "background clock clamped");
    kcp_shim_set_batch_cb(NULL, NULL);
    printf("selftest clamp ok\n");
    return 0;
}

/* X home of the D2 scenarios in miniature: 10 mm at 100 mm/s, 320 steps/mm, 168 MHz */
static size_t build_tinypack(pk_t* p) {
    static const double move[13] = {1.0, 0.0, 0.1, 0.0, 0, 0, 0, 1, 0, 0, 100.0, 100.0, 0.0};
    pk_init(p);
    prec(p, 0), p32(p, 0), p8(p, 't'), p32(p, 0);                /* serialqueue_alloc(0,'t',0) */
    prec(p, 3);                                                  /* serialqueue_alloc_commandqueue */
    prec(p, 12), p32(p, 1);                                      /* stepcompress_alloc(1) */
    prec(p, 13), p16(p, 0), p32(p, 4200), p32(p, 1), p32(p, 2);  /* stepcompress_fill(sc0,4200,1,2) */
    prec(p, 30);                                                 /* trapq_alloc */
    prec(p, 36), p8(p, 'x');                                     /* cartesian_stepper_alloc('x') */
    prec(p, 26), p16(p, 0), p16(p, 0), pd(p, 1 / 320.0);         /* itersolve_set_stepcompress(sk0,sc0,1/320) */
    prec(p, 25), p16(p, 0), p16(p, 0xffff);                      /* itersolve_set_trapq(sk0,NULL) */
    prec(p, 25), p16(p, 0), p16(p, 0);                           /* itersolve_set_trapq(sk0,tq0) */
    prec(p, 8), p16(p, 0), p16(p, 1), p16(p, 0), p32(p, 500);    /* steppersync_alloc(sq0,[sc0],500) */
    prec(p, 10), p16(p, 0), pd(p, 0.0), pd(p, 168e6);            /* steppersync_set_time(ss0,0,168e6) */
    prec(p, 32), p16(p, 0);                                      /* trapq_append(tq0, 13 doubles) */
    for (int i = 0; i < 13; i++) pd(p, move[i]);
    prec(p, 22), p16(p, 0), pd(p, 2.0);                          /* itersolve_generate_steps(sk0,2.0) */
    prec(p, 11), p16(p, 0), p64(p, 336000000), p64(p, 0);        /* steppersync_flush(ss0,336000000,0) */
    return pk_end(p);
}

static int check_tinypack(void) {
    pk_t p;
    size_t n = build_tinypack(&p);
    static char o1[4096], o2[4096], po[256];
    int r1 = run_captured(p.b, n, "tiny", o1, sizeof o1);
    int r2 = run_captured(p.b, n, "tiny", o2, sizeof o2);
    if (r1 != 0 || r2 != 0) return fail("tinypack", "kcp_run did not return 0");
    const char* q = strstr(o1, " queue_step=");
    if (!q || atoi(q + 12) <= 0) return fail("tinypack", "no queue_step message");
    if (!strstr(o1, " set_next_step_dir=1 ")) return fail("tinypack", "set_next_step_dir is not 1");
    if (!strstr(o1, " steps=3200 ")) return fail("tinypack", "steps is not 3200");
    if (!strstr(o1, " D_pay=") || !strstr(o1, " D_full=") || !strstr(o1, " D_batch=") || !strstr(o1, "rets scenario=tiny "))
        return fail("tinypack", "digest or rets line missing");
    if (strstr(o1, "errorf")) return fail("tinypack", "errorf was called");
    if (strcmp(o1, o2) != 0) return fail("tinypack", "two runs differ");
    cap_t c;
    if (cap_begin(&c) != 0) return fail("tinypack", "cannot capture stdout");
    int pr = kcp_trdispatch_probe();
    cap_end(&c, po, sizeof po);
    if (pr != 0 || strcmp(po, "trdispatch probe ok\n") != 0) return fail("tinypack", "trdispatch probe");
    printf("selftest tinypack ok\n");
    return 0;
}

static int check_pysend(void) {
    pk_t p;
    pk_init(&p);
    prec(&p, 0), p32(&p, 0), p8(&p, 't'), p32(&p, 0);  /* serialqueue_alloc */
    prec(&p, 3);                                       /* serialqueue_alloc_commandqueue */
    prec(&p, 5), p16(&p, 0), p16(&p, 0);               /* serialqueue_send(sq0, cq0, [1,2,3], min 0, req 10, notify 0) */
    p16(&p, 3), p8(&p, 1), p8(&p, 2), p8(&p, 3);
    p64(&p, 0), p64(&p, 10), p64(&p, 0);
    size_t n = pk_end(&p);
    static char o[2048];
    if (run_captured(p.b, n, "py", o, sizeof o) != 0) return fail("pysend", "kcp_run did not return 0");
    static const char* empty = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
    static const char* names[3] = {" D_pay=", " D_full=", " D_batch="};
    char want[96];
    for (int i = 0; i < 3; i++) {
        snprintf(want, sizeof want, "%s%s", names[i], empty);
        if (!strstr(o, want)) return fail("pysend", "digest is not the empty-stream SHA-256");
    }
    if (!strstr(o, " msgs=0 ")) return fail("pysend", "msgs is not 0");
    if (!strstr(o, " pysends=1 ")) return fail("pysend", "pysends is not 1");
    printf("selftest pysend ok\n");
    return 0;
}

/* contract 4.1: a handle is created when first seen as an argument or a return value. The packs below name handles that no earlier
 * row allocated; the ordinal that equals the number of handles of its kind so far is a new handle, any other unallocated one is not. */
static int check_argfirst(void) {
    static char o[2048];
    pk_t p;
    /* serialqueue_send(sq0, cq0, [1,2,3], 0, 10, 0) with neither allocated before: both handles are first seen as arguments */
    pk_init(&p);
    prec(&p, 5), p16(&p, 0), p16(&p, 0);
    p16(&p, 3), p8(&p, 1), p8(&p, 2), p8(&p, 3);
    p64(&p, 0), p64(&p, 10), p64(&p, 0);
    size_t n = pk_end(&p);
    if (run_captured(p.b, n, "argfirst", o, sizeof o) != 0) return fail("argfirst", "send with handles first seen as arguments");
    if (!strstr(o, " pysends=1 ")) return fail("argfirst", "the send did not run");
    /* trapq_set_position(tq0) first seen as an argument, trapq_alloc returns ordinal 1, trapq_set_position(tq1) names it,
     * trapq_set_position(tq2) is the next new handle: ordinals follow first appearance across arguments and returns */
    pk_init(&p);
    for (unsigned ord = 0; ord < 3; ord++) {
        if (ord == 1) prec(&p, 30);
        prec(&p, 34), p16(&p, ord), pd(&p, 0.0), pd(&p, 1.0), pd(&p, 2.0), pd(&p, 3.0);
    }
    n = pk_end(&p);
    if (run_captured(p.b, n, "argfirst", o, sizeof o) != 0) return fail("argfirst", "ordinals across an argument and a return");
    /* ordinal 2 while only ordinal 0 exists is a gap */
    pk_init(&p);
    prec(&p, 34), p16(&p, 0), pd(&p, 0.0), pd(&p, 1.0), pd(&p, 2.0), pd(&p, 3.0);
    prec(&p, 34), p16(&p, 2), pd(&p, 0.0), pd(&p, 1.0), pd(&p, 2.0), pd(&p, 3.0);
    n = pk_end(&p);
    if (run_captured(p.b, n, "argfirst", o, sizeof o) != 4) return fail("argfirst", "an ordinal past the next unused one was accepted");
    /* a freed handle is not a new one */
    pk_init(&p);
    prec(&p, 30);
    prec(&p, 31), p16(&p, 0);
    prec(&p, 34), p16(&p, 0), pd(&p, 0.0), pd(&p, 1.0), pd(&p, 2.0), pd(&p, 3.0);
    n = pk_end(&p);
    if (run_captured(p.b, n, "argfirst", o, sizeof o) != 4) return fail("argfirst", "a freed handle was accepted");
    printf("selftest argfirst ok\n");
    return 0;
}

static int check_badpack(void) {
    static char o[1024];
    static const uint8_t bad_magic[] = {'K', 'C', 'P', '0', 1, 0, 0, 0, 0, 0, 0, 0};
    static const uint8_t bad_version[] = {'K', 'C', 'P', '1', 2, 0, 0, 0, 0, 0, 0, 0};
    static const uint8_t op7[] = {'K', 'C', 'P', '1', 1, 0, 0, 0, 1, 0, 0, 0, 7};
    static const uint8_t op49[] = {'K', 'C', 'P', '1', 1, 0, 0, 0, 1, 0, 0, 0, 49};
    static const uint8_t cut[] = {'K', 'C', 'P', '1', 1, 0, 0, 0, 1, 0, 0, 0, 12}; /* stepcompress_alloc without its oid */
    static const uint8_t trailing[] = {'K', 'C', 'P', '1', 1, 0, 0, 0, 0, 0, 0, 0, 0};
    static const uint8_t ord64[] = {'K', 'C', 'P', '1', 1, 0, 0, 0, 1, 0, 0, 0, 15, 64, 0}; /* stepcompress_free(ordinal 64) */
    static const struct {
        const uint8_t* b;
        size_t n;
        int want;
        const char* what;
    } t[] = {
        {bad_magic, sizeof bad_magic, 4, "magic KCP0"},
        {bad_version, sizeof bad_version, 4, "version 2"},
        {op7, sizeof op7, 3, "opcode 7"},
        {op49, sizeof op49, 4, "opcode 49"},
        {cut, sizeof cut, 4, "record cut after its opcode"},
        {trailing, sizeof trailing, 4, "trailing byte"},
        {ord64, sizeof ord64, 4, "handle ordinal 64"},
    };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) {
        int rc = run_captured(t[i].b, t[i].n, "bad", o, sizeof o);
        if (rc != t[i].want) {
            printf("selftest badpack FAIL %s: exit %d, want %d\n", t[i].what, rc, t[i].want);
            return 1;
        }
    }
    printf("selftest badpack ok\n");
    return 0;
}

/* FIPS 180-4 vectors; prints "selftest sha256 ok" or "selftest sha256 FAIL <got>" and returns 0 or 1. */
static int check_sha256(void) {
    static const struct {
        const char* msg;
        const char* want;
    } v[] = {
        {"", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"},
        {"abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"},
        {"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
         "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"},
    };
    uint8_t d[32];
    char hex[65];
    kcp_sha256_t c;
    for (size_t i = 0; i < sizeof v / sizeof v[0]; i++) {
        kcp_sha256_init(&c);
        kcp_sha256_update(&c, v[i].msg, strlen(v[i].msg));
        kcp_sha256_final(&c, d);
        kcp_sha256_hex(d, hex);
        if (strcmp(hex, v[i].want) != 0) {
            printf("selftest sha256 FAIL %s\n", hex);
            return 1;
        }
    }
    /* one million 'a' in 1000-byte updates (1000 is not a multiple of 64: exercises the pending-block path) */
    {
        uint8_t chunk[1000];
        memset(chunk, 'a', sizeof chunk);
        kcp_sha256_init(&c);
        for (int i = 0; i < 1000; i++) kcp_sha256_update(&c, chunk, sizeof chunk);
        kcp_sha256_final(&c, d);
        kcp_sha256_hex(d, hex);
        if (strcmp(hex, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0") != 0) {
            printf("selftest sha256 FAIL %s\n", hex);
            return 1;
        }
    }
    printf("selftest sha256 ok\n");
    return 0;
}

/* ---------------------------------------------------------------- the trapq head-sentinel guard (contract amendment 85) */

/* A trapq made as trapq_alloc makes it, with a struct move full of NaN right in front of it. list_prev_entry() of the head sentinel is the list
 * root of the trapq read as the node of a struct move, so these are the 80 bytes an unguarded pressure-advance walk past the head sentinel reads
 * (the ESP32-S3 heap had a NaN in half_accel there; glibc and musl give zeros, which is why the PC never saw it). */
struct hostile_tq {
    double front[10]; /* print_time, move_t, start_v, half_accel, start_pos x y z, axes_r x y z: struct move up to its node */
    struct trapq tq;
};
_Static_assert(sizeof(((struct hostile_tq*)0)->front) == offsetof(struct move, node), "front is the struct move that precedes the list root");
_Static_assert(offsetof(struct hostile_tq, tq) == offsetof(struct move, node), "the list root is where struct move ends");

static struct trapq* hostile_alloc(void) {
    struct hostile_tq* h = malloc(sizeof *h);
    if (!h) return NULL;
    const uint64_t nan_bits = 0x7ff8000000000000ULL;
    for (int i = 0; i < 10; i++) memcpy(&h->front[i], &nan_bits, 8);
    memset(&h->tq, 0, sizeof h->tq);
    list_init(&h->tq.moves);
    list_init(&h->tq.history);
    struct move* head = move_alloc();
    struct move* tail = move_alloc();
    tail->print_time = tail->move_t = 9999999999999999.9; /* NEVER_TIME of trapq.c */
    list_add_head(&head->node, &h->tq.moves);
    list_add_tail(&tail->node, &h->tq.moves);
    return &h->tq;
}

static void hostile_free(struct trapq* tq) {
    while (!list_empty(&tq->moves)) {
        struct move* m = list_first_entry(&tq->moves, struct move, node);
        list_del(&m->node);
        free(m);
    }
    while (!list_empty(&tq->history)) {
        struct move* m = list_first_entry(&tq->history, struct move, node);
        list_del(&m->node);
        free(m);
    }
    free((char*)tq - offsetof(struct hostile_tq, tq));
}

/* An extruder with pressure advance (smooth time 0.02, so half 0.01) whose only move starts at print_time 1.0, as the extruder of d2_3 does:
 * trapq_append puts a null move [0, 1.0) in front of it, and the first itersolve_generate_steps call generates "just past stepper activity"
 * on that null move from time 0, where the smoothing window reaches back past the head sentinel (the walk of kin_extruder.c pa_range_integrate).
 * The move is 3 mm (accel 0.1 s, cruise 0.5 s, decel 0.1 s) at 2298.03 steps/mm; the smoothed pressure advance overshoots the end by about
 * 0.02 mm, so the stepper makes 6996 steps (a direction change in front of the last 51). */
static size_t build_guardpack(pk_t* p) {
    static const double move[13] = {1.0, 0.1, 0.5, 0.1, 0, 0, 0, 1, 1, 0, 0.0, 5.0, 50.0};
    pk_init(p);
    prec(p, 0), p32(p, 0), p8(p, 't'), p32(p, 0);                /* serialqueue_alloc(0,'t',0) */
    prec(p, 3);                                                  /* serialqueue_alloc_commandqueue */
    prec(p, 30);                                                 /* trapq_alloc: tq0 */
    prec(p, 37);                                                 /* extruder_stepper_alloc: sk0 */
    prec(p, 12), p32(p, 1);                                      /* stepcompress_alloc(1) */
    prec(p, 13), p16(p, 0), p32(p, 4200), p32(p, 1), p32(p, 2);  /* stepcompress_fill(sc0,4200,1,2) */
    prec(p, 26), p16(p, 0), p16(p, 0), pd(p, 1 / 2298.03);       /* itersolve_set_stepcompress(sk0,sc0,1/2298.03) */
    prec(p, 25), p16(p, 0), p16(p, 0);                           /* itersolve_set_trapq(sk0,tq0) */
    prec(p, 39), p16(p, 0), pd(p, 0.0), pd(p, 0.03), pd(p, 0.02); /* extruder_set_pressure_advance(sk0,0.0,0.03,0.02) */
    prec(p, 8), p16(p, 0), p16(p, 1), p16(p, 0), p32(p, 500);    /* steppersync_alloc(sq0,[sc0],500) */
    prec(p, 10), p16(p, 0), pd(p, 0.0), pd(p, 168e6);            /* steppersync_set_time(ss0,0,168e6) */
    prec(p, 32), p16(p, 0);                                      /* trapq_append(tq0, 13 doubles) */
    for (int i = 0; i < 13; i++) pd(p, move[i]);
    prec(p, 22), p16(p, 0), pd(p, 0.5);                          /* itersolve_generate_steps(sk0,0.5) */
    prec(p, 22), p16(p, 0), pd(p, 2.0);                          /* itersolve_generate_steps(sk0,2.0) */
    prec(p, 11), p16(p, 0), p64(p, 336000000), p64(p, 0);        /* steppersync_flush(ss0,336000000,0) */
    prec(p, 31), p16(p, 0);                                      /* trapq_free(tq0): with its moves, the guard is unlinked first */
    return pk_end(p);
}

/* The replay allocates every trapq with a guard: a real all-zero struct move in front of the head sentinel, so that the walk past it reads
 * zeros whatever the heap holds there. Pinned three ways on the pack above: the plain run (the reference), the run with the NaN struct move in
 * front of the trapq and the guard on (must be byte-identical), and the same run with the guard off (must differ: if it did not, the poison
 * would be no poison and the second comparison would prove nothing). Without the guard in kcp_run the second comparison fails. */
static int check_trapq_guard(void) {
    pk_t p;
    size_t n = build_guardpack(&p);
    static char ref[4096], guarded[4096], bare[4096];
    int r0 = run_captured(p.b, n, "guard", ref, sizeof ref);
    kcp_test_trapq_hooks(hostile_alloc, hostile_free, 1);
    int r1 = run_captured(p.b, n, "guard", guarded, sizeof guarded);
    kcp_test_trapq_hooks(hostile_alloc, hostile_free, 0);
    int r2 = run_captured(p.b, n, "guard", bare, sizeof bare);
    kcp_test_trapq_hooks(NULL, NULL, 1);
    const char* why = NULL;
    if (r0 != 0 || r1 != 0) why = "kcp_run did not return 0 on the plain run or the guarded NaN run";
    else if (!strstr(ref, " steps=6996 ") || !strstr(ref, " D_pay=") || !strstr(ref, "rets scenario=guard ")) why = "the plain run is not the 6996-step extruder move";
    else if (strstr(ref, "errorf")) why = "errorf was called in the plain run";
    else if (strcmp(ref, guarded) != 0) why = "a NaN struct move in front of the trapq changes the guarded run";
    else if (r2 == 0 && strcmp(ref, bare) == 0) why = "the NaN struct move does not change the unguarded run (the poison is not effective)";
    if (why) { /* the three outputs, so that a failure can be read without a rerun */
        printf("selftest trapq-guard FAIL %s (exit codes %d %d %d)\n--- plain\n%s--- guarded, NaN in front\n%s--- unguarded, NaN in front\n%s", why, r0, r1,
               r2, ref, guarded, bare);
        return 1;
    }
    printf("selftest trapq-guard ok\n");
    return 0;
}

static int selftest(void) {
    int (*const checks[])(void) = {check_vlq, check_clamp, check_tinypack, check_pysend, check_argfirst, check_badpack, check_sha256, check_trapq_guard};
    int n = (int)(sizeof checks / sizeof checks[0]);
    for (int i = 0; i < n; i++)
        if (checks[i]() != 0) return 1;
    printf("selftest: ok (%d checks)\n", n);
    return 0;
}

/* ---------------------------------------------------------------- the operation counters (--selftest-ops) */

/* A fake ops_read: every call returns the counters and then adds a fixed amount to five classes, so the delta of the two reads around one
 * itersolve_generate_steps call is exactly that amount (add 7000, mul 3000, eq 2000, i2d 1000, neg 1000: cmp 2000, conv 2000, total
 * 14000) and the reads between calls (the start and the end of the run, one before and one after each call) are countable. */
static uint64_t g_fake[KCP_NOPS];
static void fake_ops_read(uint64_t out[KCP_NOPS]) {
    memcpy(out, g_fake, sizeof g_fake);
    g_fake[KO_ADD] += 7000;
    g_fake[KO_MUL] += 3000;
    g_fake[KO_EQ] += 2000;
    g_fake[KO_I2D] += 1000;
    g_fake[KO_NEG] += 1000;
}

/* kcp_run of a pack with the fake counters, output captured; the counters restart at zero */
static int run_counted(const pk_t* p, size_t n, const char* id, char* out, size_t cap) {
    static const kcp_hooks_t hooks = {fake_ops_read};
    memset(g_fake, 0, sizeof g_fake);
    cap_t c;
    if (cap_begin(&c) != 0) return -1;
    int rc = kcp_run(p->b, n, id, &hooks);
    cap_end(&c, out, cap);
    return rc;
}

/* one move on a fresh set of objects: the records of build_tinypack with the kinematics allocated by rows of alloc_op (36 with ax, 37
 * extruder), the stepcompress oid, and a cruise of cruise_t seconds along axes_r */
static void build_move(pk_t* p, uint8_t alloc_op, char ax, uint32_t oid, double cruise_t, const double axes_r[3]) {
    const double move[13] = {1.0, 0.0, cruise_t, 0.0, 0, 0, 0, axes_r[0], axes_r[1], axes_r[2], 100.0, 100.0, 0.0};
    prec(p, 0), p32(p, 0), p8(p, 't'), p32(p, 0);                /* serialqueue_alloc */
    prec(p, 3);                                                  /* serialqueue_alloc_commandqueue */
    prec(p, 12), p32(p, oid);                                    /* stepcompress_alloc(oid) */
    prec(p, 13), p16(p, 0), p32(p, 4200), p32(p, 1), p32(p, 2);  /* stepcompress_fill */
    prec(p, 30);                                                 /* trapq_alloc */
    prec(p, alloc_op);
    if (alloc_op == 36) p8(p, (uint8_t)ax);
    prec(p, 26), p16(p, 0), p16(p, 0), pd(p, 1 / 320.0);         /* itersolve_set_stepcompress(sk0,sc0,1/320) */
    prec(p, 25), p16(p, 0), p16(p, 0);                           /* itersolve_set_trapq(sk0,tq0) */
    prec(p, 8), p16(p, 0), p16(p, 1), p16(p, 0), p32(p, 500);    /* steppersync_alloc(sq0,[sc0],500) */
    prec(p, 10), p16(p, 0), pd(p, 0.0), pd(p, 168e6);            /* steppersync_set_time */
    prec(p, 32), p16(p, 0);                                      /* trapq_append */
    for (int i = 0; i < 13; i++) pd(p, move[i]);
}

static void build_generate_flush(pk_t* p, unsigned sk) {
    prec(p, 22), p16(p, sk), pd(p, 2.0);                         /* itersolve_generate_steps */
    prec(p, 11), p16(p, 0), p64(p, 336000000), p64(p, 0);        /* steppersync_flush */
}

#define WANT(str)                                                           \
    do {                                                                    \
        if (!strstr(o, str)) return fail(name, "missing: " str);            \
    } while (0)
#define WANT_NOT(str)                                                       \
    do {                                                                    \
        if (strstr(o, str)) return fail(name, "unexpected: " str);          \
    } while (0)

/* two cases: ordinal 0 of the first is an X stepper (oid 1, 3200 steps), ordinal 0 of the second a Y stepper (oid 2, 1600 steps). The
 * ordinals restart at the CASE record, so counts kept per ordinal would put the X operations under Y. Reads: start, 2 per call, end. */
static int check_ops_cases(void) {
    static const char* name = "ops-cases";
    static const double ax_x[3] = {1, 0, 0}, ax_y[3] = {0, 1, 0};
    static char o[8192];
    pk_t p;
    pk_init(&p);
    build_move(&p, 36, 'x', 1, 0.1, ax_x);
    build_generate_flush(&p, 0);
    prec(&p, 0xf2), p32(&p, 1);                                  /* CASE 1 */
    build_move(&p, 36, 'y', 2, 0.05, ax_y);
    build_generate_flush(&p, 0);
    size_t n = pk_end(&p);
    if (run_counted(&p, n, "opsA", o, sizeof o) != 0) return fail(name, "kcp_run did not return 0");
    WANT("ops scenario=opsA axis=X steps=3200 adddf3=7000 subdf3=0 muldf3=3000 divdf3=0 cmp=2000 conv=2000 total=14000 per_step=4.37\n");
    WANT("ops scenario=opsA axis=Y steps=1600 adddf3=7000 subdf3=0 muldf3=3000 divdf3=0 cmp=2000 conv=2000 total=14000 per_step=8.75\n");
    WANT_NOT(" axis=Z ");
    WANT_NOT(" axis=E ");
    WANT("ops-note scenario=opsA shaper=no\n");
    /* the run read the counters 6 times (start, before and after each call, end): 3 gaps of 14000 outside the two calls */
    WANT("ops-other scenario=opsA total=42000\n");
    WANT("trdispatch-rows scenario=opsA mcu_setup=0 start=0 stop=0\n");   /* Q14: the rows of the W1 image are counted the same way */
    /* the order of the lines: the axes, the note, the other count, as the table of the plan prints them */
    if (strstr(o, "ops scenario=opsA axis=X ") > strstr(o, "ops scenario=opsA axis=Y ") || strstr(o, "ops-note") > strstr(o, "ops-other"))
        return fail(name, "line order");
    /* no counter hook, no ops line (the PC runs of KP pc) */
    static char o2[8192];
    if (run_captured(p.b, n, "opsA", o2, sizeof o2) != 0) return fail(name, "run without hooks");
    if (strstr(o2, "ops scenario=") || strstr(o2, "ops-note") || strstr(o2, "ops-other")) return fail(name, "ops line printed without hooks");
    printf("selftest ops-cases ok\n");
    return 0;
}

/* a shaper takes the label of the object given to input_shaper_set_sk, and the note says so; an extruder is E */
static int check_ops_shaper_extruder(void) {
    static const char* name = "ops-shaper";
    static const double ax_x[3] = {1, 0, 0};
    static char o[8192];
    pk_t p;
    /* sk0 = cartesian X, sk1 = input shaper over it (no pulses: the original's position), the steppers' steps go through sk1 */
    pk_init(&p);
    prec(&p, 0), p32(&p, 0), p8(&p, 't'), p32(&p, 0);
    prec(&p, 3);
    prec(&p, 12), p32(&p, 7);
    prec(&p, 13), p16(&p, 0), p32(&p, 4200), p32(&p, 1), p32(&p, 2);
    prec(&p, 30);
    prec(&p, 36), p8(&p, 'x');                                   /* sk0 */
    prec(&p, 40);                                                /* sk1 = input_shaper_alloc */
    prec(&p, 41), p16(&p, 1), p16(&p, 0);                        /* input_shaper_set_sk(sk1, sk0) */
    prec(&p, 26), p16(&p, 1), p16(&p, 0), pd(&p, 1 / 320.0);
    prec(&p, 25), p16(&p, 1), p16(&p, 0);
    prec(&p, 8), p16(&p, 0), p16(&p, 1), p16(&p, 0), p32(&p, 500);
    prec(&p, 10), p16(&p, 0), pd(&p, 0.0), pd(&p, 168e6);
    prec(&p, 32), p16(&p, 0);
    static const double mv[13] = {1.0, 0.0, 0.1, 0.0, 0, 0, 0, 1, 0, 0, 100.0, 100.0, 0.0};
    for (int i = 0; i < 13; i++) pd(&p, mv[i]);
    build_generate_flush(&p, 1);
    size_t n = pk_end(&p);
    if (run_counted(&p, n, "opsB", o, sizeof o) != 0) return fail(name, "kcp_run did not return 0");
    WANT("ops scenario=opsB axis=X steps=3200 adddf3=7000 ");
    WANT_NOT(" axis=Y ");
    WANT("ops-note scenario=opsB shaper=yes\n");
    /* the extruder */
    pk_init(&p);
    build_move(&p, 37, 0, 3, 0.1, ax_x);
    build_generate_flush(&p, 0);
    n = pk_end(&p);
    if (run_counted(&p, n, "opsC", o, sizeof o) != 0) return fail(name, "extruder: kcp_run did not return 0");
    WANT("ops scenario=opsC axis=E steps=3200 adddf3=7000 ");
    WANT_NOT(" axis=X ");
    WANT("ops-note scenario=opsC shaper=no\n");
    printf("selftest ops-shaper ok\n");
    return 0;
}

/* an itersolve_generate_steps call on an object without a label (a shaper that never got input_shaper_set_sk) adds to no axis: its
 * operations are in ops-other, and a run without any labelled call prints no axis line */
static int check_ops_unlabelled(void) {
    static const char* name = "ops-unlabelled";
    static char o[8192];
    pk_t p;
    pk_init(&p);
    prec(&p, 30);                                                /* trapq_alloc */
    prec(&p, 40);                                                /* sk0 = input_shaper_alloc, never given an original */
    prec(&p, 22), p16(&p, 0), pd(&p, 2.0);                       /* itersolve_generate_steps(sk0, 2.0): no trapq, no moves */
    size_t n = pk_end(&p);
    if (run_counted(&p, n, "opsD", o, sizeof o) != 0) return fail(name, "kcp_run did not return 0");
    WANT_NOT("ops scenario=");
    WANT("ops-note scenario=opsD shaper=yes\n");
    WANT("ops-other scenario=opsD total=42000\n");   /* 4 reads (start, before, after, end), 3 gaps */
    printf("selftest ops-unlabelled ok\n");
    return 0;
}

/* the trdispatch rows a run executes are counted (Q14 reads them from the W1 image) */
static int check_ops_trdispatch(void) {
    static const char* name = "ops-trdispatch";
    static char o[8192];
    pk_t p;
    pk_init(&p);
    prec(&p, 0), p32(&p, 0), p8(&p, 't'), p32(&p, 0);                              /* sq0 */
    prec(&p, 3);                                                                   /* cq0 */
    prec(&p, 44);                                                                  /* td0 = trdispatch_alloc */
    prec(&p, 45), p16(&p, 0), p16(&p, 0), p16(&p, 0), p32(&p, 5), p32(&p, 10), p32(&p, 11), p32(&p, 12);   /* trdispatch_mcu_alloc */
    prec(&p, 46), p16(&p, 0), p64(&p, 1000), p64(&p, 2000), p64(&p, 3000), p64(&p, 4000);                  /* trdispatch_mcu_setup */
    prec(&p, 47), p16(&p, 0), p32(&p, 1);                                          /* trdispatch_start(td0, 1) */
    prec(&p, 48), p16(&p, 0);                                                      /* trdispatch_stop(td0) */
    prec(&p, 47), p16(&p, 0), p32(&p, 1);
    prec(&p, 48), p16(&p, 0);
    size_t n = pk_end(&p);
    if (run_counted(&p, n, "opsT", o, sizeof o) != 0) return fail(name, "kcp_run did not return 0");
    WANT("trdispatch-rows scenario=opsT mcu_setup=1 start=2 stop=2\n");
    printf("selftest ops-trdispatch ok\n");
    return 0;
}

static int selftest_ops(void) {
    int (*const checks[])(void) = {check_ops_cases, check_ops_shaper_extruder, check_ops_unlabelled, check_ops_trdispatch};
    int n = (int)(sizeof checks / sizeof checks[0]);
    for (int i = 0; i < n; i++)
        if (checks[i]() != 0) return 1;
    printf("selftest-ops: ok (%d checks)\n", n);
    return 0;
}

/* ---------------------------------------------------------------- FNV-1a history check of the D2 *_keep packs */

/* FNV-1a over the 8 little-endian bytes of v: fnv() of harness.c:47 */
static uint64_t fnv(uint64_t h, uint64_t v) {
    for (int i = 0; i < 8; i++) {
        h ^= (v >> (8 * i)) & 0xff;
        h *= 1099511628211ULL;
    }
    return h;
}

#define FNV_BASIS 1469598103934665603ULL
#define FNV_HIST 200000

/* After a replay: "fnv scenario=<id> stepper=<i> steps=<n> cmds=<n> digest=<16 hex>" per stepcompress ordinal and the nested
 * "fnv scenario=<id> digest=<16 hex>", with the formulas of report() in harness.c:55-63 (history of the whole run, steps = sum of
 * |step_count|). Meaningful for the *_keep packs, which never clear the history. */
static void print_fnv(const char* id) {
    static struct pull_history_steps hist[FNV_HIST];
    uint64_t dig = FNV_BASIS;
    for (unsigned i = 0;; i++) {
        struct stepcompress* sc = kcp_last_sc(i);
        if (!sc) break;
        long steps = 0, cmds = 0;
        int c = stepcompress_extract_old(sc, hist, FNV_HIST, 0, UINT64_MAX);
        uint64_t d = FNV_BASIS;
        for (int j = 0; j < c; j++) {
            steps += labs(hist[j].step_count);
            cmds++;
            d = fnv(d, hist[j].first_clock);
            d = fnv(d, hist[j].last_clock);
            d = fnv(d, (uint64_t)hist[j].start_position);
            d = fnv(d, (uint64_t)(int64_t)hist[j].step_count);
            d = fnv(d, (uint64_t)(int64_t)hist[j].interval);
            d = fnv(d, (uint64_t)(int64_t)hist[j].add);
        }
        dig = fnv(dig, d);
        printf("fnv scenario=%s stepper=%u steps=%ld cmds=%ld digest=%016llx\n", id, i, steps, cmds, (unsigned long long)d);
    }
    printf("fnv scenario=%s digest=%016llx\n", id, (unsigned long long)dig);
}

/* ---------------------------------------------------------------- replay of pack files */

/* replay one file: kcp_run's code, or 4 if the file cannot be read; with fnv_lines, the history lines follow the replay's own lines */
static int replay_file(const char* path, int fnv_lines) {
    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "kc_p10_replay: cannot open %s\n", path);
        return 4;
    }
    size_t cap = 1 << 16, len = 0;
    uint8_t* buf = malloc(cap);
    while (buf) {
        len += fread(buf + len, 1, cap - len, f);
        if (len < cap) break;
        uint8_t* nb = realloc(buf, cap * 2);
        if (!nb) {
            free(buf);
            buf = NULL;
            break;
        }
        buf = nb;
        cap *= 2;
    }
    int rc = 4;
    if (ferror(f) || !buf) {
        fprintf(stderr, "kc_p10_replay: cannot read %s\n", path);
    } else {
        const char* base = strrchr(path, '/');
        base = base ? base + 1 : path;
        size_t bl = strlen(base);
        if (bl > 5 && strcmp(base + bl - 5, ".kcp1") == 0) bl -= 5;
        char id[256];
        if (bl >= sizeof id) bl = sizeof id - 1;
        memcpy(id, base, bl);
        id[bl] = 0;
        rc = kcp_run(buf, len, id, NULL);
        if (fnv_lines && rc == 0) print_fnv(id);
    }
    free(buf);
    fclose(f);
    return rc;
}

int main(int argc, char** argv) {
    int first = 1, worst = 0, fnv_lines = 0, self = 0, self_ops = 0;
    for (; first < argc; first++) {
        if (strcmp(argv[first], "--selftest") == 0) self = 1;
        else if (strcmp(argv[first], "--selftest-ops") == 0) self_ops = 1;
        else if (strcmp(argv[first], "--fnv") == 0) fnv_lines = 1;
        else break;
    }
    if (self && selftest() != 0) return 1;
    if (self_ops && selftest_ops() != 0) return 1;
    if (first >= argc) {
        if (self || self_ops) return 0;
        fprintf(stderr, "usage: %s [--selftest] [--selftest-ops] [--fnv] <pack.kcp1>...\n", argc > 0 ? argv[0] : "kc_p10_replay");
        return 2;
    }
    for (int i = first; i < argc; i++) {
        int rc = replay_file(argv[i], fnv_lines);
        if (rc > worst) worst = rc;
    }
    return worst;
}
