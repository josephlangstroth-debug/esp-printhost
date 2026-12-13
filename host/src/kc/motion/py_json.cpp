// SPDX-License-Identifier: GPL-3.0-only
// py_json (contract 4.18): json.loads as CPython 3.12's C scanner (Modules/_json.c, used by json.decoder) parses a str, and json.dumps with its
// defaults as json.encoder writes it. See py_json.h.
#include "py_json.h"
#include <ph/gcode_rt/py_num.h>
#include <ph/kc/errors.h>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

namespace ph::kc {

namespace {

// json.JSONDecodeError carries "<msg>: line <l> column <c> (char <pos>)"; here the reason keeps CPython's message and the char position.
[[noreturn]] void json_fail(const char* reason, size_t pos) {
    throw KcError(std::string("json: ") + reason + " (char " + std::to_string(pos) + ")");
}

// The nesting cap of loads and dumps: CPython's _json wraps each '[' and '{' in _Py_EnterRecursiveCall and raises RecursionError past its limit, which
// gcode.py's bare except turns into 'Internal error on command'; the 33rd level of a text here (the 35th of a dumped tree) is a KcError (no CommandError)
// and takes the same path in gcode_loop.
// Deviation (Changes 158): CPython 3.12 accepts depths 33 to about 9,990; kc stops at 32 (the cap of json_mini.cpp and chan_m.cpp) to bound the fiber stack.
constexpr int kMaxNesting = 32;
// The writer's cap is 2 levels higher, so that every tree loads accepted is dumped as before: list_objects (exclude_object.py:290-295) writes a parsed
// POLYGON or CENTER inside objects (a list) > object (a dict). The only other dump, BED_MESH_MAP's mesh_map_output, is 3 levels deep.
constexpr int kMaxDumpNesting = kMaxNesting + 2;

bool is_digit(char c) { return c >= '0' && c <= '9'; }

// UTF-8 of one code point; a lone surrogate (which a Python str can hold) is written as its three-byte form
void put_utf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xc0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3f));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xe0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3f));
        out += static_cast<char>(0x80 | (cp & 0x3f));
    } else {
        out += static_cast<char>(0xf0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3f));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3f));
        out += static_cast<char>(0x80 | (cp & 0x3f));
    }
}

// One recursive-descent parser over an index into the text, at most kMaxNesting arrays and objects deep. Whitespace between tokens is " \t\n\r"
// (IS_WHITESPACE of _json.c).
class Parser {
public:
    explicit Parser(std::string_view s) : s_(s) {}

    // json.loads(s): JSONDecoder.decode skips leading whitespace, scans one value, skips trailing whitespace and rejects anything left
    StatusVal document() {
        if (s_.substr(0, 3) == "\xef\xbb\xbf") json_fail("Unexpected UTF-8 BOM (decode using utf-8-sig)", 0);
        skip_ws();
        StatusVal v = value();
        skip_ws();
        if (i_ != s_.size()) json_fail("Extra data", i_);
        return v;
    }

private:
    std::string_view s_;
    size_t i_ = 0;
    int depth_ = 0;   // the arrays and objects open around the scan

    // a '[' or '{' at i_ opens one more level; the 33rd is the cap's error (kMaxNesting)
    void enter() {
        if (depth_ == kMaxNesting) json_fail("maximum nesting depth exceeded", i_);
        depth_++;
    }
    StatusVal leave(StatusVal v) {
        depth_--;
        return v;
    }

    bool at(char c) const { return i_ < s_.size() && s_[i_] == c; }
    bool starts(std::string_view w) const { return s_.substr(i_, w.size()) == w; }
    void skip_ws() {
        while (i_ < s_.size() && (s_[i_] == ' ' || s_[i_] == '\t' || s_[i_] == '\n' || s_[i_] == '\r')) i_++;
    }

