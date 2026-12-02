// SPDX-License-Identifier: GPL-3.0-only
// glob.glob and fnmatch.fnmatchcase of CPython 3.12.3 (notes N2 of docs/dev/config-loader-reference-notes.md), over a FileSource.
#pragma once
#include "ph/cfg/vfs.h"

#include <string>
#include <string_view>
#include <vector>

namespace ph::cfg {

// glob.py has_magic: re.compile('([*?[])').search(s).
bool glob_has_magic(std::string_view s);

// fnmatch.fnmatchcase(name, pattern), over code points; the matcher follows fnmatch.translate of 3.12.3 (a `*` between fixed pieces is
// the atomic `.*?fixed`, so `a*b*c` does not backtrack into an earlier star). A name or pattern that is not valid UTF-8 never matches.
bool fnmatch_case(std::string_view name, std::string_view pattern);

// glob.glob(pattern) with recursive=False, include_hidden=False; results sorted ascending by bytes. Uses only stat and list.
// A relative pattern lists the directory "" (a FileSource has no working directory, so normally nothing).
// A pattern ending in '/' matches directories only and keeps the slash.
std::vector<std::string> glob_match(const FileSource& fs, std::string_view pattern);

}  // namespace ph::cfg
