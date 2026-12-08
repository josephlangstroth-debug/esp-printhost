// SPDX-License-Identifier: GPL-3.0-only
// py_normpath: os.path.normpath for POSIX paths, lexical only (no file system access): it collapses repeated slashes, drops "." parts and resolves ".."
// parts against the parts before them; a leading "//" (exactly two slashes) is kept, three or more become one; an empty result is ".".
#pragma once
#include <string>
#include <vector>

namespace ph::kc {

inline std::string py_normpath(const std::string& path) {
    if (path.empty()) return ".";
    size_t initial_slashes = path[0] == '/' ? 1 : 0;
    if (initial_slashes && path.compare(0, 2, "//") == 0 && path.compare(0, 3, "///") != 0) initial_slashes = 2;
    std::vector<std::string> comps;
    size_t i = 0;
    while (i <= path.size()) {
        size_t j = path.find('/', i);
        if (j == std::string::npos) j = path.size();
        const std::string comp = path.substr(i, j - i);
        i = j + 1;
        if (comp.empty() || comp == ".") continue;
        if (comp != ".." || (!initial_slashes && comps.empty()) || (!comps.empty() && comps.back() == ".."))
            comps.push_back(comp);
        else if (!comps.empty())
            comps.pop_back();
    }
    std::string out(initial_slashes, '/');
    for (size_t k = 0; k < comps.size(); k++) {
        if (k) out += '/';
        out += comps[k];
    }
    return out.empty() ? std::string(".") : out;
}

}  // namespace ph::kc
