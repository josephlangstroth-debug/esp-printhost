// SPDX-License-Identifier: GPL-3.0-only
// shlex for the G-code runtime: the one configuration gcode.py:258-260 uses.
#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace ph::gc {

// Equal to list(shlex.shlex(s, posix=True)) with whitespace_split = True and commenters = '#;'.
// Returns false (and leaves `out` empty) where Python raises ValueError ("No closing quotation",
// "No escaped character"). Only the states this configuration reaches are ported: space, word,
// single quote, double quote, escape. Bytes are handled as is; every special character is ASCII,
// so UTF-8 text behaves as Python's code points do.
bool shlex_split(std::string_view s, std::vector<std::string>& out);

}  // namespace ph::gc
