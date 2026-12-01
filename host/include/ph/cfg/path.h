// SPDX-License-Identifier: GPL-3.0-only
// posixpath of CPython 3.12.3 (notes N3 of docs/dev/config-loader-reference-notes.md): purely lexical, pure functions.
#pragma once
#include <string>
#include <string_view>

namespace ph::cfg {

// posixpath.normpath: exactly two leading slashes are kept, one or three or more collapse to one; '..' at the root disappears; "" gives ".".
std::string py_normpath(std::string_view p);
// posixpath.join(a, b): an absolute b wins; an empty a or an a ending in '/' gets no second separator; an empty b gives a trailing '/'.
std::string py_join(std::string_view a, std::string_view b);
// posixpath.split: head loses its trailing slashes unless it consists only of slashes.
void py_split(std::string_view p, std::string& head, std::string& tail);
std::string py_dirname(std::string_view p);
// posixpath.abspath with the virtual cwd '/'.
std::string py_abspath(std::string_view p);

}  // namespace ph::cfg
