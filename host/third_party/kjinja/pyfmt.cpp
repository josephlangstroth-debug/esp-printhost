// SPDX-License-Identifier: GPL-3.0-only
// See pyfmt.h. The behaviour is CPython 3.12's (Objects/unicodeobject.c unicode_format_arg, Objects/floatobject.c);
// the tests compare with the real thing (host/tools/kjinja_gen_py_tests.py).
#include "pyfmt.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "unicode_min.h"

namespace jinja {

namespace {

[[noreturn]] void fail(const std::string & what) { throw std::runtime_error(what); }

size_t u8len(const std::string & s) {
    size_t n = 0;
    for (unsigned char c : s) if ((c & 0xC0) != 0x80) n++;
    return n;
}

// the first `n` code points of s
std::string u8prefix(const std::string & s, size_t n) {
    size_t i = 0, count = 0;
    while (i < s.size() && count < n) {
        i++;
        while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) i++;
        count++;
    }
    return s.substr(0, i);
}

// repr() with every non-ASCII character escaped, as %a and ascii() do
std::string ascii_escape(const std::string & s) {
    std::string out;
    char buf[16];
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) { out += static_cast<char>(c); i++; continue; }
        const auto p = common_parse_utf8_codepoint(s, i);
        if (p.status != utf8_parse_result::SUCCESS || p.bytes_consumed == 0) { out += s[i++]; continue; }
        const uint32_t cp = p.codepoint;
        if (cp <= 0xff) snprintf(buf, sizeof(buf), "\\x%02x", cp);
        else if (cp <= 0xffff) snprintf(buf, sizeof(buf), "\\u%04x", cp);
        else snprintf(buf, sizeof(buf), "\\U%08x", cp);
        out += buf;
        i += p.bytes_consumed;
    }
    return out;
}

struct spec {
    bool left = false, plus = false, space = false, alt = false, zero = false;
    long width = 0;
    long prec = -1;   // -1: not given
    char conv = 0;
};

// lead (sign, 0x) + body, padded to the width: spaces left or right, or zeros between lead and body
std::string finish(const spec & sp, const std::string & lead, const std::string & body, bool zero_ok) {
    const size_t len = u8len(lead) + u8len(body);
    if (sp.width < 0 || static_cast<size_t>(sp.width) <= len) return lead + body;
    const size_t padn = static_cast<size_t>(sp.width) - len;
    if (sp.left) return lead + body + std::string(padn, ' ');
    if (sp.zero && zero_ok) return lead + std::string(padn, '0') + body;
    return std::string(padn, ' ') + lead + body;
}

std::string sign_of(const spec & sp, bool neg) { return neg ? "-" : sp.plus ? "+" : sp.space ? " " : ""; }

bool is_intlike(const value & v) { return is_val<value_int>(v) || is_val<value_bool>(v); }

std::string fmt_integer(const spec & sp, const value & arg) {
    const char c = sp.conv;
    bool neg = false;
    std::string digits;
    if (c == 'd' || c == 'i' || c == 'u') {
        if (is_intlike(arg)) {
            const int64_t x = arg->as_int();
            neg = x < 0;
            digits = std::to_string(neg ? 0 - static_cast<uint64_t>(x) : static_cast<uint64_t>(x));
        } else if (is_val<value_float>(arg)) {
            const double f = arg->as_float();
            if (std::isnan(f)) fail("ValueError: cannot convert float NaN to integer");
            if (std::isinf(f)) fail("OverflowError: cannot convert float infinity to integer");
            const double t = std::trunc(f);
            neg = t < 0;   // -0.5 truncates to 0, which prints without a sign
            char buf[400];
            snprintf(buf, sizeof(buf), "%.0f", std::fabs(t));   // exact decimal expansion, also beyond int64
            digits = buf;
        } else {
            fail(std::string("TypeError: %") + c + " format: a real number is required, not " + arg->type());
        }
    } else {
        if (!is_intlike(arg)) fail(std::string("TypeError: %") + c + " format: an integer is required, not " + arg->type());
        const int64_t x = arg->as_int();
        neg = x < 0;
        const uint64_t m = neg ? 0 - static_cast<uint64_t>(x) : static_cast<uint64_t>(x);
        char buf[40];
        snprintf(buf, sizeof(buf), c == 'o' ? "%llo" : c == 'X' ? "%llX" : "%llx", static_cast<unsigned long long>(m));
        digits = buf;
    }
    std::string lead = sign_of(sp, neg);
    if (sp.alt) lead += c == 'o' ? "0o" : c == 'x' ? "0x" : c == 'X' ? "0X" : "";
    if (sp.prec > 0 && static_cast<size_t>(sp.prec) > digits.size()) digits.insert(0, static_cast<size_t>(sp.prec) - digits.size(), '0');
    return finish(sp, lead, digits, true);
}

