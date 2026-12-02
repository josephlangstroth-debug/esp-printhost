// SPDX-License-Identifier: GPL-3.0-only
// zlib's CRC-32 (polynomial 0xEDB88320, init and final xor 0xFFFFFFFF), the checksum of RPK1 headers and files.
#pragma once
#include <cstddef>
#include <cstdint>

namespace ph::cfg {

// crc32_update(0, p, n) equals zlib.crc32(p) and esp_rom_crc32_le(0, p, n); feed the result back in to continue over more bytes.
uint32_t crc32_update(uint32_t crc, const void* data, size_t len);

}  // namespace ph::cfg