    // scan_once_unicode: the first character picks the token; a constant that does not match falls through to the number scan, which then fails
    StatusVal value() {
        if (i_ >= s_.size()) json_fail("Expecting value", i_);
        switch (s_[i_]) {
        case '"': return StatusVal::str(string());
        case '{': enter(); return leave(object());
        case '[': enter(); return leave(array());
        case 'n': if (starts("null")) { i_ += 4; return StatusVal::none(); } break;
        case 't': if (starts("true")) { i_ += 4; return StatusVal::boolean(true); } break;
        case 'f': if (starts("false")) { i_ += 5; return StatusVal::boolean(false); } break;
        case 'N': if (starts("NaN")) { i_ += 3; return StatusVal::real(std::numeric_limits<double>::quiet_NaN()); } break;
        case 'I': if (starts("Infinity")) { i_ += 8; return StatusVal::real(std::numeric_limits<double>::infinity()); } break;
        case '-': if (starts("-Infinity")) { i_ += 9; return StatusVal::real(-std::numeric_limits<double>::infinity()); } break;
        default: break;
        }
        return number();
    }

    // _match_number_unicode: -?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][-+]?[0-9]+)? ; a '.' or an exponent without digits after it is not part of the token.
    // An integer token is int(token) (int64 here; a longer one is an error), any other a Python real: the correctly rounded strtod value of the token.
    StatusVal number() {
        const size_t start = i_;
        const size_t n = s_.size();
        if (at('-')) i_++;
        if (at('0')) {
            i_++;
        } else if (i_ < n && s_[i_] >= '1' && s_[i_] <= '9') {
            while (i_ < n && is_digit(s_[i_])) i_++;
        } else {
            json_fail("Expecting value", start);
        }
        bool is_real = false;
        if (i_ + 1 < n && s_[i_] == '.' && is_digit(s_[i_ + 1])) {
            i_ += 2;
            while (i_ < n && is_digit(s_[i_])) i_++;
            is_real = true;
        }
        if (i_ < n && (s_[i_] == 'e' || s_[i_] == 'E')) {
            const size_t e_start = i_;
            i_++;
            if (at('+') || at('-')) i_++;
            if (i_ < n && is_digit(s_[i_])) {
                while (i_ < n && is_digit(s_[i_])) i_++;
                is_real = true;
            } else {
                i_ = e_start;
            }
        }
        const std::string tok(s_.substr(start, i_ - start));
        if (is_real) return StatusVal::real(std::strtod(tok.c_str(), nullptr));
        const bool neg = tok[0] == '-';
        const uint64_t limit = neg ? (uint64_t(1) << 63) : uint64_t(std::numeric_limits<int64_t>::max());
        uint64_t acc = 0;
        for (size_t k = neg ? 1 : 0; k < tok.size(); k++) {
            const uint64_t d = static_cast<uint64_t>(tok[k] - '0');
            if (acc > (limit - d) / 10) json_fail("integer out of int64 range", start);
            acc = acc * 10 + d;
        }
        if (!neg) return StatusVal::integer(static_cast<int64_t>(acc));
        if (acc == (uint64_t(1) << 63)) return StatusVal::integer(std::numeric_limits<int64_t>::min());
        return StatusVal::integer(-static_cast<int64_t>(acc));
    }