std::string fmt_real(const spec & sp, const value & arg) {
    if (!is_intlike(arg) && !is_val<value_float>(arg)) fail("TypeError: must be real number, not " + arg->type());
    const double v = arg->as_float();
    const bool upper = sp.conv == 'E' || sp.conv == 'F' || sp.conv == 'G';
    const bool neg = !std::isnan(v) && std::signbit(v);
    std::string body;
    if (!std::isfinite(v)) {
        body = std::isnan(v) ? "nan" : "inf";
        if (upper) for (char & ch : body) ch = static_cast<char>(ch - 'a' + 'A');
    } else {
        std::string f = "%";
        if (sp.alt) f += '#';
        f += ".*";
        f += sp.conv;
        const int prec = sp.prec < 0 ? 6 : static_cast<int>(sp.prec > 100000 ? 100000 : sp.prec);
        const int n = snprintf(nullptr, 0, f.c_str(), prec, std::fabs(v));
        std::vector<char> buf(static_cast<size_t>(n) + 1);
        snprintf(buf.data(), buf.size(), f.c_str(), prec, std::fabs(v));
        body = buf.data();
    }
    return finish(sp, sign_of(sp, neg), body, true);
}

} // namespace

std::string py_percent_format(const std::string & fmt, const value & arg) {
    const bool is_tuple = arg->kind == value_kind::TUPLE;
    std::vector<value> args;
    if (is_tuple) args = arg->as_array(); else args.push_back(arg);
    // CPython treats any non-tuple, non-str object with __getitem__ as a mapping: a dict, a list, an Undefined
    const bool mapping_arg = !is_tuple && (is_val<value_object>(arg) || is_val<value_array>(arg) || arg->is_undefined());
    size_t idx = 0;
    auto next_arg = [&]() -> value {
        if (idx >= args.size()) fail("TypeError: not enough arguments for format string");
        return args[idx++];
    };
    auto star_int = [&]() -> long {
        value v = next_arg();
        if (!is_intlike(v)) fail("TypeError: * wants int");
        return static_cast<long>(v->as_int());
    };

    std::string out;
    const size_t n = fmt.size();
    for (size_t i = 0; i < n;) {
        if (fmt[i] != '%') { out += fmt[i++]; continue; }
        if (i + 1 < n && fmt[i + 1] == '%') { out += '%'; i += 2; continue; }
        i++;
        spec sp;
        if (i < n && fmt[i] == '(') {
            // %(name)s: the name may hold balanced parentheses
            size_t depth = 1, j = i + 1;
            while (j < n && depth > 0) { if (fmt[j] == '(') depth++; else if (fmt[j] == ')') depth--; j++; }
            if (depth > 0) fail("ValueError: incomplete format key");
            const std::string key = fmt.substr(i + 1, j - i - 2);
            if (!is_val<value_object>(arg)) {
                if (is_val<value_array>(arg) && !is_tuple) fail("TypeError: list indices must be integers or slices, not str");
                if (arg->is_undefined()) fail("UndefinedError: the value is undefined");
                fail("TypeError: format requires a mapping");
            }
            value k = mk_val<value_string>(key);
            if (!arg->has_key(k)) fail("KeyError: '" + key + "'");
            // CPython replaces the argument list by the looked-up value for this one specifier: a later specifier
            // without a key finds nothing left ('%(a)s %s' % {'a': 1} fails)
            args.assign(1, arg->at(k));
            idx = 0;
            i = j;
        }
        for (; i < n; i++) {
            const char f = fmt[i];
            if (f == '-') sp.left = true;
            else if (f == '+') sp.plus = true;
            else if (f == ' ') sp.space = true;
            else if (f == '#') sp.alt = true;
            else if (f == '0') sp.zero = true;
            else break;
        }
        if (i < n && fmt[i] == '*') {
            sp.width = star_int();
            if (sp.width < 0) { sp.left = true; sp.width = -sp.width; }
            i++;
        } else {
            while (i < n && fmt[i] >= '0' && fmt[i] <= '9') { sp.width = sp.width * 10 + (fmt[i] - '0'); if (sp.width > 100000000) fail("ValueError: width too big"); i++; }
        }
        if (i < n && fmt[i] == '.') {
            i++;
            sp.prec = 0;
            if (i < n && fmt[i] == '*') {
                sp.prec = star_int();
                if (sp.prec < 0) sp.prec = 0;
                i++;
            } else {
                while (i < n && fmt[i] >= '0' && fmt[i] <= '9') { sp.prec = sp.prec * 10 + (fmt[i] - '0'); if (sp.prec > 100000000) fail("ValueError: precision too big"); i++; }
            }
        }
        while (i < n && (fmt[i] == 'h' || fmt[i] == 'l' || fmt[i] == 'L')) i++;
        if (i >= n) fail("ValueError: incomplete format");
        sp.conv = fmt[i];
        const char c = sp.conv;
        value item = next_arg();
        std::string piece;
        switch (c) {
            case 's': case 'r': case 'a': {
                std::string t = c == 's' ? value_to_py_str(item) : value_to_string_repr(item);
                if (c == 'a') t = ascii_escape(t);
                if (sp.prec >= 0) t = u8prefix(t, static_cast<size_t>(sp.prec));
                piece = finish(sp, "", t, false);
                break;
            }
            case 'd': case 'i': case 'u': case 'o': case 'x': case 'X':
                piece = fmt_integer(sp, item);
                break;
            case 'e': case 'E': case 'f': case 'F': case 'g': case 'G':
                piece = fmt_real(sp, item);
                break;
            case 'c': {
                std::string t;
                if (is_intlike(item)) {
                    const int64_t cp = item->as_int();
                    if (cp < 0 || cp > 0x10ffff) fail("OverflowError: %c arg not in range(0x110000)");
                    if (cp >= 0xd800 && cp <= 0xdfff) fail("ValueError: %c arg is a surrogate, which kjinja cannot hold in UTF-8");
                    t = common_unicode_cpt_to_utf8(static_cast<uint32_t>(cp));
                } else if (is_val<value_string>(item) && u8len(item->as_string().str()) == 1) {
                    t = item->as_string().str();
                } else {
                    fail("TypeError: %c requires int or char");
                }
                piece = finish(sp, "", t, false);
                break;
            }
            default: {
                char hex[8];
                snprintf(hex, sizeof(hex), "0x%02x", static_cast<unsigned char>(c));
                fail(std::string("ValueError: unsupported format character '") + c + "' (" + hex + ") at index " + std::to_string(i));
            }
        }
        out += piece;
        i++;
    }
    if (idx < args.size() && !mapping_arg) fail("TypeError: not all arguments converted during string formatting");
    return out;
}

