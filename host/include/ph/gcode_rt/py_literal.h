// SPDX-License-Identifier: GPL-3.0-only
// Python's ast.literal_eval followed by the acceptance test of gcode_macro.py:162-163 and 187-188
// (json.dumps(literal, separators=(',', ':'))): used for macro variable options and SET_GCODE_VARIABLE.
#pragma once
#include <kjinja/kjinja.h>

#include <string>
#include <string_view>

namespace ph::gc {

struct LiteralResult {
    bool ok = false;
    jinja::value value;  // set when ok; a tuple stays a tuple value
    std::string error;   // free text when !ok; Python's own reason is not reproduced
};

// ok exactly when CPython 3.12 raises none of SyntaxError, TypeError, ValueError for
// ast.literal_eval(text) and json.dumps of its result. Accepted: ints, floats, strings, True/False/None, lists,
// tuples, dicts with str/int/float/bool/None keys (Python key equality), one sign on a number. Rejected: sets,
// bytes, complex, Ellipsis, tuple dict keys, any other expression.
LiteralResult py_literal_eval(std::string_view text);

// Texts that Python accepts and this parser rejects. The vector file lists the same texts with Python's repr.
struct PyLiteralDeviation {
    const char* text;
    const char* why;
};
inline const PyLiteralDeviation py_literal_deviations[] = {
    {"9223372036854775808", "ints outside int64 are rejected (a leading minus makes -9223372036854775808 fit and it is accepted)"},
    {"-9223372036854775809", "ints outside int64 are rejected"},
    {"\"\\N{DIGIT ONE}\"", "\\N{...} string escapes are rejected (no Unicode name table)"},
    {"'\\ud800'", "escapes that name a lone surrogate cannot be written as UTF-8 and are rejected"},
    {"[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]]",
     "nesting deeper than 100 brackets is rejected (CPython allows about 200)"},
};

}  // namespace ph::gc
