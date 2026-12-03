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

#ifdef __cplusplus
}
#endif

#endif
