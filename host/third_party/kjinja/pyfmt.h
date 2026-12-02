// SPDX-License-Identifier: GPL-3.0-only
// kjinja first-party: Python's printf-style `str % args` and the number helpers that must follow CPython
// (modulo, floor division, power), written for the Klipper macro engine. Not part of the vendored llama.cpp code.
#pragma once
#include <string>

#include "value.h"

namespace jinja {

std::string py_decimal_digits_to_ascii(const std::string & s);   // every Unicode decimal digit as the ASCII digit of the same value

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

// Jinja2 2.11's `int`, `float` and `round` filters, type independent. `args` are the arguments after the filtered value.
//   int(default=0, base=10): int(str, base), else int(value), else int(float(value)), else the default; an Undefined
//   raises (its __int__ does), as does an infinity (OverflowError is not caught by Jinja2)
//   float(default=0.0): float(value) or the default, an Undefined raises
//   round(precision=0, method='common'): Python's round(value, precision) (a float stays a float, an int stays an int,
//   ties go to the even neighbour on the exact binary value), or ceil / floor of value * 10**precision divided back
// Python's float(text) for a str (true), false for a ValueError: the whitespace set, underscores, inf and nan as float() takes them
bool py_parse_float(const std::string & text, double & result);
// Python's int(text, base) for a str (true), false for a ValueError; an integer beyond int64 throws OverflowError
bool py_parse_int(const std::string & text, int base, int64_t & result);
// an argument as given (keyword `key`, else positional `pos`), nullptr when it was not given: an Undefined that WAS given is
// a value of its own (Jinja2 returns it from int(x, undef), and round(x, undef) is a TypeError), unlike an absent argument
value py_arg_or_null(const func_args & args, const char * key, size_t pos);
value py_filter_int(const value & input, const func_args & args);
value py_filter_float(const value & input, const func_args & args);
value py_filter_round(const value & input, const func_args & args);

} // namespace jinja
