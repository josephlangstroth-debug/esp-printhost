// SPDX-License-Identifier: GPL-3.0-only
// See pyfmt.h. The behaviour is CPython 3.12's (Objects/unicodeobject.c unicode_format_arg, Objects/floatobject.c);
// the tests compare with the real thing (host/tools/kjinja_gen_py_tests.py).
#include "pyfmt.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "unicode_min.h"
#include "unicode_numeric.h"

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
            if (arg->is_undefined()) fail("UndefinedError: an undefined value cannot be formatted with %" + std::string(1, c));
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
    if (arg->is_undefined()) fail("UndefinedError: an undefined value cannot be formatted as a number");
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
    // (a dict view and a generator have no __getitem__: they are plain arguments, `'' % d.keys()` has an argument too many)
    const bool mapping_arg = !is_tuple && (is_val<value_object>(arg) || (is_val<value_array>(arg) && array_seq(arg) != value_array_t::SEQ_GENERATOR && array_seq(arg) != value_array_t::SEQ_DICT_VIEW) || arg->is_undefined());
    size_t idx = 0;
    auto next_arg = [&]() -> value {
        if (idx >= args.size()) fail("TypeError: not enough arguments for format string");
        return args[idx++];
    };
    auto star_int = [&]() -> long {
        value v = next_arg();
        if (!is_intlike(v)) fail("TypeError: * wants int");
        // PyLong_AsInt: beyond a C int is OverflowError; a width or precision that fits but is absurd is the MemoryError Python
        // would reach (kjinja stops at 100 MB, like a repetition) instead of allocating it
        const int64_t w = v->as_int();
        if (w > INT32_MAX || w < INT32_MIN) fail("OverflowError: Python int too large to convert to C int");
        if (w > 100000000 || w < -100000000) fail("MemoryError: the formatted field is too large (kjinja stops at 100 MB)");
        return static_cast<long>(w);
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
                if (is_val<value_array>(arg) && !is_tuple && mapping_arg) fail("TypeError: list indices must be integers or slices, not str");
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
        if (i < n && (fmt[i] == 'h' || fmt[i] == 'l' || fmt[i] == 'L')) i++;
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

namespace {
// int / int the way Python does it: the exactly rounded quotient, not double(a) / double(b) (they differ for an operand above 2**53)
double exact_int_div(int64_t a, int64_t b) {
    const bool neg = (a < 0) != (b < 0);
    const uint64_t A = a < 0 ? 0 - static_cast<uint64_t>(a) : static_cast<uint64_t>(a);
    const uint64_t B = b < 0 ? 0 - static_cast<uint64_t>(b) : static_cast<uint64_t>(b);
    if (A == 0) return neg ? -0.0 : 0.0;
    auto bits = [](uint64_t v) { int n = 0; while (v) { n++; v >>= 1; } return n; };
    uint64_t mant = A / B, R = A % B;
    int frac = 0;
    while (bits(mant) < 55 && R != 0) {   // long division, one more bit at a time (R < B <= 2**63, so R << 1 fits)
        R <<= 1;
        mant <<= 1;
        if (R >= B) { R -= B; mant |= 1; }
        frac++;
    }
    const bool sticky = R != 0;
    const int shift = bits(mant) - 53;
    if (shift > 0) {
        const uint64_t low = mant & ((uint64_t(1) << shift) - 1), half = uint64_t(1) << (shift - 1);
        mant >>= shift;
        if (low > half || (low == half && (sticky || (mant & 1)))) mant++;
        const double r = std::ldexp(static_cast<double>(mant), shift - frac);
        return neg ? -r : r;
    }
    const double r = std::ldexp(static_cast<double>(mant), -frac);
    return neg ? -r : r;
}
} // namespace

value py_num_truediv(const value & a, const value & b) {
    const double y = b->as_float();
    if (y == 0.0) fail("ZeroDivisionError: division by zero");
    if (both_int(a, b)) {
        const int64_t x = a->as_int(), z = b->as_int();
        const uint64_t lim = uint64_t(1) << 53;
        const uint64_t ax = x < 0 ? 0 - static_cast<uint64_t>(x) : static_cast<uint64_t>(x), az = z < 0 ? 0 - static_cast<uint64_t>(z) : static_cast<uint64_t>(z);
        if (ax > lim || az > lim) return mk_val<value_float>(exact_int_div(x, z));
    }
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
    // CPython's float_pow, special values first (nan, infinities, zero, a negative base)
    double x = a->as_float(), y = b->as_float();
    auto odd_integer = [](double w) { return std::isfinite(w) && w == std::floor(w) && std::fabs(std::fmod(w, 2.0)) == 1.0; };
    if (y == 0.0) return mk_val<value_float>(1.0);
    if (std::isnan(x)) return mk_val<value_float>(x);
    if (std::isnan(y)) return mk_val<value_float>(x == 1.0 ? 1.0 : y);
    if (std::isinf(y)) {
        const double ax = std::fabs(x);
        if (ax == 1.0) return mk_val<value_float>(1.0);
        return mk_val<value_float>((y > 0.0) == (ax > 1.0) ? std::fabs(y) : 0.0);
    }
    if (std::isinf(x)) {
        const bool o = odd_integer(y);
        if (y > 0.0) return mk_val<value_float>(o ? x : std::fabs(x));
        return mk_val<value_float>(o ? std::copysign(0.0, x) : 0.0);
    }
    if (x == 0.0) {
        if (y < 0.0) fail("ZeroDivisionError: 0.0 cannot be raised to a negative power");
        return mk_val<value_float>(odd_integer(y) ? x : 0.0);
    }
    bool negate = false;
    if (x < 0.0) {
        if (y != std::floor(y)) fail("ValueError: a negative number raised to a fractional power is complex in Python, which kjinja does not have");
        x = -x;
        negate = odd_integer(y);
    }
    if (x == 1.0) return mk_val<value_float>(negate ? -1.0 : 1.0);
    const double r = std::pow(x, y);
    if (std::isinf(r)) fail("OverflowError: (34, 'Numerical result out of range')");
    return mk_val<value_float>(negate ? -r : r);
}

} // namespace jinja

