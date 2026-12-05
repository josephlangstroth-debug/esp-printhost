// SPDX-License-Identifier: GPL-3.0-only
// Command values, the command encoder and the payload decoder of contract section 3.2.
#pragma once
#include <ph/kc/dictionary.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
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

// Port of msgproto.py's encoders over a Dictionary (the dictionary must outlive the encoder; a temporary is refused at compile time).
// Errors set *err (which may be null) to the text Klipper's msgproto.error carries; on any failure `out` is left empty, on success it holds the
// complete payload (msgid bytes first), replacing earlier content. Integers are int64: a Python int outside int64 (create_command text only)
// is refused with "Integer out of int64 range in: <name>", where Klipper would go on with a big integer; a buffer over 255 bytes is "Unable to encode"
// (Klipper keeps a length above 255 in its list and fails only when the list becomes bytes). Integers take no range check, as in Klipper.
class CommandEncoder {
public:
    explicit CommandEncoder(const Dictionary& d) : d_(d) {}
    CommandEncoder(Dictionary&&) = delete;

    // MessageParser.lookup_command (msgproto.py:309-318): the name must be known and msgformat identical (as given, not stripped) to the
    // dictionary's format string. Errors "Unknown command: <name>" and "Command format mismatch: <given> vs <dictionary's>". An empty or
    // blank msgformat (an IndexError in Python) gives "Unknown command: ".
    const MsgDef* lookup_command(std::string_view msgformat, std::string* err) const;

    // MessageFormat.encode (msgproto.py:171-175): one value per parameter in order, extra values are ignored as Python ignores them. A missing
    // value, or one of the wrong kind (Int for an integer PT, Bytes for a buffer PT), is "Unable to encode: <name>". An enumerated parameter
    // takes a Str key: an unknown key, and any Int, is "Unknown value '<v>' in enumeration '<enum>'".
    bool encode(const MsgDef& m, const std::vector<CmdValue>& positional, std::vector<uint8_t>& out, std::string* err) const;

    // MessageFormat.encode_by_name (:176-180) for the message `name` ("Unknown command: <name>" when there is none): values are looked up by
    // parameter name, a later pair of one name wins, names the message does not have are ignored, a missing one is "Unable to encode".
    bool encode_by_name(std::string_view name, const std::vector<std::pair<std::string, CmdValue>>& named, std::vector<uint8_t>& out, std::string* err) const;

    // MessageParser.create_command (:324-355) on "name k=v k=v ...". The text is split as str.split() does (ASCII whitespace and \x1c-\x1f; no
    // Unicode spaces). The empty text gives an empty output and true. Values: an integer parameter is int(value, 0) (decimal, 0x 0o 0b, sign,
    // single underscores between digits, no leading zeros unless the value is zero); an enumerated parameter is its key; a buffer parameter
    // (%s %.*s %*s) is _parse_buffer: the text as ONE integer int(value, 16) written big-endian as len(value)//2 bytes (a prefix, sign and
    // underscores count in the length; the empty text is no bytes). Errors in Klipper's order: "Unknown command: <name>", then
    // "Unable to extract params from: <name>" (an argument without '=', an unknown name, an unreadable value), then the encode errors above.
    bool create_command(std::string_view text, std::vector<uint8_t>& out, std::string* err) const;

private:
    const Dictionary& d_;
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
