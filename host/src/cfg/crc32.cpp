// SPDX-License-Identifier: GPL-3.0-only
#include "ph/cfg/crc32.h"

namespace ph::cfg {

namespace {
struct Table {
    uint32_t t[256];
    Table() {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? (c >> 1) ^ 0xEDB88320u : c >> 1;
            t[i] = c;
        }
    }
};
}  // namespace

uint32_t crc32_update(uint32_t crc, const void* data, size_t len) {
    static const Table table;  // computed at first use
    const uint8_t* p = static_cast<const uint8_t*>(data);
    uint32_t c = ~crc;
    for (size_t i = 0; i < len; ++i) c = table.t[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return ~c;
}

}  // namespace ph::cfg