// ---- the int, float and round filters ----------------------------------------------------------------

namespace jinja {

namespace {

// What int() and float() strip around a number: the ASCII whitespace (not \x1c-\x1f) and the Unicode spaces (U+0085, U+00A0,
// U+1680, U+2000-U+200A, U+2028, U+2029, U+202F, U+205F, U+3000); str.strip() and |trim also remove \x1c-\x1f, int() does not
bool py_num_space(uint32_t c) {
    return c == ' ' || (c >= 9 && c <= 13) || c == 0x85 || c == 0xa0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200a) ||
           c == 0x2028 || c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
}

// int() and float() read every Unicode decimal digit (category Nd: Arabic-Indic, Devanagari, fullwidth, ...) as the ASCII digit of the same
// value (CPython's _PyUnicode_TransformDecimalAndSpaceToASCII); every other non-ASCII character stays and makes the text invalid
std::string decimal_digits_to_ascii(const std::string & s) {
    bool ascii = true;
    for (unsigned char c : s) if (c >= 0x80) { ascii = false; break; }
    if (ascii) return s;
    std::string out;
    for (size_t i = 0; i < s.size();) {
        const auto r = common_parse_utf8_codepoint(s, i);
        if (r.status != utf8_parse_result::SUCCESS) { out += s[i++]; continue; }
        if (r.codepoint >= 0x80 && in_cp_ranges(kDecimal, r.codepoint)) {
            const cp_range * it = std::upper_bound(std::begin(kDecimal), std::end(kDecimal), r.codepoint, [](uint32_t v, const cp_range & x) { return v < x.first; });
            out += static_cast<char>('0' + (r.codepoint - (it - 1)->first) % 10);   // every range starts at a zero and holds whole sets of ten
        } else out.append(s, i, r.bytes_consumed);
        i += r.bytes_consumed;
    }
    return out;
}

std::string py_strip(const std::string & s) {
    size_t a = 0, b = s.size();
    for (;;) {   // leading
        if (a >= b) break;
        const auto p = common_parse_utf8_codepoint(s, a);
        if (p.status != utf8_parse_result::SUCCESS || p.bytes_consumed == 0 || !py_num_space(p.codepoint)) break;
        a += p.bytes_consumed;
    }
    while (b > a) {   // trailing: step back to the start of the last character
        size_t q = b - 1;
        while (q > a && (static_cast<unsigned char>(s[q]) & 0xC0) == 0x80) q--;
        const auto p = common_parse_utf8_codepoint(s, q);
        if (p.status != utf8_parse_result::SUCCESS || p.bytes_consumed != b - q || !py_num_space(p.codepoint)) break;
        b = q;
    }
    return s.substr(a, b - a);
}

// digits of `base` with single underscores between digits; false when the text is not exactly such a run
bool digit_run(const std::string & s, size_t & i, int base, std::string & out) {
    bool any = false, last_us = false;
    for (; i < s.size(); i++) {
        const char c = s[i];
        int d = -1;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'z') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'Z') d = c - 'A' + 10;
        if (d >= 0 && d < base) { out += c; any = true; last_us = false; }
        else if (c == '_' && any && !last_us) last_us = true;
        else break;
    }
    return any && !last_us;
}

