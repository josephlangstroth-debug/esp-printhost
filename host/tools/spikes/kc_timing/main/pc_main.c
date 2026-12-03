/* SPDX-License-Identifier: GPL-3.0-only
 * Entry point of the PC build of the P10 replay driver (kc_p10_replay, x86-64 and aarch64).
 * This task: --selftest only. Later tasks add the replay itself. */
#include <stdio.h>
#include <string.h>

#include "driver_core.h"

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
    int checks = 0;
    if (check_sha256() != 0) return 1;
    checks++;
    printf("selftest: ok (%d checks)\n", checks);
    return 0;
}

int main(int argc, char** argv) {
    if (argc == 2 && strcmp(argv[1], "--selftest") == 0) return selftest();
    fprintf(stderr, "usage: %s --selftest\n", argc > 0 ? argv[0] : "kc_p10_replay");
    return 2;
}
