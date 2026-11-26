// SPDX-License-Identifier: GPL-3.0-only
#include "ph/gcode_rt/py_num.h"

#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace ph::gc {

namespace {

bool is_space(char c) {
    // What int()/float() ignore around a number, ASCII only: ' ' and \t..\r. (\x1c-\x1f are
    // str.isspace() but CPython's int()/float() reject them; Unicode whitespace such as U+0085
    // and U+00A0 is accepted by Python and deliberately rejected here.)
    return c == ' ' || (c >= '\t' && c <= '\r');
}

std::string_view strip(std::string_view s) {
    while (!s.empty() && is_space(s.front())) s.remove_prefix(1);
    while (!s.empty() && is_space(s.back())) s.remove_suffix(1);
    return s;
}

bool is_digit(char c) { return c >= '0' && c <= '9'; }

// digitpart: digit (['_'] digit)*; advances i; appends digits (without '_') to out
bool digitpart(std::string_view s, size_t& i, std::string& out) {
    if (i >= s.size() || !is_digit(s[i])) return false;
    out.push_back(s[i++]);
    while (i < s.size()) {
        if (is_digit(s[i])) {
            out.push_back(s[i++]);
        } else if (s[i] == '_' && i + 1 < s.size() && is_digit(s[i + 1])) {
            i++;
        } else {
            break;
        }
    }
    return true;
}

bool ieq(std::string_view s, const char* lit) {
    size_t n = std::strlen(lit);
    if (s.size() != n) return false;
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        if (c != lit[i]) return false;
    }
    return true;
}

}  // namespace

bool py_int(std::string_view s, int64_t& out) {
    s = strip(s);
    size_t i = 0;
    bool neg = false;
    if (i < s.size() && (s[i] == '+' || s[i] == '-')) neg = s[i++] == '-';
    std::string digits;
    if (!digitpart(s, i, digits) || i != s.size()) return false;
    uint64_t v = 0;
    const uint64_t limit = neg ? uint64_t(INT64_MAX) + 1 : uint64_t(INT64_MAX);
    for (char c : digits) {
        unsigned d = unsigned(c - '0');
        if (v > (limit - d) / 10) return false;
        v = v * 10 + d;
    }
    out = neg ? int64_t(0 - v) : int64_t(v);
    return true;
}

bool py_float(std::string_view s, double& out) {
    s = strip(s);
    size_t i = 0;
    bool neg = false;
    if (i < s.size() && (s[i] == '+' || s[i] == '-')) neg = s[i++] == '-';
    std::string_view rest = s.substr(i);
    if (ieq(rest, "inf") || ieq(rest, "infinity")) {
        out = neg ? -HUGE_VAL : HUGE_VAL;
        return true;
    }
    if (ieq(rest, "nan")) {
        out = neg ? -std::nan("") : std::nan("");
        return true;
    }
    std::string text = neg ? "-" : "";
    std::string part;
    bool have_int = digitpart(s, i, part);
    text += part;
    bool have_frac = false;
    if (i < s.size() && s[i] == '.') {
        i++;
        text.push_back('.');
        part.clear();
        have_frac = digitpart(s, i, part);
        text += part;
    }
    if (!have_int && !have_frac) return false;
    if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
        i++;
        text.push_back('e');
        if (i < s.size() && (s[i] == '+' || s[i] == '-')) text.push_back(s[i++]);
        part.clear();
        if (!digitpart(s, i, part)) return false;
        text += part;
    }
    if (i != s.size()) return false;
    // text is now plain "[-]d*[.d*][e[+-]d+]": strtod (C locale decimal point assumed) is safe
    out = std::strtod(text.c_str(), nullptr);
    return true;
}

std::string py_float_repr(double v) {
    if (std::isnan(v)) return "nan";
    if (std::isinf(v)) return v < 0 ? "-inf" : "inf";
    char buf[64];
    auto r = std::to_chars(buf, buf + sizeof buf, v, std::chars_format::scientific);
    std::string sci(buf, r.ptr);  // [-]d[.ddd]e[+-]XX, shortest round-trip digits
    std::string out;
    size_t pos = 0;
    if (sci[0] == '-') {
        out = "-";
        pos = 1;
    }
    size_t epos = sci.find('e');
    std::string digits;
    for (size_t k = pos; k < epos; k++)
        if (sci[k] != '.') digits.push_back(sci[k]);
    int exp10 = std::atoi(sci.c_str() + epos + 1);
    int nd = int(digits.size());
    if (exp10 >= -4 && exp10 < 16) {
        if (exp10 < 0) {
            out += "0.";
            out.append(size_t(-exp10 - 1), '0');
            out += digits;
        } else if (nd <= exp10 + 1) {
            out += digits;
            out.append(size_t(exp10 + 1 - nd), '0');
            out += ".0";
        } else {
            out.append(digits, 0, size_t(exp10 + 1));
            out += '.';
            out.append(digits, size_t(exp10 + 1), std::string::npos);
        }
    } else {
        out += digits[0];
        if (nd > 1) {
            out += '.';
            out.append(digits, 1, std::string::npos);
        }
        out += 'e';
        out += exp10 < 0 ? '-' : '+';
        int a = exp10 < 0 ? -exp10 : exp10;
        if (a < 10) out += '0';
        out += std::to_string(a);
    }
    return out;
}

std::string py_int_repr(int64_t v) { return std::to_string(v); }

}  // namespace ph::gc
