/* SPDX-License-Identifier: GPL-3.0-only
 * The serialqueue/pyhelper shim of stage 2 (contract section 3.5, amendments 66 and 69). The eight vendored chelper files leave nine project
 * symbols undefined; kc_shim.c defines them with the exact vendored signatures (serialqueue.h, pyhelper.h) plus serialqueue_send and
 * serialqueue_set_clock_est, which the facade calls like Python does. A message is handed to the sink function at once (there is no wire and no
 * queue), then freed by the shim. This file and kc_shim.c are the only shim files (guard 5.11-6).
 */
#ifndef KC_SHIM_H
#define KC_SHIM_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct serialqueue;
struct command_queue;
struct queue_message;

/* is_batch_member is 1 for a message of serialqueue_send_batch or of a C-called serialqueue_send_one (min_clock already clamped) and 0 for a
 * message of serialqueue_send (unclamped clocks). qm is valid for the duration of the call only. */
typedef void (*kc_shim_sink_fn)(void *user, struct serialqueue *sq, struct command_queue *cq, const struct queue_message *qm,
                                int is_batch_member);

struct serialqueue *kc_shim_sq_new(kc_shim_sink_fn fn, void *user);   /* replaces serialqueue_alloc */
void kc_shim_sq_free(struct serialqueue *sq);
void kc_shim_reset_ids(void);                                          /* command-queue ids restart at 0 (process-global counter; PC tests only) */
uint32_t kc_shim_cq_id(const struct command_queue *cq);
void kc_shim_set_log_hook(void (*fn)(void *user, const char *line), void *user);   /* errorf text goes here (stderr when none) */
uint32_t kc_shim_error_count(void);                                    /* number of errorf calls of the process; never reset, read it as a delta */
void kc_shim_batch_boundary_hook(void (*fn)(void *user), void *user); /* after the last message of each delivered send_batch; ONE process-global slot */
uint32_t kc_shim_fastreader_count(const struct serialqueue *sq);      /* length of the fastreader list (amendment 69) */

#ifdef __cplusplus
}
#endif

#endif /* KC_SHIM_H */