// ---- number operators ----------------------------------------------------------------------------

namespace {

bool both_int(const value & a, const value & b) { return is_intlike(a) && is_intlike(b); }

// CPython's float_divmod: the remainder takes the sign of the divisor, the quotient is floored
void float_divmod(double vx, double wx, double & floordiv, double & mod) {
    mod = std::fmod(vx, wx);
    double div = (vx - mod) / wx;
    if (mod != 0.0) {
        if ((wx < 0) != (mod < 0)) { mod += wx; div -= 1.0; }
    } else {
        mod = std::copysign(0.0, wx);
    }
    if (div != 0.0) {
        floordiv = std::floor(div);
        if (div - floordiv > 0.5) floordiv += 1.0;
    } else {
        floordiv = std::copysign(0.0, vx / wx);
    }
}

} // namespace

value py_num_mod(const value & a, const value & b) {
    if (both_int(a, b)) {
        const int64_t x = a->as_int(), y = b->as_int();
        if (y == 0) fail("ZeroDivisionError: integer division or modulo by zero");
        if (y == -1) return mk_val<value_int>(0);   // INT64_MIN % -1 is undefined in C++
        int64_t r = x % y;
        if (r != 0 && ((r < 0) != (y < 0))) r += y;
        return mk_val<value_int>(r);
    }
    const double x = a->as_float(), y = b->as_float();
    if (y == 0.0) fail("ZeroDivisionError: float modulo");
    double q, m;
    float_divmod(x, y, q, m);
    return mk_val<value_float>(m);
}

