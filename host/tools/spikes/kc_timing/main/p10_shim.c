/* SPDX-License-Identifier: GPL-3.0-only
 * P10 serialqueue shim: the eleven symbols the vendored step code leaves undefined (contract 3.5), for the replay driver on x86-64,
 * aarch64 and the ESP32-S3. Semantics copied from K/chelper/serialqueue.c:733-837; no threads, no locks, messages go straight to
 * the driver's callbacks. The same source builds for the chip, so no libc beyond stdio, stdlib and string. */
#include <stddef.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver_core.h"
#include "list.h"        /* list_head */
#include "msgblock.h"    /* struct queue_message, struct clock_estimate, message_* */
#include "pyhelper.h"    /* errorf, report_errno */
#include "serialqueue.h" /* BACKGROUND_PRIORITY_CLOCK, struct fastreader */

/* the real struct serialqueue and command_queue are private to serialqueue.c; these are all the vendored code and the driver use */
struct serialqueue {
    struct clock_estimate ce;
    struct list_head fastreaders;
};

struct command_queue {
    uint32_t id;
};

static void (*g_batch_cb)(void*, const struct queue_message*);
static void* g_batch_user;
static void (*g_batch_end_cb)(void*);
static void* g_batch_end_user;
static uint32_t g_errors;
static uint32_t g_pysends;
static uint32_t g_cq_ids;

void kcp_shim_set_batch_cb(void (*cb)(void*, const struct queue_message*), void* user) {
    g_batch_cb = cb;
    g_batch_user = user;
}

void kcp_shim_set_batch_end_cb(void (*cb)(void*), void* user) {
    g_batch_end_cb = cb;
    g_batch_end_user = user;
}

void kcp_shim_reset(void) {
    g_errors = 0;
    g_pysends = 0;
    g_cq_ids = 0;
}

uint32_t kcp_shim_error_count(void) { return g_errors; }

uint32_t kcp_shim_pysends(void) { return g_pysends; }

struct serialqueue* kcp_shim_sq_new(void) {
    struct serialqueue* sq = malloc(sizeof(*sq));
    if (!sq) return NULL;
    memset(sq, 0, sizeof(*sq));
    list_init(&sq->fastreaders);
    return sq;
}

void kcp_shim_sq_free(struct serialqueue* sq) { free(sq); }

void errorf(const char* fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    g_errors++;
    printf("errorf: %s\n", buf);
}

void report_errno(char* where, int rc) {
    g_errors++;
    printf("errorf: report_errno %s rc=%d\n", where, rc);
}

struct command_queue* serialqueue_alloc_commandqueue(void) {
    struct command_queue* cq = malloc(sizeof(*cq));
    if (!cq) return NULL;
    cq->id = g_cq_ids++;
    return cq;
}

void serialqueue_free_commandqueue(struct command_queue* cq) { free(cq); }

void serialqueue_add_fastreader(struct serialqueue* sq, struct fastreader* fr) { list_add_tail(&fr->node, &sq->fastreaders); }

void serialqueue_rm_fastreader(struct serialqueue* sq, struct fastreader* fr) {
    (void)sq;
    list_del(&fr->node);
}

void serialqueue_get_clock_est(struct serialqueue* sq, struct clock_estimate* ce) { *ce = sq->ce; }

void serialqueue_set_clock_est(struct serialqueue* sq, double est_freq, double conv_time, uint64_t conv_clock, uint64_t last_clock) {
    sq->ce.est_freq = est_freq;
    sq->ce.conv_time = conv_time;
    sq->ce.conv_clock = conv_clock;
    sq->ce.last_clock = last_clock;
}

/* serialqueue.c:779-807: clamp min_clock, return at once if the summed length is 0 (no callback, so an empty flush adds no 0xFF),
 * else deliver in list order and free. The messages of an empty batch are freed here (the real code leaves them on the list). */
void serialqueue_send_batch(struct serialqueue* sq, struct command_queue* cq, struct list_head* msgs) {
    (void)sq;
    (void)cq;
    int len = 0;
    struct queue_message* qm;
    list_for_each_entry(qm, msgs, node) {
        if (qm->min_clock + (1LL << 31) < qm->req_clock && qm->req_clock != BACKGROUND_PRIORITY_CLOCK)
            qm->min_clock = qm->req_clock - (1LL << 31);
        len += qm->len;
    }
    if (!len) {
        message_queue_free(msgs);
        return;
    }
    while (!list_empty(msgs)) {
        qm = list_first_entry(msgs, struct queue_message, node);
        list_del(&qm->node);
        if (g_batch_cb) g_batch_cb(g_batch_user, qm);
        message_free(qm);
    }
    if (g_batch_end_cb) g_batch_end_cb(g_batch_end_user);
}

/* serialqueue.c:814-822: a one-element batch (clamp, callback, batch end) */
void serialqueue_send_one(struct serialqueue* sq, struct command_queue* cq, struct queue_message* qm) {
    struct list_head msgs;
    list_init(&msgs);
    list_add_tail(&qm->node, &msgs);
    serialqueue_send_batch(sq, cq, &msgs);
}

/* An opcode-5 row, as Python's serialqueue_send runs it: unclamped clocks (contract amendments 31 and 47). The message is built,
 * counted and freed; it reaches no callback, so it is never hashed. */
void serialqueue_send(struct serialqueue* sq, struct command_queue* cq, uint8_t* msg, int len, uint64_t min_clock, uint64_t req_clock,
                      uint64_t notify_id) {
    (void)sq;
    (void)cq;
    struct queue_message* qm = message_fill(msg, len);
    qm->min_clock = min_clock;
    qm->req_clock = req_clock;
    qm->notify_id = notify_id;
    g_pysends++;
    message_free(qm);
}
