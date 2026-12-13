/* SPDX-License-Identifier: GPL-3.0-only
 * The serialqueue/pyhelper shim of stage 2 (contract section 3.5): see kc_shim.h. Semantics copied from serialqueue.c:733-837 of Klipper
 * 2817b348 and pyhelper.c (errorf, report_errno), with the wire and the queues taken out: every message goes to the sink function at once.
 *
 * Ownership: serialqueue_send_batch and serialqueue_send_one take over the messages they are given (as the real ones do) and free them,
 * delivered or not (a batch of total length 0 is dropped without delivery; the real code leaks it).
 */
#include <errno.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "kc_shim.h"
#include "list.h"
#include "msgblock.h"
#include "pyhelper.h"
#include "serialqueue.h"

struct command_queue {
    uint32_t id;
};

struct serialqueue {
    kc_shim_sink_fn fn;
    void *user;
    struct clock_estimate ce;
    struct list_head fastreaders;
};

static uint32_t next_cq_id;
static uint32_t error_count;
static void (*log_hook)(void *user, const char *line);
static void *log_user;
static void (*boundary_hook)(void *user);
static void *boundary_user;

/****************************************************************
 * pyhelper
 ****************************************************************/

void
errorf(const char *fmt, ...)
{
    char buf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    error_count++;
    if (log_hook)
        log_hook(log_user, buf);
    else
        fprintf(stderr, "%s\n", buf);
}

void
report_errno(char *where, int rc)
{
    int e = errno;
    errorf("Got error %d in %s: (%d)%s", rc, where, e, strerror(e));
}

void
kc_shim_set_log_hook(void (*fn)(void *user, const char *line), void *user)
{
    log_hook = fn;
    log_user = user;
}

uint32_t
kc_shim_error_count(void)
{
    return error_count;
}

/****************************************************************
 * serialqueue
 ****************************************************************/

struct serialqueue *
kc_shim_sq_new(kc_shim_sink_fn fn, void *user)
{
    struct serialqueue *sq = malloc(sizeof(*sq));
    memset(sq, 0, sizeof(*sq));
    sq->fn = fn;
    sq->user = user;
    list_init(&sq->fastreaders);
    return sq;
}

void
kc_shim_sq_free(struct serialqueue *sq)
{
    free(sq);
}

void
kc_shim_reset_ids(void)
{
    next_cq_id = 0;
}

uint32_t
kc_shim_cq_id(const struct command_queue *cq)
{
    return cq->id;
}

void
kc_shim_batch_boundary_hook(void (*fn)(void *user), void *user)
{
    boundary_hook = fn;
    boundary_user = user;
}

struct command_queue *
serialqueue_alloc_commandqueue(void)
{
    struct command_queue *cq = malloc(sizeof(*cq));
    cq->id = next_cq_id++;
    return cq;
}

// A shim queue is never non-empty (a message goes to the sink as soon as it is given), so the "Memory leak" report of serialqueue.c
// cannot occur.
void
serialqueue_free_commandqueue(struct command_queue *cq)
{
    free(cq);
}

void
serialqueue_add_fastreader(struct serialqueue *sq, struct fastreader *fr)
{
    list_add_tail(&fr->node, &sq->fastreaders);
}

// Removing a reader that is not on the list is a no-op (the real code would corrupt the list)
void
serialqueue_rm_fastreader(struct serialqueue *sq, struct fastreader *fr)
{
    struct fastreader *p;
    list_for_each_entry(p, &sq->fastreaders, node) {
        if (p == fr) {
            list_del(&fr->node);
            return;
        }
    }
}

uint32_t
kc_shim_fastreader_count(const struct serialqueue *sq)
{
    uint32_t n = 0;
    const struct list_node *node;
    for (node = sq->fastreaders.root.next; node != &sq->fastreaders.root; node = node->next)
        n++;
    return n;
}

void
serialqueue_set_clock_est(struct serialqueue *sq, double est_freq, double conv_time, uint64_t conv_clock, uint64_t last_clock)
{
    sq->ce.est_freq = est_freq;
    sq->ce.conv_time = conv_time;
    sq->ce.conv_clock = conv_clock;
    sq->ce.last_clock = last_clock;
}

void
serialqueue_get_clock_est(struct serialqueue *sq, struct clock_estimate *ce)
{
    *ce = sq->ce;
}

// serialqueue.c:733-805 minus the queues: clamp min_clock, return without delivery if no message has any bytes, else deliver in list order
void
serialqueue_send_batch(struct serialqueue *sq, struct command_queue *cq, struct list_head *msgs)
{
    int len = 0;
    struct queue_message *qm;
    list_for_each_entry(qm, msgs, node) {
        if (qm->min_clock + (1LL << 31) < qm->req_clock && qm->req_clock != BACKGROUND_PRIORITY_CLOCK)
            qm->min_clock = qm->req_clock - (1LL << 31);
        len += qm->len;
    }
    if (len) {
        list_for_each_entry(qm, msgs, node)
            sq->fn(sq->user, sq, cq, qm, 1);
        if (boundary_hook)
            boundary_hook(boundary_user);
    }
    message_queue_free(msgs);
}

void
serialqueue_send_one(struct serialqueue *sq, struct command_queue *cq, struct queue_message *qm)
{
    struct list_head msgs;
    list_init(&msgs);
    list_add_tail(&qm->node, &msgs);
    serialqueue_send_batch(sq, cq, &msgs);
}

// The Python entry point. The real serialqueue_send is message_fill plus serialqueue_send_one (serialqueue.c:827-836 of the pinned Klipper), so
// the real library clamps a Python send through serialqueue_send_batch (:779-790) like every other message. This shim deliberately does not: it
// hands the sink the min_clock and req_clock of the call BEFORE the clamp and makes no boundary callback (the call is not a batch member),
// because the reference M record takes them from the pre-clamp tape row (contract amendment 31). The sink of the real-time core must apply the
// clamp itself when it schedules the message: min_clock = req_clock - 2^31 when min_clock + 2^31 < req_clock and req_clock is not
// BACKGROUND_PRIORITY_CLOCK. The immediate, unclamped delivery of every Python send is a property of the replay, not of Klipper.
void
serialqueue_send(struct serialqueue *sq, struct command_queue *cq, uint8_t *msg, int len, uint64_t min_clock, uint64_t req_clock,
                 uint64_t notify_id)
{
    struct queue_message *qm = message_fill(msg, len);
    qm->min_clock = min_clock;
    qm->req_clock = req_clock;
    qm->notify_id = notify_id;
    sq->fn(sq->user, sq, cq, qm, 0);
    message_free(qm);
}