// Python's int(text, base): nullopt for a ValueError; throws for an integer beyond int64
bool py_int_from_string(const std::string & text, int base, int64_t & result) {
    std::string s = py_strip(decimal_digits_to_ascii(text));
    if (s.empty() || (base != 0 && (base < 2 || base > 36))) return false;
    size_t i = 0;
    bool neg = false;
    if (s[i] == '+' || s[i] == '-') { neg = s[i] == '-'; i++; }
    int b = base;
    if (i + 1 < s.size() && s[i] == '0' && (s[i + 1] == 'x' || s[i + 1] == 'X' || s[i + 1] == 'o' || s[i + 1] == 'O' || s[i + 1] == 'b' || s[i + 1] == 'B')) {
        const char p = static_cast<char>(s[i + 1] | 0x20);
        const int pb = p == 'x' ? 16 : p == 'o' ? 8 : 2;
        if (base == 0 || base == pb) {
            b = pb;
            i += 2;
            if (i < s.size() && s[i] == '_') i++;   // 0x_ff is allowed
        }
    }
    if (b == 0) b = 10;
    std::string digits;
    if (!digit_run(s, i, b, digits) || i != s.size()) return false;
    if (base == 0 && b == 10 && digits.size() > 1 && digits[0] == '0') {
        for (char c : digits) if (c != '0') return false;   // base 0 rejects leading zeros ("010"), not "00"
    }
    uint64_t acc = 0;
    for (char c : digits) {
        const int d = c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10;
        if (__builtin_mul_overflow(acc, static_cast<uint64_t>(b), &acc) || __builtin_add_overflow(acc, static_cast<uint64_t>(d), &acc)) {
            fail("OverflowError: integer beyond 64 bits (kjinja integers are int64)");
        }
    }
    if (neg ? acc > static_cast<uint64_t>(INT64_MAX) + 1 : acc > static_cast<uint64_t>(INT64_MAX)) fail("OverflowError: integer beyond 64 bits (kjinja integers are int64)");
    result = neg ? static_cast<int64_t>(0 - acc) : static_cast<int64_t>(acc);
    return true;
}

// Python's float(text): false for a ValueError
bool py_float_from_string(const std::string & text, double & result) {
    std::string s = py_strip(decimal_digits_to_ascii(text));
    size_t i = 0;
    bool neg = false;
    if (i < s.size() && (s[i] == '+' || s[i] == '-')) { neg = s[i] == '-'; i++; }
    std::string rest = s.substr(i), low = rest;
    for (char & c : low) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    if (low == "inf" || low == "infinity") { result = neg ? -INFINITY : INFINITY; return true; }
    if (low == "nan") { result = NAN; return true; }
    std::string clean;
    size_t j = i;
    bool int_digits = false, frac_digits = false;
    if (j < s.size() && s[j] >= '0' && s[j] <= '9') { if (!digit_run(s, j, 10, clean)) return false; int_digits = true; }
    if (j < s.size() && s[j] == '.') {
        clean += '.';
        j++;
        if (j < s.size() && s[j] >= '0' && s[j] <= '9') { if (!digit_run(s, j, 10, clean)) return false; frac_digits = true; }
    }
    if (!int_digits && !frac_digits) return false;
    if (j < s.size() && (s[j] == 'e' || s[j] == 'E')) {
        clean += 'e';
        j++;
        if (j < s.size() && (s[j] == '+' || s[j] == '-')) clean += s[j++];
        if (!(j < s.size() && s[j] >= '0' && s[j] <= '9') || !digit_run(s, j, 10, clean)) return false;
    }
    if (j != s.size()) return false;
    result = std::strtod(clean.c_str(), nullptr);   // overflow gives inf, as Python's float('1e999')
    if (neg) result = -result;
    return true;
}

