// SPDX-License-Identifier: GPL-3.0-only
// py_json (contract 4.18): json.loads as CPython 3.12's C scanner (Modules/_json.c, used by json.decoder) parses a str; py_json_dumps stays the
// NotPortedError stub of T0.7 until B.2. See py_json.h.
#include "py_json.h"
#include <ph/kc/errors.h>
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

// One recursive-descent parser over an index into the text (no depth limit). Whitespace between tokens is " \t\n\r" (IS_WHITESPACE of _json.c).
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
        case '{': return object();
        case '[': return array();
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

}  // namespace

StatusVal py_json_loads(std::string_view text) { return Parser(text).document(); }

std::string py_json_dumps(const StatusVal&) { throw NotPortedError("py_json_dumps", 3); }

}  // namespace ph::kc
