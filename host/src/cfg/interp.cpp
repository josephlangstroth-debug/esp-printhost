// SPDX-License-Identifier: GPL-3.0-only
// Port of configparser.BasicInterpolation (CPython 3.12.3, Lib/configparser.py): before_set and _interpolate_some.
#include "ph/cfg/interp.h"

#include "ph/cfg/pyrules.h"

namespace ph::cfg {

namespace {

constexpr int kMaxInterpolationDepth = 10;  // configparser.MAX_INTERPOLATION_DEPTH

// _KEYCRE.match(s) with s[0..1] == "%(": the regex %\(([^)]+)\)s ; `name` is the group, `end` the index after ")s".
bool match_keycre(std::string_view s, std::string_view& name, size_t& end) {
    if (s.size() < 2 || s[0] != '%' || s[1] != '(') return false;
    size_t close = s.find(')', 2);
    if (close == std::string_view::npos || close == 2) return false;  // [^)]+ needs one character
    if (close + 1 >= s.size() || s[close + 1] != 's') return false;
    name = s.substr(2, close - 2);
    end = close + 2;
    return true;
}

// accum.append(...) of _interpolate_some, recursively; false on any InterpolationError.
bool interpolate_some(std::string_view rest, const std::function<std::optional<std::string>(std::string_view)>& lookup, std::string& accum, int depth) {
    if (depth > kMaxInterpolationDepth) return false;  // InterpolationDepthError
    while (!rest.empty()) {
        size_t p = rest.find('%');
        if (p == std::string_view::npos) {
            accum.append(rest);
            return true;
        }
        if (p > 0) {
            accum.append(rest.substr(0, p));
            rest.remove_prefix(p);
        }
        char c = rest.size() > 1 ? rest[1] : '\0';
        bool have_c = rest.size() > 1;
        if (have_c && c == '%') {
            accum += '%';
            rest.remove_prefix(2);
        } else if (have_c && c == '(') {
            std::string_view name;
            size_t end = 0;
            if (!match_keycre(rest, name, end)) return false;  // InterpolationSyntaxError
            std::optional<std::string> v = lookup(ascii_lower(name));
            rest.remove_prefix(end);
            if (!v) return false;  // InterpolationMissingOptionError
            if (v->find('%') != std::string::npos) {
                if (!interpolate_some(*v, lookup, accum, depth + 1)) return false;
            } else {
                accum.append(*v);
            }
        } else {
            return false;  // InterpolationSyntaxError: '%' must be followed by '%' or '('
        }
    }
    return true;
}

}  // namespace

bool interp_before_set_ok(std::string_view value) {
    std::string tmp;  // value.replace('%%', '')
    for (size_t i = 0; i < value.size();) {
        if (value[i] == '%' && i + 1 < value.size() && value[i + 1] == '%') {
            i += 2;
        } else {
            tmp += value[i++];
        }
    }
    std::string rest;  // _KEYCRE.sub('', tmp)
    for (size_t i = 0; i < tmp.size();) {
        std::string_view name;
        size_t end = 0;
        if (tmp[i] == '%' && match_keycre(std::string_view(tmp).substr(i), name, end)) {
            i += end;
        } else {
            rest += tmp[i++];
        }
    }
    return rest.find('%') == std::string::npos;
}

bool interp_before_get(std::string_view value, const std::function<std::optional<std::string>(std::string_view)>& lookup, std::string& out) {
    out.clear();
    std::string accum;
    if (!interpolate_some(value, lookup, accum, 1)) return false;
    out = std::move(accum);
    return true;
}

}  // namespace ph::cfg
