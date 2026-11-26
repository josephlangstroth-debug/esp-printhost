// SPDX-License-Identifier: GPL-3.0-only
// kjinja first-party: the methods and attributes of Python's dict, list, tuple, str, int, float and bool that a
// Klipper macro can call (d.get('k'), l.append(x), s.split(','), '{:.2f}'.format(x), d.__setitem__('k', v)).
// Results follow CPython: append, extend, sort, update, __setitem__ and the like return None, pop returns the item,
// a wrong argument raises the Python exception (as a std::runtime_error whose text starts with its name).
#pragma once
#include <string>

#include "value.h"

namespace jinja {

// The method or attribute `name` of `object` as Python resolves it, or nullptr when the object has none. A method is
// a bound function value; a few attributes (int.real, float.imag, ...) are plain values. Mutating methods change the
// shared array or object in place (a render's values are shared, see kjinja.h).
value py_get_attr(const value & object, const std::string & name);

// `fmt.format(*args, **kwargs)` and format(value, spec): Python's format-string mini language
std::string py_str_format(const std::string & fmt, const std::vector<value> & args, const std::vector<std::pair<std::string, value>> & kwargs);
std::string py_format_value(const value & v, const std::string & spec);

// -1, 0, 1 by Python's `<` and `==`; throws TypeError for types that do not order (None, a number and a str, ...)
int py_compare(const value & a, const value & b);

// pprint.pformat(value) with its defaults (indent 1, width 80, sorted dict keys), what Jinja2's |pprint filter prints
std::string py_pformat(const value & v);

// Python's type name of a value, for error texts
std::string py_type_name(const value & v);

} // namespace jinja
