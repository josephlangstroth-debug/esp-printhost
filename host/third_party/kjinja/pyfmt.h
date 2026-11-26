// SPDX-License-Identifier: GPL-3.0-only
// kjinja first-party: Python's printf-style `str % args` and the number helpers that must follow CPython
// (modulo, floor division, power), written for the Klipper macro engine. Not part of the vendored llama.cpp code.
#pragma once
#include <string>

#include "value.h"

namespace jinja {

// `fmt % arg` as CPython evaluates it for a str on the left. `arg` is the right operand as it came from the template:
// a tuple supplies the positional values, a dict the %(name)s values, anything else is the single value. Conversions
// s r a d i u o x X e E f F g G c %%, flags - + space # 0, width and precision (also `*`), h l L ignored.
// Errors throw std::runtime_error whose text starts with the Python exception name and message
// ("TypeError: not enough arguments for format string").
std::string py_percent_format(const std::string & fmt, const value & arg);

// Python's operators on int / float operands (bool counts as int). They throw std::runtime_error with the Python
// exception text for division by zero, 64-bit integer overflow (Python has no limit, this engine's ints are int64)
// and results Python would make complex.
value py_num_mod(const value & a, const value & b);
value py_num_floordiv(const value & a, const value & b);
value py_num_truediv(const value & a, const value & b);
value py_num_pow(const value & a, const value & b);

} // namespace jinja
