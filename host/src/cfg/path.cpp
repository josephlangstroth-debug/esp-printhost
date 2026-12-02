// SPDX-License-Identifier: GPL-3.0-only
#include "ph/cfg/path.h"

#include <vector>

namespace ph::cfg {

std::string py_normpath(std::string_view p) {
    if (p.empty()) return ".";
    size_t initial = p[0] == '/' ? 1 : 0;
    if (initial && p.size() >= 2 && p[1] == '/' && !(p.size() >= 3 && p[2] == '/')) initial = 2;
    std::vector<std::string_view> comps;
    size_t i = 0;
    while (i <= p.size()) {
        size_t j = p.find('/', i);
        if (j == std::string_view::npos) j = p.size();
        std::string_view c = p.substr(i, j - i);
        i = j + 1;
        if (c.empty() || c == ".") continue;
        if (c != ".." || (!initial && comps.empty()) || (!comps.empty() && comps.back() == "..")) comps.push_back(c);
        else if (!comps.empty()) comps.pop_back();
    }
    std::string out(initial, '/');
    for (size_t k = 0; k < comps.size(); ++k) {
        if (k) out += '/';
        out.append(comps[k]);
    }
    return out.empty() ? "." : out;
}

std::string py_join(std::string_view a, std::string_view b) {
    if (!b.empty() && b[0] == '/') return std::string(b);
    std::string out(a);
    if (!out.empty() && out.back() != '/') out += '/';
    out.append(b);
    return out;
}

void py_split(std::string_view p, std::string& head, std::string& tail) {
    size_t i = p.rfind('/');
    i = i == std::string_view::npos ? 0 : i + 1;
    std::string_view h = p.substr(0, i);
    tail = std::string(p.substr(i));
    bool all_slash = true;
    for (char c : h)
        if (c != '/') all_slash = false;
    if (!h.empty() && !all_slash) {
        size_t e = h.size();
        while (e > 0 && h[e - 1] == '/') --e;
        h = h.substr(0, e);
    }
    head = std::string(h);
}

std::string py_dirname(std::string_view p) {
    std::string h, t;
    py_split(p, h, t);
    return h;
}

std::string py_abspath(std::string_view p) {
    if (p.empty() || p[0] != '/') return py_normpath(py_join("/", p));
    return py_normpath(p);
}

}  // namespace ph::cfg
