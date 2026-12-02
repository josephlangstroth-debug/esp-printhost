// SPDX-License-Identifier: GPL-3.0-only
#include "ph/cfg/pyrules.h"

namespace ph::cfg {

namespace {
bool cont(unsigned char b) { return (b & 0xC0) == 0x80; }
}  // namespace

size_t utf8_decode(std::string_view s, size_t i, char32_t& cp) {
    if (i >= s.size()) return 0;
    auto b = [&](size_t k) { return static_cast<unsigned char>(s[k]); };
    unsigned char c = b(i);
    size_t rest = s.size() - i;
    if (c < 0x80) {
        cp = c;
        return 1;
    }
    if (c >= 0xC2 && c <= 0xDF) {
        if (rest < 2 || !cont(b(i + 1))) return 0;
        cp = (char32_t(c & 0x1F) << 6) | (b(i + 1) & 0x3F);
        return 2;
    }
    if (c >= 0xE0 && c <= 0xEF) {
        if (rest < 3) return 0;
        unsigned char c1 = b(i + 1), c2 = b(i + 2);
        if (!cont(c1) || !cont(c2)) return 0;
        if (c == 0xE0 && c1 < 0xA0) return 0;  // overlong
        if (c == 0xED && c1 > 0x9F) return 0;  // surrogates
        cp = (char32_t(c & 0x0F) << 12) | (char32_t(c1 & 0x3F) << 6) | (c2 & 0x3F);
        return 3;
    }
    if (c >= 0xF0 && c <= 0xF4) {
        if (rest < 4) return 0;
        unsigned char c1 = b(i + 1), c2 = b(i + 2), c3 = b(i + 3);
        if (!cont(c1) || !cont(c2) || !cont(c3)) return 0;
        if (c == 0xF0 && c1 < 0x90) return 0;  // overlong
        if (c == 0xF4 && c1 > 0x8F) return 0;  // above U+10FFFF
        cp = (char32_t(c & 0x07) << 18) | (char32_t(c1 & 0x3F) << 12) | (char32_t(c2 & 0x3F) << 6) | (c3 & 0x3F);
        return 4;
    }
    return 0;
}

bool utf8_valid(std::string_view s) {
    size_t i = 0;
    while (i < s.size()) {
        char32_t cp;
        size_t n = utf8_decode(s, i, cp);
        if (n == 0) return false;
        i += n;
    }
    return true;
}

bool is_py_space(char32_t cp) {
    switch (cp) {
        case 0x09: case 0x0A: case 0x0B: case 0x0C: case 0x0D:
        case 0x1C: case 0x1D: case 0x1E: case 0x1F:
        case 0x20: case 0x85: case 0xA0: case 0x1680:
        case 0x2000: case 0x2001: case 0x2002: case 0x2003: case 0x2004: case 0x2005:
        case 0x2006: case 0x2007: case 0x2008: case 0x2009: case 0x200A:
        case 0x2028: case 0x2029: case 0x202F: case 0x205F: case 0x3000:
            return true;
        default:
            return false;
    }
}

std::string_view py_lstrip(std::string_view s) {
    size_t i = 0;
    while (i < s.size()) {
        char32_t cp;
        size_t n = utf8_decode(s, i, cp);
        if (n == 0 || !is_py_space(cp)) break;
        i += n;
    }
    return s.substr(i);
}

std::string_view py_rstrip(std::string_view s) {
    size_t end = s.size();
    while (end > 0) {
        // the last code point starts at most 3 continuation bytes back
        size_t start = end - 1;
        size_t back = 0;
        while (start > 0 && back < 3 && cont(static_cast<unsigned char>(s[start]))) {
            --start;
            ++back;
        }
        char32_t cp;
        size_t n = utf8_decode(s.substr(0, end), start, cp);
        if (n == 0 || start + n != end || !is_py_space(cp)) break;
        end = start;
    }
    return s.substr(0, end);
}

std::string_view py_strip(std::string_view s) { return py_rstrip(py_lstrip(s)); }

size_t py_indent(std::string_view line) {
    size_t i = 0, count = 0;
    while (i < line.size()) {
        char32_t cp;
        size_t n = utf8_decode(line, i, cp);
        if (n == 0 || !is_py_space(cp)) return count;
        i += n;
        ++count;
    }
    return 0;  // no non-whitespace code point: re search fails, the reader uses 0
}

bool is_ascii(std::string_view s) {
    for (char c : s)
        if (static_cast<unsigned char>(c) >= 0x80) return false;
    return true;
}

std::string ascii_lower(std::string_view s) {
    std::string r(s);
    for (char& c : r)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return r;
}

PyRepr py_repr_str(std::string_view s) {
    bool has_sq = s.find('\'') != std::string_view::npos;
    bool has_dq = s.find('"') != std::string_view::npos;
    char q = (has_sq && !has_dq) ? '"' : '\'';
    PyRepr r{std::string(1, q), false};
    static const char* hex = "0123456789abcdef";
    for (char ch : s) {
        unsigned char c = static_cast<unsigned char>(ch);
        if (c == '\\') r.text += "\\\\";
        else if (ch == q) { r.text += '\\'; r.text += ch; }
        else if (c == '\n') r.text += "\\n";
        else if (c == '\r') r.text += "\\r";
        else if (c == '\t') r.text += "\\t";
        else if (c < 0x20 || c == 0x7f) { r.text += "\\x"; r.text += hex[c >> 4]; r.text += hex[c & 15]; }
        else {
            if (c >= 0x80) r.inexact = true;
            r.text += ch;
        }
    }
    r.text += q;
    return r;
}

}  // namespace ph::cfg
