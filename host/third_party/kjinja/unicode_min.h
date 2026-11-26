// SPDX-License-Identifier: GPL-3.0-only
// Minimal replacement for llama.cpp's common/unicode.h, which pulls in its big unicode tables.
// Only the two helpers the vendored Jinja engine calls: a code point to UTF-8, and a one code
// point UTF-8 decoder. Same names and result type as upstream so the call sites stay verbatim.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

struct utf8_parse_result {
    uint32_t codepoint;      // decoded code point (valid only if status == SUCCESS)
    size_t bytes_consumed;   // bytes used (1-4), or the length of the valid prefix if status != SUCCESS
    enum status { SUCCESS, INCOMPLETE, INVALID } status;
    utf8_parse_result(enum status s, uint32_t cp = 0, size_t bytes = 0)
        : codepoint(cp), bytes_consumed(bytes), status(s) {}
};

inline std::string common_unicode_cpt_to_utf8(uint32_t cpt) {
    std::string r;
    if (cpt <= 0x7f) {
        r.push_back(static_cast<char>(cpt));
    } else if (cpt <= 0x7ff) {
        r.push_back(static_cast<char>(0xc0 | ((cpt >> 6) & 0x1f)));
        r.push_back(static_cast<char>(0x80 | (cpt & 0x3f)));
    } else if (cpt <= 0xffff) {
        r.push_back(static_cast<char>(0xe0 | ((cpt >> 12) & 0x0f)));
        r.push_back(static_cast<char>(0x80 | ((cpt >> 6) & 0x3f)));
        r.push_back(static_cast<char>(0x80 | (cpt & 0x3f)));
    } else if (cpt <= 0x10ffff) {
        r.push_back(static_cast<char>(0xf0 | ((cpt >> 18) & 0x07)));
        r.push_back(static_cast<char>(0x80 | ((cpt >> 12) & 0x3f)));
        r.push_back(static_cast<char>(0x80 | ((cpt >> 6) & 0x3f)));
        r.push_back(static_cast<char>(0x80 | (cpt & 0x3f)));
    } else {
        r = "\xEF\xBF\xBD";  // U+FFFD, out of range
    }
    return r;
}

inline utf8_parse_result common_parse_utf8_codepoint(std::string_view in, size_t off) {
    if (off >= in.size()) return utf8_parse_result(utf8_parse_result::INCOMPLETE, 0, 0);
    const unsigned char c = static_cast<unsigned char>(in[off]);
    size_t n; uint32_t cp;
    if (c < 0x80)                { return utf8_parse_result(utf8_parse_result::SUCCESS, c, 1); }
    else if ((c & 0xe0) == 0xc0) { n = 2; cp = c & 0x1f; }
    else if ((c & 0xf0) == 0xe0) { n = 3; cp = c & 0x0f; }
    else if ((c & 0xf8) == 0xf0) { n = 4; cp = c & 0x07; }
    else return utf8_parse_result(utf8_parse_result::INVALID, 0, 1);
    for (size_t i = 1; i < n; i++) {
        if (off + i >= in.size()) return utf8_parse_result(utf8_parse_result::INCOMPLETE, 0, i);
        const unsigned char cc = static_cast<unsigned char>(in[off + i]);
        if ((cc & 0xc0) != 0x80) return utf8_parse_result(utf8_parse_result::INVALID, 0, i);
        cp = (cp << 6) | (cc & 0x3f);
    }
    static const uint32_t min_cp[5] = {0, 0, 0x80, 0x800, 0x10000};
    if (cp < min_cp[n] || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff))
        return utf8_parse_result(utf8_parse_result::INVALID, 0, n);  // overlong, surrogate or out of range
    return utf8_parse_result(utf8_parse_result::SUCCESS, cp, n);
}