    // four hex digits at p (strict: _json.c accepts only [0-9a-fA-F]); a bad digit is "Invalid \uXXXX escape" at err_pos
    uint32_t hex4(size_t p, size_t err_pos) const {
        uint32_t v = 0;
        for (size_t k = p; k < p + 4; k++) {
            const char c = s_[k];
            uint32_t d;
            if (c >= '0' && c <= '9') d = static_cast<uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') d = static_cast<uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') d = static_cast<uint32_t>(c - 'A' + 10);
            else json_fail("Invalid \\uXXXX escape", err_pos);
            v = (v << 4) | d;
        }
        return v;
    }

    // scanstring_unicode with strict=True: a raw character below 0x20 is an error; the escapes are \" \\ \/ \b \f \n \r \t \uXXXX, and a high
    // surrogate escape followed at once by a low surrogate escape is one code point; the result is UTF-8
    std::string string() {
        const size_t begin = i_;
        const size_t n = s_.size();
        i_++;
        std::string out;
        for (;;) {
            if (i_ >= n) json_fail("Unterminated string starting at", begin);
            const char c = s_[i_];
            if (c == '"') { i_++; return out; }
            if (c != '\\') {
                if (static_cast<unsigned char>(c) < 0x20) json_fail("Invalid control character at", i_);
                out += c;
                i_++;
                continue;
            }
            i_++;
            if (i_ >= n) json_fail("Unterminated string starting at", begin);
            switch (s_[i_]) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                size_t end = i_ + 5;   // past the four hex digits
                if (end >= n) json_fail("Invalid \\uXXXX escape", i_ - 1);
                uint32_t cp = hex4(i_ + 1, i_ - 1);
                if (cp >= 0xd800 && cp <= 0xdbff && end + 6 < n && s_[end] == '\\' && s_[end + 1] == 'u') {
                    const uint32_t c2 = hex4(end + 2, end);
                    if (c2 >= 0xdc00 && c2 <= 0xdfff) {
                        cp = 0x10000 + (((cp - 0xd800) << 10) | (c2 - 0xdc00));
                        end += 6;
                    }
                }
                put_utf8(out, cp);
                i_ = end;
                continue;
            }
            default: json_fail("Invalid \\escape", i_ - 1);
            }
            i_++;
        }
    }

    // _parse_object_unicode: pairs in text order; a repeated key keeps its first place and takes the last value (dict(pairs); StatusVal::set)
    StatusVal object() {
        i_++;
        StatusVal d = StatusVal::dict();
        skip_ws();
        if (at('}')) { i_++; return d; }
        for (;;) {
            if (!at('"')) json_fail("Expecting property name enclosed in double quotes", i_);
            std::string key = string();
            skip_ws();
            if (!at(':')) json_fail("Expecting ':' delimiter", i_);
            i_++;
            skip_ws();
            StatusVal v = value();
            d.set(std::move(key), std::move(v));
            skip_ws();
            if (at('}')) { i_++; return d; }
            if (!at(',')) json_fail("Expecting ',' delimiter", i_);
            i_++;
            skip_ws();
        }
    }

    // _parse_array_unicode
    StatusVal array() {
        i_++;
        StatusVal l = StatusVal::list();
        skip_ws();
        if (at(']')) { i_++; return l; }
        for (;;) {
            l.push(value());
            skip_ws();
            if (at(']')) { i_++; return l; }
            if (!at(',')) json_fail("Expecting ',' delimiter", i_);
            i_++;
            skip_ws();
        }
    }
};

// json.dumps(obj) with every default (Lib/json/encoder.py; the C encoder of _json.c writes the same text): item separator ", ", key separator ": ",
// ensure_ascii, no sort_keys, allow_nan. One recursive writer appends to one string, at most kMaxDumpNesting lists and dicts deep (the C encoder's
// _Py_EnterRecursiveCall; the 35th level is a KcError, Changes 158).
class Writer {
public:
    std::string out;

    void value(const StatusVal& v) {
        switch (v.kind()) {
        case StatusVal::Kind::None: out += "null"; return;
        case StatusVal::Kind::Bool: out += v.as_bool() ? "true" : "false"; return;
        case StatusVal::Kind::Int: out += std::to_string(v.as_int()); return;   // int.__repr__
        case StatusVal::Kind::Float: real(v.as_real()); return;
        case StatusVal::Kind::Str: string(v.as_str()); return;
        case StatusVal::Kind::List: {   // a Coord is a List too: a tuple subclass is written as an array
            enter();
            out += '[';
            bool first = true;
            for (const StatusVal& e : v.items()) {
                if (!first) out += ", ";
                first = false;
                value(e);
            }
            out += ']';
            depth_--;
            return;
        }
        case StatusVal::Kind::Dict: {   // insertion order
            enter();
            out += '{';
            bool first = true;
            for (const auto& kv : v.entries()) {
                if (!first) out += ", ";
                first = false;
                string(kv.first);
                out += ": ";
                value(kv.second);
            }
            out += '}';
            depth_--;
            return;
        }
        }
    }

private:
    int depth_ = 0;   // the lists and dicts open around the value being written

