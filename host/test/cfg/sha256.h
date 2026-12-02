// SPDX-License-Identifier: GPL-3.0-only
// A small SHA-256 (FIPS 180-4) for the test kit: pack images and the fuzz manifests compare against hashlib.sha256.
#pragma once
#include <string>
#include <string_view>

namespace cfgt {

std::string sha256(std::string_view data);      // the 32 raw bytes
std::string sha256_hex(std::string_view data);  // 64 lower-case hex digits

}  // namespace cfgt
