// SPDX-License-Identifier: GPL-3.0-only
// PyVlq: Klipper's msgproto.py variable-length quantity codec (contract section 3.2), a line-by-line port of PT_uint32.encode and
// PT_uint32.parse (msgproto.py:41-62). The repo's own wire.cpp VLQ is 32-bit and differs for values outside the 32-bit range.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace ph::kc {

enum class PT { U32, I32, U16, I16, Byte, Str, ProgmemBuf, Buf };   // msgproto.py:37-95; Str = %s, ProgmemBuf = %.*s, Buf = %*s

struct PyVlq {
    static int max_length(PT t);   // 5, 5, 3, 3, 2, 64, 64, 64 (the PT_* classes' max_length)

    // Port of PT_uint32.encode. All integer PTs share it (the subclasses inherit encode); there is no range check, and the shifts run on the
    // full 64-bit value (>> is arithmetic), so a clock above 2^32 puts bits 28-34 into the first byte (SPEC 5.4.4).
    static void encode(std::vector<uint8_t>& out, int64_t v);
    static void encode(std::vector<uint8_t>& out, PT t, int64_t v);   // t must be an integer PT (U32 I32 U16 I16 Byte); Str types use encode_string (throws std::invalid_argument otherwise)

    // PT_string.encode: one length byte and the bytes (std::length_error above 255 bytes, where Python's append(len(v)) raises)
    static void encode_string(std::vector<uint8_t>& out, const uint8_t* p, size_t n);

    // Port of PT_uint32.parse: reads one VLQ at buf[pos], advances pos past it. Unsigned PTs return v & 0xffffffff (this masking is why decoded
    // text is lossy, F2 section 0.7); signed ones return the sign-extended value. Returns false, leaving pos and out unchanged, when the buffer
    // ends inside the quantity (or pos >= len). A value outside int64 (more than nine continuation bytes) wraps modulo 2^64, where CPython's
    // int would grow; the unsigned result is unaffected by that.
    static bool decode(const uint8_t* buf, size_t len, size_t& pos, bool is_signed, int64_t& out);
};

}  // namespace ph::kc
