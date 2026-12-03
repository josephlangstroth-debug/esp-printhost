// SPDX-License-Identifier: GPL-3.0-only
// Command values and the payload decoder of contract section 3.2. Task P1.10 adds CommandEncoder to this header.
#pragma once
#include <ph/kc/dictionary.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace ph::kc {

struct CmdValue {   // one argument
    enum class K { Int, Str, Bytes } k = K::Int;
    int64_t i = 0;                // Python int (64-bit exact)
    std::string s;                // enumeration key ("PB5") for enumerated params, or text for %s
    std::vector<uint8_t> b;       // %s / %.*s / %*s buffers
    static CmdValue Int(int64_t v);
    static CmdValue Str(std::string v);
    static CmdValue Bytes(std::vector<uint8_t> v);
};

struct DecodedMsg {
    const MsgDef* def = nullptr;
    std::vector<std::pair<std::string, CmdValue>> args;   // ints masked to 32 bits for unsigned PTs, as parse does; an Output message has one argument, "#msg"
};

// One message (msgid and parameters, no frame). Returns false with *err set for an empty payload, an unknown msgid, a truncated parameter
// and bytes left over after the last parameter (msgproto.py "Extra data at end of message"). Enumerated parameters decode to their key
// ("PB5", or "?<value>" when the enumeration has none); every other parameter of an integer PT to its VLQ value (PyVlq::decode).
bool decode_payload(const Dictionary& d, const uint8_t* p, size_t n, DecodedMsg& out, std::string* err);

// Equal to MessageFormat.format_params (msgproto.py:188-194): "name k=v k=v", buffers and strings by the Python repr of bytes;
// an Output message is "#output <text>" (OutputFormat.format_params).
std::string format_text(const DecodedMsg& m);

}  // namespace ph::kc