    void enter() {
        if (depth_ == kMaxDumpNesting) throw KcError("json: maximum nesting depth exceeded");
        depth_++;
    }

    // json.encoder floatstr: NaN, Infinity, -Infinity for the non-finite values, the repr of the Python real (py_float_repr) for the others
    void real(double d) {
        if (std::isnan(d)) out += "NaN";
        else if (std::isinf(d)) out += d < 0 ? "-Infinity" : "Infinity";
        else out += ph::gc::py_float_repr(d);
    }

    void put_u(uint32_t unit) {   // \uxxxx, lower-case hex, one UTF-16 unit
        static const char hex[] = "0123456789abcdef";
        out += "\\u";
        for (int sh = 12; sh >= 0; sh -= 4) out += hex[(unit >> sh) & 0xf];
    }

    // py_encode_basestring_ascii: '"' and '\' and the five short escapes \n \r \t \b \f by name, ' ' through '~' literal, every other code point as
    // \u00XX or \uXXXX (DEL included), one above U+FFFF as its surrogate pair. The string is UTF-8; a surrogate in its three-byte form (a lone one that
    // py_json_loads kept) is that code point, as the Python str holds it; a malformed or truncated sequence is U+FFFD and consumes one byte.
    void string(std::string_view s) {
        out += '"';
        for (size_t i = 0; i < s.size();) {
            const uint32_t cp = next_cp(s, i);
            switch (cp) {
            case '"': out += "\\\""; continue;
            case '\\': out += "\\\\"; continue;
            case '\n': out += "\\n"; continue;
            case '\r': out += "\\r"; continue;
            case '\t': out += "\\t"; continue;
            case '\b': out += "\\b"; continue;
            case '\f': out += "\\f"; continue;
            default: break;
            }
            if (cp >= 0x20 && cp <= 0x7e) {
                out += static_cast<char>(cp);
            } else if (cp < 0x10000) {
                put_u(cp);
            } else {
                const uint32_t w = cp - 0x10000;
                put_u(0xd800 + (w >> 10));
                put_u(0xdc00 + (w & 0x3ff));
            }
        }
        out += '"';
    }

    static uint32_t next_cp(std::string_view s, size_t& i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        size_t len = 0;
        uint32_t cp = 0, min = 0;
        if (c < 0x80) { i++; return c; }
        if ((c & 0xe0) == 0xc0) { len = 2; cp = c & 0x1f; min = 0x80; }
        else if ((c & 0xf0) == 0xe0) { len = 3; cp = c & 0x0f; min = 0x800; }
        else if ((c & 0xf8) == 0xf0) { len = 4; cp = c & 0x07; min = 0x10000; }
        else { i++; return 0xfffd; }
        if (i + len > s.size()) { i++; return 0xfffd; }
        for (size_t k = 1; k < len; k++) {
            const unsigned char cc = static_cast<unsigned char>(s[i + k]);
            if ((cc & 0xc0) != 0x80) { i++; return 0xfffd; }
            cp = (cp << 6) | (cc & 0x3f);
        }
        if (cp < min || cp > 0x10ffff) { i++; return 0xfffd; }
        i += len;
        return cp;
    }
};

}  // namespace

StatusVal py_json_loads(std::string_view text) { return Parser(text).document(); }

std::string py_json_dumps(const StatusVal& v) {
    Writer w;
    w.value(v);
    return std::move(w.out);
}

}  // namespace ph::kc
