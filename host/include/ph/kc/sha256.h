// SPDX-License-Identifier: GPL-3.0-only
// SHA-256 (FIPS 180-4), dependency-free (contract section 3.6). Used by the digest, the replay driver and the numerics stream hashes.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace ph::kc {

struct Sha256 {
    Sha256();
    void update(const void* data, size_t n);
    // writes the 32-byte digest; the object is not usable afterwards (construct a new one)
    void final(uint8_t out[32]);

private:
    void block(const uint8_t* p);
    uint32_t h_[8];
    uint64_t total_ = 0;      // bytes fed so far
    uint8_t buf_[64];
    size_t blen_ = 0;         // bytes waiting in buf_
};

// lowercase hex of the SHA-256 of the n bytes at data
std::string sha256_hex(const void* data, size_t n);

}  // namespace ph::kc