// int(float): trunc; nan is a ValueError (false), an infinity an OverflowError (throws), beyond int64 throws
bool py_int_from_float(double f, int64_t & result) {
    if (std::isnan(f)) return false;
    if (std::isinf(f)) fail("OverflowError: cannot convert float infinity to integer");
    if (f >= 9223372036854775808.0 || f <= -9223372036854775809.0) fail("OverflowError: integer beyond 64 bits (kjinja integers are int64)");
    result = static_cast<int64_t>(f);
    return true;
}

[[noreturn]] void undefined_error(const value & v) { fail("UndefinedError: " + v->type() + " used as a number"); }

} // namespace

std::string py_decimal_digits_to_ascii(const std::string & s) { return decimal_digits_to_ascii(s); }

bool py_parse_float(const std::string & text, double & result) { return py_float_from_string(text, result); }
bool py_parse_int(const std::string & text, int base, int64_t & result) { return py_int_from_string(text, base, result); }

value py_arg_or_null(const func_args & args, const char * key, size_t pos) {
    if (value k = args.get_kwarg(key, nullptr)) return k;
    if (pos < args.count() && !is_val<value_kwarg>(args.get_args()[pos])) return args.get_args()[pos];
    return nullptr;
}

value py_filter_int(const value & input, const func_args & args) {
    value dflt = py_arg_or_null(args, "default", 0);
    if (!dflt) dflt = mk_val<value_int>(0);
    value vbase = args.get_kwarg_or_pos("base", 1);
    // the base only matters for a str, and a base that is not an int is a TypeError there, which falls through to int(float(value))
    const bool base_ok = vbase->is_undefined() || is_val<value_int>(vbase) || is_val<value_bool>(vbase);
    const int base = vbase->is_undefined() || !base_ok ? 10 : static_cast<int>(vbase->as_int());
    if (input->is_undefined()) undefined_error(input);
    int64_t r;
    if (is_val<value_string>(input)) {
        const std::string s = input->as_string().str();
        if (base_ok && py_int_from_string(s, base, r)) return mk_val<value_int>(r);
        double f;
        if (py_float_from_string(s, f) && py_int_from_float(f, r)) return mk_val<value_int>(r);
        return dflt;
    }
    if (is_val<value_int>(input) || is_val<value_bool>(input)) return mk_val<value_int>(input->as_int());
    if (is_val<value_float>(input)) {
        if (py_int_from_float(input->as_float(), r)) return mk_val<value_int>(r);
        return dflt;
    }
    return dflt;   // None, a list, a dict, a function: TypeError, then TypeError again, so the default
}

value py_filter_float(const value & input, const func_args & args) {
    value dflt = py_arg_or_null(args, "default", 0);
    if (!dflt) dflt = mk_val<value_float>(0.0);
    if (input->is_undefined()) undefined_error(input);
    if (is_val<value_string>(input)) {
        double f;
        if (py_float_from_string(input->as_string().str(), f)) return mk_val<value_float>(f);
        return dflt;
    }
    if (is_val<value_int>(input) || is_val<value_bool>(input) || is_val<value_float>(input)) return mk_val<value_float>(input->as_float());
    return dflt;
}

