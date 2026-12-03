/* SPDX-License-Identifier: GPL-3.0-only
 * Entry point of the PC build of the P10 replay driver (kc_p10_replay, x86-64 and aarch64):
 *   kc_p10_replay [--selftest] [--fnv] <pack.kcp1>...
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

static int selftest(void) {
    int (*const checks[])(void) = {check_vlq, check_clamp, check_tinypack, check_pysend, check_argfirst, check_badpack, check_sha256};
    int n = (int)(sizeof checks / sizeof checks[0]);
    for (int i = 0; i < n; i++)
        if (checks[i]() != 0) return 1;
    printf("selftest: ok (%d checks)\n", n);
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
    int first = 1, worst = 0, fnv_lines = 0, self = 0;
    for (; first < argc; first++) {
        if (strcmp(argv[first], "--selftest") == 0) self = 1;
        else if (strcmp(argv[first], "--fnv") == 0) fnv_lines = 1;
        else break;
    }
    if (self && selftest() != 0) return 1;
    if (first >= argc) {
        if (self) return 0;
        fprintf(stderr, "usage: %s [--selftest] [--fnv] <pack.kcp1>...\n", argc > 0 ? argv[0] : "kc_p10_replay");
        return 2;
    }
    for (int i = first; i < argc; i++) {
        int rc = replay_file(argv[i], fnv_lines);
        if (rc > worst) worst = rc;
    }
    return worst;
}
