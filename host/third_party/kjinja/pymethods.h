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

// Exact comparison of two numbers (int, bool, float; an int is NOT converted to a double): -1, 0, 1, or 2 when one is nan
int py_num_cmp(const value & a, const value & b);

// Python's `a == b`
bool py_equal(const value & a, const value & b);
// the comparison a list, tuple, dict or `in` makes for an element: the same object is equal to itself even when it is nan
bool py_equal_elem(const value & a, const value & b);

// The iterable's items as Python's iter() yields them (list, tuple, dict keys, str characters; Undefined is empty)
std::vector<value> py_iterate(const value & v);

// Jinja2's make_attrgetter(environment, attribute, default=default)(item): the dotted path (an all-digit part indexes), Undefined
// where a key is missing; `default` replaces an Undefined step when it is truthy
value py_attr_value(const value & item, const value & attribute, const value & default_value);

// Jinja2's join filter: str(d).join(map(str, items)), items by `attribute` when given; any iterable, any item
value py_filter_join(const value & input, const func_args & args);

// The filters center, truncate, escape, urlencode, batch, slice, groupby, attr and dictsort as Jinja2 2.11 defines them: true and
// `out` set when `name` is one of them. escape returns the escaped text as a plain str (no Markup type), batch, slice and groupby
// return lists (Jinja2 returns generators and a namedtuple, so `.grouper` and `.list` are not there: unpack the pair instead)
bool py_apply_filter(const std::string & name, const value & input, const func_args & args, value & out);

// Jinja2's abs (Python's abs: a bool is an int, -0.0 gives 0.0, anything else TypeError) and title (the first character of
// every run of non-separator characters upper case, the rest lower case; separators are - whitespace ( { [ <)
value py_filter_abs(const value & input);
value py_filter_title(const value & input);

// Jinja2's sort, min, max and unique filters; `args` holds the filter's own arguments (not the input)
value py_filter_sort(const value & input, const func_args & args);
value py_filter_minmax(const value & input, const func_args & args, bool want_max);
value py_filter_unique(const value & input, const func_args & args);
value py_filter_sum(const value & input, const func_args & args);   // Jinja2's sum: a loop of Python's + over the items (attribute=, start=)

// pprint.pformat(value) with its defaults (indent 1, width 80, sorted dict keys), what Jinja2's |pprint filter prints
std::string py_pformat(const value & v);

// Klipper's GetStatusWrapper (the `printer` variable, an object with is_status set): __getitem__ looks up str(key).strip();
// nullptr when there is no such status object
value py_status_get(const value & status, const value & key);
std::string py_strip_ws(const std::string & s);   // str.strip()

// Python's a <op> b for a binary operator (+ * == != < <= > >=), the operator code behind l.__add__(x) and friends
value py_binary_op(context & ctx, const std::string & op, const value & a, const value & b);

// Python's type name of a value, for error texts
std::string py_type_name(const value & v);

} // namespace jinja