namespace {

// the exact decimal digits of |x| (x finite): integer part and fraction, no trailing zeros in the fraction
void exact_decimal(double x, std::string & ip, std::string & fp) {
    std::vector<char> buf(1500);
    snprintf(buf.data(), buf.size(), "%.1100f", std::fabs(x));
    std::string t = buf.data();
    const size_t dot = t.find('.');
    ip = t.substr(0, dot);
    fp = dot == std::string::npos ? "" : t.substr(dot + 1);
    while (!fp.empty() && fp.back() == '0') fp.pop_back();
}

// round(x, ndigits) for a finite float, CPython's double_round: the correctly rounded decimal, ties to even
double round_double(double x, long nd) {
    if (!std::isfinite(x)) return x;
    if (nd > 323) return x;                       // NDIGITS_MAX
    if (nd < -307) return 0.0 * x;                // NDIGITS_MIN: a signed zero
    if (nd >= 0) {
        char buf[1500];
        snprintf(buf, sizeof(buf), "%.*f", static_cast<int>(nd), x);
        return std::strtod(buf, nullptr);
    }
    std::string ip, fp;
    exact_decimal(x, ip, fp);
    const size_t k = static_cast<size_t>(-nd);    // digits of the integer part that become zero
    std::string head;                             // what stays, as a decimal integer
    bool up = false;
    if (ip.size() < k) {
        head = "0";
    } else if (ip.size() == k) {
        head = "0";
        const char d = ip[0];
        const bool rest_zero = ip.find_first_not_of('0', 1) == std::string::npos && fp.empty();
        up = d > '5' || (d == '5' && !rest_zero);   // a tie goes to 0, which is even
    } else {
        head = ip.substr(0, ip.size() - k);
        const std::string tail = ip.substr(ip.size() - k);
        const char d = tail[0];
        const bool rest_zero = tail.find_first_not_of('0', 1) == std::string::npos && fp.empty();
        up = d > '5' || (d == '5' && (!rest_zero || ((head.back() - '0') & 1)));
    }
    if (up) {                                     // head + 1
        size_t p = head.size();
        while (p > 0 && head[p - 1] == '9') head[--p] = '0';
        if (p == 0) head.insert(0, "1"); else head[p - 1]++;
    }
    const std::string text = head + std::string(k, '0');
    const double r = std::strtod(text.c_str(), nullptr);
    return std::signbit(x) ? -r : r;
}

} // namespace

