// SPDX-License-Identifier: GPL-3.0-only
// Task P1.6: SHA-256 (FIPS 180-4), unit prefix sha256_.
#include "../kctest.h"
#include <ph/kc/sha256.h>
#include <string>
#include <vector>

using ph::kc::Sha256;
using ph::kc::sha256_hex;

KC_TEST(sha256_known_vectors) {
    KC_CHECK_EQ(sha256_hex("", 0), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    KC_CHECK_EQ(sha256_hex("abc", 3), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const std::string two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";   // FIPS 180-4 two-block message (56 bytes)
    KC_CHECK_EQ(sha256_hex(two.data(), two.size()), "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    const std::string million(1000000, 'a');
    KC_CHECK_EQ(sha256_hex(million.data(), million.size()), "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

KC_TEST(sha256_piecewise_equals_one_shot) {
    // every length around the padding boundaries (55, 56, 63, 64, 65 bytes) is covered by the loop over 0..200
    for (size_t n = 0; n <= 200; n++) {
        std::vector<uint8_t> msg(n);
        for (size_t i = 0; i < n; i++) msg[i] = static_cast<uint8_t>(i);
        const std::string whole = sha256_hex(msg.data(), n);
        for (size_t piece : {size_t(1), size_t(7)}) {
            Sha256 s;
            for (size_t off = 0; off < n; off += piece) s.update(msg.data() + off, n - off < piece ? n - off : piece);
            uint8_t d[32];
            s.final(d);
            static const char hex[] = "0123456789abcdef";
            std::string got(64, '0');
            for (int i = 0; i < 32; i++) { got[2 * i] = hex[d[i] >> 4]; got[2 * i + 1] = hex[d[i] & 15]; }
            if (got != whole) { g_fail++; printf("FAIL %s:%d  n=%zu piece=%zu: %s != %s\n", __FILE__, __LINE__, n, piece, got.c_str(), whole.c_str()); }
            else g_pass++;
        }
    }
}

KC_TEST(sha256_byte_ramp_vectors) {   // bytes 0..n-1, digests from sha256sum (the padding boundaries 55, 56 and 64, and a four-block message)
    struct { size_t n; const char* want; } t[] = {
        {55, "463eb28e72f82e0a96c0a4cc53690c571281131f672aa229e0d45ae59b598b59"},
        {56, "da2ae4d6b36748f2a318f23e7ab1dfdf45acdc9d049bd80e59de82a60895f562"},
        {64, "fdeab9acf3710362bd2658cdc9a29e8f9c757fcf9811603a8c447cd1d9151108"},
        {200, "1901da1c9f699b48f6b2636e65cbf73abf99d0441ef67f5c540a42f7051dec6f"}};
    for (auto& c : t) {
        std::vector<uint8_t> msg(c.n);
        for (size_t i = 0; i < c.n; i++) msg[i] = static_cast<uint8_t>(i);
        KC_CHECK_EQ(sha256_hex(msg.data(), c.n), c.want);
    }
}
