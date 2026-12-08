// SPDX-License-Identifier: GPL-3.0-only
#include <ph/kc/pyvlq.h>
#include <stdexcept>

namespace ph::kc {

int PyVlq::max_length(PT t) {
    switch (t) {
        case PT::U32: case PT::I32: return 5;
        case PT::U16: case PT::I16: return 3;
        case PT::Byte: return 2;
        case PT::Str: case PT::ProgmemBuf: case PT::Buf: return 64;
    }
    return 0;
}

// msgproto.py:41-50, the five range tests and shifts on the full int64_t, in Klipper's order
void PyVlq::encode(std::vector<uint8_t>& out, int64_t v) {
    if (v >= 0xc000000 || v < -0x4000000) out.push_back(static_cast<uint8_t>(((v >> 28) & 0x7f) | 0x80));
    if (v >= 0x180000 || v < -0x80000)    out.push_back(static_cast<uint8_t>(((v >> 21) & 0x7f) | 0x80));
    if (v >= 0x3000 || v < -0x1000)       out.push_back(static_cast<uint8_t>(((v >> 14) & 0x7f) | 0x80));
    if (v >= 0x60 || v < -0x20)           out.push_back(static_cast<uint8_t>(((v >> 7) & 0x7f) | 0x80));
    out.push_back(static_cast<uint8_t>(v & 0x7f));
}

void PyVlq::encode(std::vector<uint8_t>& out, PT t, int64_t v) {
    switch (t) {
        case PT::U32: case PT::I32: case PT::U16: case PT::I16: case PT::Byte: encode(out, v); return;
        default: throw std::invalid_argument("PyVlq::encode: not an integer PT (use encode_string)");
    }
}

void PyVlq::encode_string(std::vector<uint8_t>& out, const uint8_t* p, size_t n) {
    if (n > 255) throw std::length_error("PyVlq::encode_string: a length byte holds at most 255");   // Python raises ValueError from append(len(v))
    out.push_back(static_cast<uint8_t>(n));
    out.insert(out.end(), p, p + n);
}

// msgproto.py:51-62. The accumulation runs on uint64_t (shifting a negative int64_t is not portable); only the final cast reinterprets it.
bool PyVlq::decode(const uint8_t* buf, size_t len, size_t& pos, bool is_signed, int64_t& out) {
    size_t p = pos;
    if (p >= len) return false;
    uint8_t c = buf[p++];
    uint64_t v = c & 0x7f;
    if ((c & 0x60) == 0x60) v |= ~uint64_t(0x1f);      // v |= -0x20
    while (c & 0x80) {
        if (p >= len) return false;
        c = buf[p++];
        v = (v << 7) | (c & 0x7f);
    }
    if (!is_signed) v &= 0xffffffffu;
    out = static_cast<int64_t>(v);
    pos = p;
    return true;
}

}  // namespace ph::kc