value py_filter_round(const value & input, const func_args & args) {
    value vprec = py_arg_or_null(args, "precision", 0);
    const bool prec_undef = vprec && vprec->is_undefined();   // round(x, undef)
    if (!vprec) vprec = mk_val<value_undefined>();
    value vmeth = py_arg_or_null(args, "method", 1);
    if (!vmeth) vmeth = mk_val<value_undefined>();
    else if (vmeth->is_undefined()) fail("FilterArgumentError: method must be common, ceil or floor");
    const bool prec_none = vprec->is_none();   // round(x, None) is the int nearest to x (a tie goes to the even one)
    // a float precision is fine for ceil and floor (they only compute 10 ** precision, a float power) and a TypeError for round()
    const bool prec_float = is_val<value_float>(vprec);
    if (!vprec->is_undefined() && !prec_none && !prec_float && !is_intlike(vprec)) fail("TypeError: '" + vprec->type() + "' object cannot be interpreted as an integer");
    std::string method = "common";
    if (!vmeth->is_undefined()) {
        if (!is_val<value_string>(vmeth)) fail("FilterArgumentError: method must be common, ceil or floor");
        method = vmeth->as_string().str();
    }
    if (method != "common" && method != "ceil" && method != "floor") fail("FilterArgumentError: method must be common, ceil or floor");
    if (method != "common" && (prec_undef || input->is_undefined())) fail("UndefinedError: an undefined value used in `value * 10 ** precision`");
    if (prec_undef) fail("TypeError: type Undefined cannot be interpreted as an integer");
    if (prec_float && method == "common") fail("TypeError: 'float' object cannot be interpreted as an integer");
    const long nd = vprec->is_undefined() || prec_none || prec_float ? 0 : static_cast<long>(vprec->as_int());
    if (input->is_undefined()) fail("TypeError: type Undefined doesn't define __round__ method");
    if (!is_intlike(input) && !is_val<value_float>(input)) fail("TypeError: type " + input->type() + " doesn't define __round__ method");

    if (method != "common" && prec_none) fail("TypeError: unsupported operand type(s) for ** or pow(): 'int' and 'NoneType'");
    if (method == "common" && prec_none) {
        if (is_intlike(input)) return mk_val<value_int>(input->as_int());
        const double f = input->as_float();
        if (std::isnan(f)) fail("ValueError: cannot convert float NaN to integer");
        if (std::isinf(f)) fail("OverflowError: cannot convert float infinity to integer");
        const double r = std::nearbyint(f);
        if (r >= 9223372036854775808.0 || r < -9223372036854775808.0) fail("OverflowError: integer beyond 64 bits (kjinja integers are int64)");
        return mk_val<value_int>(static_cast<int64_t>(r));
    }
    if (method == "common") {
        if (is_val<value_float>(input)) return mk_val<value_float>(round_double(input->as_float(), nd));
        const int64_t x = input->as_int();
        if (nd >= 0) return mk_val<value_int>(x);
        // an int rounded to tens, hundreds, ...: ties to even
        if (nd < -38) return mk_val<value_int>(0);
        __int128 p = 1;
        for (long i = 0; i < -nd; i++) p *= 10;
        __int128 q = static_cast<__int128>(x) / p, r = static_cast<__int128>(x) % p;
        const __int128 ar = r < 0 ? -r : r;
        if (ar * 2 > p || (ar * 2 == p && (q & 1))) q += x < 0 ? -1 : 1;
        const __int128 res = q * p;
        if (res > INT64_MAX || res < INT64_MIN) fail("OverflowError: integer beyond 64 bits (kjinja integers are int64)");
        return mk_val<value_int>(static_cast<int64_t>(res));
    }
    // ceil / floor: func(value * 10 ** precision) / 10 ** precision, a true division, so always a float
    const bool ceil_mode = method == "ceil";
    // an int with nd >= 0: v * 10**nd / 10**nd is exactly v in Python's big integers, and the true division rounds to the double nearest to v
    if (prec_float) {   // 10 ** 1.5 is the float power; value * it, math.ceil / math.floor of that (an int), divided by it
        const double p = vprec->as_float();
        double scale;
        if (std::isnan(p)) scale = p;
        else if (p == std::floor(p) && p >= -22 && p <= 22) scale = std::strtod(("1e" + std::to_string(static_cast<long>(p))).c_str(), nullptr);
        else scale = std::pow(10.0, p);
        if (std::isinf(scale) && std::isfinite(p)) fail("OverflowError: (34, 'Numerical result out of range')");
        const double prod = input->as_float() * scale;
        if (std::isnan(prod)) fail("ValueError: cannot convert float NaN to integer");
        if (std::isinf(prod)) fail("OverflowError: cannot convert float infinity to integer");
        const double r = ceil_mode ? std::ceil(prod) : std::floor(prod);
        if (scale == 0.0) fail("ZeroDivisionError: float division by zero");
        return mk_val<value_float>((r == 0.0 ? 0.0 : r) / scale);
    }
    if (is_intlike(input) && nd >= 0) return mk_val<value_float>(input->as_float());
    // Python multiplies and divides by the exact 10 ** nd (a float only when nd < 0); a double holds 10 ** nd exactly up to 10 ** 22
    if (nd > 22) fail("OverflowError: round(.., " + std::to_string(nd) + ", '" + method + "') needs integers beyond 64 bits (kjinja integers are int64)");
    const double scale = std::strtod(("1e" + std::to_string(nd)).c_str(), nullptr);
    const double prod = input->as_float() * scale;
    if (std::isnan(prod)) fail("ValueError: cannot convert float NaN to integer");
    if (std::isinf(prod)) fail("OverflowError: cannot convert float infinity to integer");
    const double r = ceil_mode ? std::ceil(prod) : std::floor(prod);
    // math.ceil gives an int, so -0.0 and -0.5 become 0 and the quotient is +0.0; beyond int64 the double r is still exact
    return mk_val<value_float>((r == 0.0 ? 0.0 : r) / scale);
}

} // namespace jinja
