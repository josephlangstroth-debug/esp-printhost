// SPDX-License-Identifier: GPL-3.0-only
// Python string rules the configuration reader depends on: CPython 3.12 strict UTF-8, str.isspace/strip, the code-point
// indent of configparser, ASCII lower-casing and repr(str). Pure functions, no exceptions.
#pragma once
#include <cstddef>
#include <string>
#include <string_view>

namespace ph::cfg {

// CPython's strict 'utf-8' codec: no surrogates, no overlong forms, nothing above U+10FFFF, no truncated sequence; a BOM is valid.
bool utf8_valid(std::string_view s);
// Length 1..4 of the sequence starting at s[i] (cp receives the code point), 0 when it is invalid or truncated.
size_t utf8_decode(std::string_view s, size_t i, char32_t& cp);
// Exactly the 29 code points of str.isspace.
bool is_py_space(char32_t cp);
// str.strip() / lstrip() / rstrip() without argument; an invalid byte is never whitespace.
std::string_view py_strip(std::string_view s);
std::string_view py_lstrip(std::string_view s);
std::string_view py_rstrip(std::string_view s);
// Number of CODE POINTS before the first non-whitespace code point (configparser _read: re.compile(r"\S").search(line).start()),
// 0 when there is none.
size_t py_indent(std::string_view line);
bool is_ascii(std::string_view s);
// Lower-cases ASCII letters only; bytes >= 0x80 are left alone.
std::string ascii_lower(std::string_view s);

struct PyRepr {
    std::string text;
    bool inexact;  // true when s has a byte >= 0x80: the text is not guaranteed equal to Python's repr (no printable table)
};
PyRepr py_repr_str(std::string_view s);

}  // namespace ph::cfg
