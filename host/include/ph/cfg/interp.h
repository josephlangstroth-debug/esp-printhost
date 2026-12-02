// SPDX-License-Identifier: GPL-3.0-only
// configparser.BasicInterpolation (CPython 3.12.3, Lib/configparser.py), on strings only: the interpolation that
// configparser.ConfigParser() applies to [save_variables] files (save_variables.py:24 and :44).
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace ph::cfg {

// BasicInterpolation.before_set: false (Python raises ValueError "invalid interpolation syntax") when, after removing every "%%"
// (left to right, non-overlapping) and then every match of %\(([^)]+)\)s, a '%' remains.
bool interp_before_set_ok(std::string_view value);

// BasicInterpolation.before_get (_interpolate_some, depth limit 10): "%%" becomes "%", "%(name)s" is replaced by lookup(ascii_lower(name)),
// the RAW text of that option, which is interpolated in turn only when it contains a '%'. False (Python raises an InterpolationError) on a '%'
// followed by neither '%' nor '(', on "%(" that is not "%(<one or more non-')'>)s", on a name the lookup does not know, and on depth over 10.
// Python lower-cases the name with Unicode rules; this port lower-cases ASCII only, so a reference with a byte >= 0x80 may differ
// (savevars.cpp reports such a file as host-refused).
bool interp_before_get(std::string_view value, const std::function<std::optional<std::string>(std::string_view)>& lookup, std::string& out);

}  // namespace ph::cfg