value py_num_floordiv(const value & a, const value & b) {
    if (both_int(a, b)) {
        const int64_t x = a->as_int(), y = b->as_int();
        if (y == 0) fail("ZeroDivisionError: integer division or modulo by zero");
        if (y == -1) {
            if (x == INT64_MIN) fail("OverflowError: integer overflow (kjinja integers are 64-bit)");
            return mk_val<value_int>(-x);
        }
        int64_t q = x / y;
        if (x % y != 0 && ((x < 0) != (y < 0))) q -= 1;
        return mk_val<value_int>(q);
    }
    const double x = a->as_float(), y = b->as_float();
    if (y == 0.0) fail("ZeroDivisionError: float floor division by zero");
    double q, m;
    float_divmod(x, y, q, m);
    return mk_val<value_float>(q);
}

value py_num_truediv(const value & a, const value & b) {
    const double y = b->as_float();
    if (y == 0.0) fail("ZeroDivisionError: division by zero");
    return mk_val<value_float>(a->as_float() / y);
}

value py_num_pow(const value & a, const value & b) {
    if (both_int(a, b)) {
        const int64_t x = a->as_int(), y = b->as_int();
        if (y >= 0) {
            int64_t result = 1, base = x;
            uint64_t e = static_cast<uint64_t>(y);
            while (e > 0) {
                if (e & 1) {
                    if (__builtin_mul_overflow(result, base, &result)) fail("OverflowError: integer overflow (kjinja integers are 64-bit)");
                }
                e >>= 1;
                if (e > 0 && __builtin_mul_overflow(base, base, &base)) fail("OverflowError: integer overflow (kjinja integers are 64-bit)");
            }
            return mk_val<value_int>(result);
        }
        if (x == 0) fail("ZeroDivisionError: 0.0 cannot be raised to a negative power");
        return mk_val<value_float>(std::pow(static_cast<double>(x), static_cast<double>(y)));
    }
    const double x = a->as_float(), y = b->as_float();
    if (x == 0.0 && y < 0.0) fail("ZeroDivisionError: 0.0 cannot be raised to a negative power");
    if (x < 0.0 && std::isfinite(y) && y != std::floor(y)) fail("ValueError: a negative number raised to a fractional power is complex in Python, which kjinja does not have");
    const double r = std::pow(x, y);
    if (std::isinf(r) && std::isfinite(x) && std::isfinite(y)) fail("OverflowError: (34, 'Numerical result out of range')");
    return mk_val<value_float>(r);
}

} // namespace jinja
