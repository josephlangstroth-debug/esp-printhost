/* SPDX-License-Identifier: GPL-3.0-only
 * P10 replay driver, shared by the PC build (kc_p10_replay, x86-64 and aarch64) and the ESP32-S3 image.
 * Plain C, no libc beyond string.h in the parts declared here, so it builds unchanged for Xtensa.
 * Contract: docs/superpowers/plans/2026-12-02-stage2-plan1-contract.md sections 2.2, 4.8, 4.9. */
#ifndef KCP_DRIVER_CORE_H
#define KCP_DRIVER_CORE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* SHA-256 (FIPS 180-4), streaming; used for D_pay, D_full, D_batch and D_ret. */
typedef struct {
    uint32_t h[8];
    uint64_t nbytes;   /* total bytes fed so far */
    uint8_t buf[64];
    uint32_t nbuf;     /* bytes pending in buf, < 64 */
} kcp_sha256_t;

void kcp_sha256_init(kcp_sha256_t* c);
void kcp_sha256_update(kcp_sha256_t* c, const void* data, size_t len);
void kcp_sha256_final(kcp_sha256_t* c, uint8_t out[32]);   /* c is unusable until kcp_sha256_init again */
void kcp_sha256_hex(const uint8_t digest[32], char out[65]);   /* lower-case hex, NUL terminated */

/* Soft-double operation classes counted by the chip build (-Wl,--wrap of the libgcc entry points). */
enum {
    KO_ADD, KO_SUB, KO_MUL, KO_DIV, KO_NEG,
    KO_EQ, KO_NE, KO_LT, KO_LE, KO_GT, KO_GE, KO_UNORD,
    KO_I2D, KO_U2D, KO_LL2D, KO_ULL2D,
    KO_D2I, KO_D2LL, KO_D2ULL, KO_D2U,
    KCP_NOPS   /* 20 */
};

struct queue_message;
struct serialqueue;
struct stepcompress;
struct trapq;

/* Chip hooks of the replay: NULL on the PC. ops_read copies the 20 soft-double counters (KO_*) into out; kcp_run calls it before and
 * after every itersolve_generate_steps row. */
typedef struct {
    void (*ops_read)(uint64_t out[KCP_NOPS]);
} kcp_hooks_t;

/* wrap_counters.c (the ESP32-S3 image only): copies the 20 soft-double counters (KO_*, counted by the --wrap functions) into out. */
void kcp_ops_read(uint64_t out[KCP_NOPS]);

/* Replay one KCP1 pack (contract 4.9; scenario id = file name without .kcp1) and print, per case, the digest line of contract 4.8
 * (all three digests) and the rets line, then "errorf scenario=<id> count=<n>" if errorf was called.
 * Returns 0 ok, 1 errorf was called, 3 a row outside the replay set (opcodes 7, 21, 35), 4 malformed pack (bad magic or version,
 * truncated record, trailing bytes, handle ordinal >= 64, past the next unused ordinal of its kind or already freed, unknown opcode,
 * array longer than 64). A handle ordinal equal to the next unused one that appears as an argument is a handle first seen as an
 * argument (contract 4.1): the driver creates a default object of its kind for it. */
int kcp_run(const uint8_t* pack, size_t len, const char* scenario, const kcp_hooks_t* hooks);

/* Klipper's VLQ integer (msgblock encode_int): bytes used, 0 on error (empty or truncated input, more than 5 bytes). */
int kcp_vlq_decode(const uint8_t* p, size_t n, int32_t* out);

/* Handle ordinal i of kind stepcompress in the last kcp_run (its last case); NULL past the end or for a freed handle. */
struct stepcompress* kcp_last_sc(unsigned i);

/* Selftest hook of the trapq head-sentinel guard (contract amendment 85; see driver_core.c). Every trapq the replay allocates (opcode 30 and a
 * handle first seen as an argument) is made by alloc_fn (NULL: trapq_alloc), gets a calloc'd all-zero struct move linked in front of its head
 * sentinel when guard is nonzero, and is released by free_fn (NULL: trapq_free; the guard is unlinked first). kcp_test_trapq_hooks(NULL, NULL, 1)
 * is the production behaviour and what every real run uses. The selftest of pc_main.c passes an allocator that puts a struct move full of NaN in
 * front of the trapq, with and without the guard. */
void kcp_test_trapq_hooks(struct trapq* (*alloc_fn)(void), void (*free_fn)(struct trapq*), int guard);

/* alloc, start with reason 1, stop of a trdispatch; prints "trdispatch probe ok", returns 0. */
int kcp_trdispatch_probe(void);

/* p10_shim.c: the eleven symbols of contract 3.5 plus the driver's hooks into them. */
void kcp_shim_set_batch_cb(void (*cb)(void*, const struct queue_message*), void* user);   /* per batch member, after the clamp */
void kcp_shim_set_batch_end_cb(void (*cb)(void*), void* user);   /* once after a batch that delivered at least one byte */
struct serialqueue* kcp_shim_sq_new(void);   /* serialqueue_alloc of the replay: the real one is not vendored */
void kcp_shim_sq_free(struct serialqueue* sq);
void kcp_shim_reset(void);               /* errorf and serialqueue_send counters and command-queue ids to 0 */
uint32_t kcp_shim_error_count(void);     /* calls of errorf and report_errno */
uint32_t kcp_shim_pysends(void);         /* calls of serialqueue_send (opcode 5 rows) */

#ifdef __cplusplus
}
#endif

#endif
