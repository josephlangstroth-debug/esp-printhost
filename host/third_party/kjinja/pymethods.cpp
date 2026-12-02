// SPDX-License-Identifier: GPL-3.0-only
// See pymethods.h. Behaviour is CPython 3.12's; host/tools/kjinja_gen_py_tests.py compares with the real thing.
// Known approximations: upper/lower/title/isalpha work for ASCII, Latin-1, Greek and Cyrillic letters only, the
// whitespace set is CPython's, dict views (keys, values, items) are lists, sort(key=...) takes a function value.
#include "pymethods.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <map>
#include <stdexcept>

#include "pyfmt.h"
#include "unicode_min.h"
#include "unicode_numeric.h"

namespace jinja {

std::string py_type_name(const value & v) {
    switch (v->kind) {
        case value_kind::INTEGER: return "int";
        case value_kind::REAL: return "float";
        case value_kind::STRING: return "str";
        case value_kind::BOOLEAN: return "bool";
        case value_kind::ARRAY:
            switch (array_seq(v)) {
                case value_array_t::SEQ_GENERATOR: return "generator";
                case value_array_t::SEQ_DICT_VIEW: return "dict_keys";
                case value_array_t::SEQ_RANGE: return "range";
                default: return "list";
            }
        case value_kind::TUPLE: return "tuple";
        case value_kind::OBJECT: return cast_val<value_object>(v)->is_namespace ? "Namespace" : "dict";
        case value_kind::NONE: return "NoneType";
        case value_kind::UNDEFINED: return "Undefined";
        case value_kind::FUNCTION: return "function";
        default: return "object";
    }
}

namespace {

[[noreturn]] void fail(const std::string & what) { throw std::runtime_error(what); }

bool is_intlike(const value & v) { return is_val<value_int>(v) || is_val<value_bool>(v); }

// ---- arguments ----------------------------------------------------------------------------------

struct Args {
    value self;
    std::vector<value> pos;
    std::vector<std::pair<std::string, value>> kw;
    context * ctx = nullptr;
    explicit Args(const func_args & a) : ctx(&a.ctx) {
        bool first = true;
        for (const auto & x : a.get_args()) {
            if (first) { self = x; first = false; continue; }
            if (auto * k = cast_val<value_kwarg>(x)) kw.emplace_back(k->key, k->val); else pos.push_back(x);
        }
    }
    // the argument number i, or the keyword `name`, or nullptr
    value get(size_t i, const char * name = nullptr) const {
        if (name) for (const auto & k : kw) if (k.first == name) {
            if (i < pos.size()) fail(std::string("TypeError: argument for the method given by name ('") + name + "') and position (" + std::to_string(i + 1) + ")");
            return k.second;
        }
        if (i < pos.size()) return pos[i];
        return nullptr;
    }
    void check(const char * fname, size_t lo, size_t hi, std::initializer_list<const char *> names = {}) const {
        if (pos.size() < lo) fail(std::string("TypeError: ") + fname + "() missing required argument");
        if (pos.size() > hi) fail(std::string("TypeError: ") + fname + "() takes at most " + std::to_string(hi) + " arguments (" + std::to_string(pos.size()) + " given)");
        for (const auto & k : kw) {
            if (std::find_if(names.begin(), names.end(), [&](const char * n) { return k.first == n; }) == names.end()) {
                fail(std::string("TypeError: ") + fname + "() got an unexpected keyword argument '" + k.first + "'");
            }
        }
    }
};

value none() { return mk_val<value_none>(); }
value mk_str(const std::string & s) { return mk_val<value_string>(s); }
value mk_int(int64_t v) { return mk_val<value_int>(v); }
value mk_bool(bool v) { return mk_val<value_bool>(v); }

int64_t need_int(const value & v) {
    if (!is_intlike(v)) fail("TypeError: '" + py_type_name(v) + "' object cannot be interpreted as an integer");
    return v->as_int();
}

std::string need_str(const value & v) {
    if (!is_val<value_string>(v)) fail("TypeError: must be str, not " + py_type_name(v));
    return v->as_string().str();
}

// ---- code points ----------------------------------------------------------------------------------

std::u32string to32(const std::string & s) {
    std::u32string out;
    for (size_t i = 0; i < s.size();) {
        const auto p = common_parse_utf8_codepoint(s, i);
        if (p.status != utf8_parse_result::SUCCESS || p.bytes_consumed == 0) { out += static_cast<char32_t>(0xFFFD); i++; continue; }
        out += static_cast<char32_t>(p.codepoint);
        i += p.bytes_consumed;
    }
    return out;
}

std::string to8(const std::u32string & s) {
    std::string out;
    for (char32_t c : s) out += common_unicode_cpt_to_utf8(static_cast<uint32_t>(c));
    return out;
}

bool is_space(char32_t c) {
    return (c >= 9 && c <= 13) || (c >= 0x1c && c <= 0x20) || c == 0x85 || c == 0xa0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200a) ||
           c == 0x2028 || c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
}

// Latin Extended-A (U+0100-U+017F) pairs the way the Unicode tables have them: +1 for a capital whose small letter is the next
// code point, -1 for such a small letter, 0 for none (U+0130, U+0131, U+0138, U+0149, U+0178, U+017F are handled by name)
int lat_ext_a(char32_t c) {
    if (c < 0x100 || c > 0x17f) return 0;
    if (c <= 0x12f) return (c & 1) ? -1 : 1;
    if (c == 0x130 || c == 0x131) return 0;
    if (c <= 0x137) return (c & 1) ? -1 : 1;
    if (c == 0x138) return 0;
    if (c <= 0x148) return (c & 1) ? 1 : -1;
    if (c == 0x149) return 0;
    if (c <= 0x177) return (c & 1) ? -1 : 1;
    if (c == 0x178) return 0;
    if (c <= 0x17e) return (c & 1) ? 1 : -1;
    return 0;
}
// lower case letters that have no single-character upper case (they are cased, islower() is true)
bool lower_only(char32_t c) { return c == 0xdf || c == 0xaa || c == 0xba || c == 0x138 || c == 0x149; }

char32_t to_upper(char32_t c) {
    if (c >= 'a' && c <= 'z') return c - 32;
    if (c < 0x80) return c;
    if (c == 0xb5) return 0x39c;
    if (c == 0x131) return 'I';
    if (c == 0x17f) return 'S';
    if (lat_ext_a(c) < 0) return c - 1;
    if ((c >= 0xe0 && c <= 0xfe && c != 0xf7)) return c - 32;
    if (c == 0xff) return 0x178;
    if (c >= 0x3b1 && c <= 0x3c9 && c != 0x3c2) return c - 32;
    if (c == 0x3c2) return 0x3a3;
    if (c >= 0x430 && c <= 0x44f) return c - 32;
    if (c >= 0x450 && c <= 0x45f) return c - 80;
    return c;
}

char32_t to_lower(char32_t c) {
    if (c >= 'A' && c <= 'Z') return c + 32;
    if (c < 0x80) return c;
    if ((c >= 0xc0 && c <= 0xde && c != 0xd7)) return c + 32;
    if (c == 0x178) return 0xff;
    if (c == 0x130) return 'i';
    if (lat_ext_a(c) > 0) return c + 1;
    if (c >= 0x391 && c <= 0x3a9 && c != 0x3a2) return c + 32;
    if (c >= 0x410 && c <= 0x42f) return c + 32;
    if (c >= 0x400 && c <= 0x40f) return c + 80;
    return c;
}

bool is_cased(char32_t c) { return to_upper(c) != c || to_lower(c) != c || lower_only(c); }
bool is_lower_c(char32_t c) { return to_upper(c) != c || lower_only(c); }
bool is_upper_c(char32_t c) { return to_lower(c) != c; }
bool is_digit_c(char32_t c) { return c >= '0' && c <= '9'; }
bool is_decimal_py(char32_t c) { return c < 0x80 ? is_digit_c(c) : in_cp_ranges(kDecimal, c); }                  // str.isdecimal: the Unicode decimal digits (category Nd)
bool is_digit_py(char32_t c) { return c < 0x80 ? is_digit_c(c) : in_cp_ranges(kDigit, c); }                      // str.isdigit: also the superscripts, circled digits
bool is_numeric_py(char32_t c) { return c < 0x80 ? is_digit_c(c) : in_cp_ranges(kNumeric, c); }                  // str.isnumeric: also fractions, roman and CJK numerals
// code points the coarse letter test below would take for letters but that are marks, modifier symbols or format characters
bool not_a_letter(char32_t c) {
    return (c >= 0x2c2 && c <= 0x2c5) || (c >= 0x2d2 && c <= 0x2df) || (c >= 0x2e5 && c <= 0x2eb) || c == 0x2ed || (c >= 0x2ef && c <= 0x36f) ||
           (c >= 0x483 && c <= 0x489) || c == 0x180e || (c >= 0xd800 && c <= 0xf8ff) || (c >= 0xfe00 && c <= 0xfe0f) || (c >= 0xfe20 && c <= 0xfe2f) ||
           c == 0xfeff || (c >= 0xfff9 && c <= 0xfffc) || c == 0xfffe || c == 0xffff;
}
bool is_alpha_c(char32_t c) {
    if (not_a_letter(c) || (c >= 0x80 && in_cp_ranges(kDigit, c))) return false;
    return is_cased(c) || (c >= 0xaa && c != 0xd7 && c != 0xf7 && !is_space(c) && !(c >= 0xb2 && c <= 0xb9 && c != 0xb5 && c != 0xba) && !(c >= 0xbc && c <= 0xbe) &&
           !(c >= 0x2000 && c <= 0x2bff) && !(c >= 0x3000 && c <= 0x303f) && c < 0x1f000 && c != 0xab && c != 0xbb && c != 0xa1 && c != 0xbf && !(c >= 0xa2 && c <= 0xa9) &&
           !(c >= 0xac && c <= 0xb1) && c != 0xb4 && c != 0xb6 && c != 0xb7 && c != 0xb8);
}

std::u32string upper32(const std::u32string & s) {
    std::u32string out;
    for (char32_t c : s) { if (c == 0xdf) { out += U"SS"; } else if (c == 0x149) { out += U"\u02bcN"; } else { out += to_upper(c); } }
    return out;
}
// Unicode Case_Ignorable (Word_Break MidLetter, MidNumLet, Single_Quote, and the categories Mn, Me, Cf, Lm, Sk) for the code points kjinja knows:
// ASCII, Latin-1, the spacing and combining diacritics, Greek and Cyrillic marks, the general punctuation and format characters, variation
// selectors and tags. Marks of other scripts are not in the table (a Final_Sigma context needs only the ones between two Greek letters).
bool case_ignorable(char32_t c) {
    switch (c) {
        case 0x27: case 0x2e: case 0x3a: case 0x5e: case 0x60: case 0xa8: case 0xad: case 0xaf: case 0xb4: case 0xb7: case 0xb8:
        case 0x374: case 0x375: case 0x37a: case 0x384: case 0x385: case 0x387: case 0x559: case 0x55f: case 0x5f4: case 0x61c: case 0x180e:
        case 0x2018: case 0x2019: case 0x2024: case 0x2027: case 0xfeff: case 0xfe13: case 0xfe52: case 0xfe55: case 0xff07: case 0xff0e: case 0xff1a:
        case 0xe0001: return true;
        default: break;
    }
    return (c >= 0x2b0 && c <= 0x36f) || (c >= 0x483 && c <= 0x489) || (c >= 0x1ab0 && c <= 0x1aff) || (c >= 0x1dc0 && c <= 0x1dff) ||
           (c >= 0x200b && c <= 0x200f) || (c >= 0x202a && c <= 0x202e) || (c >= 0x2060 && c <= 0x2064) || (c >= 0x2066 && c <= 0x206f) ||
           (c >= 0x20d0 && c <= 0x20f0) || (c >= 0xfe00 && c <= 0xfe0f) || (c >= 0xfe20 && c <= 0xfe2f) || (c >= 0xe0020 && c <= 0xe007f) ||
           (c >= 0xe0100 && c <= 0xe01ef);
}
// the lower case of s[i] inside the whole string s (CPython lower_ucs4): a capital sigma is the final sigma U+03C2 when a cased letter
// comes before it and no cased letter after it, case-ignorable characters being skipped on both sides
void lower_at(const std::u32string & s, size_t i, std::u32string & out) {
    if (s[i] == 0x3a3) {
        size_t j = i;
        bool before = false, after = false;
        while (j > 0) { j--; if (!case_ignorable(s[j])) { before = is_cased(s[j]); break; } }
        if (before) {
            for (j = i + 1; j < s.size(); j++) if (!case_ignorable(s[j])) { after = is_cased(s[j]); break; }
        }
        out += static_cast<char32_t>(before && !after ? 0x3c2 : 0x3c3);
    } else if (s[i] == 0x130) out += U"i\u0307";
    else out += to_lower(s[i]);
}
std::u32string lower32(const std::u32string & s) {
    std::u32string out;
    for (size_t i = 0; i < s.size(); i++) lower_at(s, i, out);
    return out;
}
// the title case of a character (str.title, str.capitalize): U+00DF is "Ss"; the rest as the upper case
std::u32string title_of(char32_t c) { return c == 0xdf ? std::u32string(U"Ss") : upper32(std::u32string(1, c)); }

// Python's slice bounds for s[start:end] of a sequence of length len
void clamp_bounds(int64_t len, int64_t & start, int64_t & end) {
    if (start < 0) { start += len; if (start < 0) start = 0; }
    if (end < 0) { end += len; if (end < 0) end = 0; }
    if (end > len) end = len;
    if (start > len) start = len + 1;   // beyond the end: nothing matches
}

value list_of(std::vector<value> && v) { return mk_val<value_array>(std::move(v)); }
value tuple_of(std::vector<value> && v) { return mk_val<value_tuple>(std::move(v)); }

// the elements of an iterable argument: list, tuple, dict (its keys), str (its characters)
std::vector<value> iter_values(const value & v) {
    if (is_val<value_array>(v)) return array_seq(v) == value_array_t::SEQ_GENERATOR ? py_take_all(v)->as_array() : v->as_array();
    if (is_val<value_object>(v)) {
        if (cast_val<value_object>(v)->is_namespace) fail("TypeError: 'Namespace' object is not iterable");
        if (cast_val<value_object>(v)->is_loop) fail("NotImplementedError: iterating the loop object (Jinja2 hands out the remaining (item, loop) pairs and consumes them from the loop) is not supported");
        std::vector<value> out;
        for (const auto & kv : v->as_ordered_object()) out.push_back(kv.first);
        return out;
    }
    if (is_val<value_string>(v)) {
        std::vector<value> out;
        for (const auto & ch : utf8_chars(v->as_string().str())) out.push_back(mk_str(ch));
        return out;
    }
    if (v->is_undefined()) return {};
    fail("TypeError: '" + py_type_name(v) + "' object is not iterable");
}

} // namespace

int py_num_cmp(const value & a, const value & b) {
    const bool af = is_val<value_float>(a), bf = is_val<value_float>(b);
    if (af && bf) {
        const double x = a->as_float(), y = b->as_float();
        return std::isnan(x) || std::isnan(y) ? 2 : x < y ? -1 : x > y ? 1 : 0;
    }
    if (!af && !bf) { const int64_t x = a->as_int(), y = b->as_int(); return x < y ? -1 : x > y ? 1 : 0; }
    if (bf) return cmp_int_double(a->as_int(), b->as_float());
    const int c = cmp_int_double(b->as_int(), a->as_float());
    return c == 2 ? 2 : -c;
}

int py_compare(const value & a, const value & b) {
    // Jinja2's default Undefined fails every ordering comparison (and Python's would on None)
    if (a->is_undefined() || b->is_undefined()) fail("UndefinedError: an undefined value cannot be ordered");
    auto numeric = [](const value & v) { return is_intlike(v) || is_val<value_float>(v); };
    if (numeric(a) && numeric(b)) {
        if (is_intlike(a) && is_intlike(b)) {
            const int64_t x = a->as_int(), y = b->as_int();
            return x < y ? -1 : x > y ? 1 : 0;
        }
        const int c = py_num_cmp(a, b);
        return c == 2 ? 0 : c;
    }
    if (is_val<value_string>(a) && is_val<value_string>(b)) {
        const int c = a->as_string().str().compare(b->as_string().str());   // UTF-8 byte order is code point order
        return c < 0 ? -1 : c > 0 ? 1 : 0;
    }
    if (array_seq(a) == value_array_t::SEQ_DICT_VIEW && array_seq(b) == value_array_t::SEQ_DICT_VIEW && cast_val<value_array>(a)->aux[0] != 1 && cast_val<value_array>(b)->aux[0] != 1) {
        // keys and items views compare as sets: -1 only for a proper subset, 1 for a proper superset, 0 for equal or unordered (`<` is False
        // both ways, which is all a sort or a list comparison asks)
        const auto & x = a->as_array();
        const auto & y = b->as_array();
        auto subset = [](const std::vector<value> & p, const std::vector<value> & q) {
            for (const auto & e : p) { bool f = false; for (const auto & g : q) if (py_equal_elem(e, g)) { f = true; break; } if (!f) return false; }
            return true;
        };
        if (x.size() < y.size() && subset(x, y)) return -1;
        if (x.size() > y.size() && subset(y, x)) return 1;
        return 0;
    }
    if (is_val<value_array>(a) && is_val<value_array>(b) && a->kind == b->kind && array_seq(a) == value_array_t::SEQ_LIST && array_seq(b) == value_array_t::SEQ_LIST) {   // a range, a generator and a view have no ordering of this kind
        const auto & x = a->as_array();
        const auto & y = b->as_array();
        for (size_t i = 0; i < x.size() && i < y.size(); i++) {
            if (!py_equal(x[i], y[i])) return py_compare(x[i], y[i]);
        }
        return x.size() < y.size() ? -1 : x.size() > y.size() ? 1 : 0;
    }
    fail("TypeError: '<' not supported between instances of '" + py_type_name(a) + "' and '" + py_type_name(b) + "'");
}

// What a container's comparison does for its elements: the same object is equal to itself (`x in [x]` and `[x] == [x]` are True for a
// nan x), while the plain operator `x == x` is False
bool py_equal_elem(const value & a, const value & b) { return a.get() == b.get() || py_equal(a, b); }

// Python's `a == b` for the value kinds a template holds
bool py_equal(const value & a, const value & b) {
    auto numeric = [](const value & v) { return is_intlike(v) || is_val<value_float>(v); };
    if (numeric(a) && numeric(b)) {
        return py_num_cmp(a, b) == 0;
    }
    if (is_val<value_string>(a) && is_val<value_string>(b)) return a->as_string().str() == b->as_string().str();
    if (a->is_none() && b->is_none()) return true;
    if (a->is_undefined() && b->is_undefined()) return true;
    if (is_val<value_func>(a) && is_val<value_func>(b) && a.get() == b.get()) return true;   // a macro equals itself
    if (is_val<value_func>(a) && is_val<value_func>(b) && cast_val<value_func>(a)->class_like() && cast_val<value_func>(b)->class_like()) return cast_val<value_func>(a)->name == cast_val<value_func>(b)->name;
    if (is_val<value_array>(a) && is_val<value_array>(b) && a->kind == b->kind) {
        if (array_seq(a) != array_seq(b)) return false;   // a range, a dict view and a generator are never equal to a list
        if (array_seq(a) == value_array_t::SEQ_GENERATOR) return a.get() == b.get();
        if (array_seq(a) == value_array_t::SEQ_DICT_VIEW) {
            // a values() view has no __eq__ (two views are equal only when they are the same object); keys() and items() views are
            // set-like and equal when they hold the same elements in any order (also a keys view and an items view: they compare as sets)
            const auto ka = cast_val<value_array>(a)->aux[0], kb = cast_val<value_array>(b)->aux[0];
            if (ka == 1 || kb == 1) return a.get() == b.get();
            (void) ka; (void) kb;   // keys and items views are both sets: {} keys() == {} items(), and (1,) as a key equals the item (1,)
            const auto & p = a->as_array();
            const auto & q = b->as_array();
            if (p.size() != q.size()) return false;
            for (const auto & e : p) { bool f = false; for (const auto & g : q) if (py_equal_elem(e, g)) { f = true; break; } if (!f) return false; }
            return true;
        }
        const auto & x = a->as_array();
        const auto & y = b->as_array();
        if (x.size() != y.size()) return false;
        for (size_t i = 0; i < x.size(); i++) if (!py_equal_elem(x[i], y[i])) return false;
        return true;
    }
    if (is_val<value_object>(a) && is_val<value_object>(b)) {
        if (cast_val<value_object>(a)->is_namespace || cast_val<value_object>(b)->is_namespace || cast_val<value_object>(a)->is_status || cast_val<value_object>(b)->is_status) return a.get() == b.get();   // identity
        const auto & x = a->as_ordered_object();
        const auto & y = b->as_ordered_object();
        if (x.size() != y.size()) return false;
        for (const auto & kv : x) {
            bool found = false;
            for (const auto & kw : y) if (py_equal_elem(kv.first, kw.first)) { found = py_equal_elem(kv.second, kw.second); break; }
            if (!found) return false;
        }
        return true;
    }
    return false;
}

namespace {

// hash() raises TypeError for a list or a dict, also inside a tuple
void need_hashable(const value & v) {
    if (is_val<value_tuple>(v)) { for (const auto & x : v->as_array()) need_hashable(x); return; }
    if (is_val<value_array>(v) && !is_val<value_tuple>(v)) {   // a range, a generator and a values() view are hashable (by items, identity, identity)
        const auto sq = array_seq(v);
        if (sq == value_array_t::SEQ_RANGE || sq == value_array_t::SEQ_GENERATOR || (sq == value_array_t::SEQ_DICT_VIEW && cast_val<value_array>(v)->aux[0] == 1)) return;
    }
    if (is_val<value_array>(v) || is_val<value_object>(v)) fail("TypeError: unhashable type: '" + py_type_name(v) + "'");
}

// Jinja2's _prepare_attribute_parts(attr): None is no path, a string is split at '.' with all-digit parts as ints, anything else
// is one part
std::vector<value> attr_parts(const value & attribute) {
    std::vector<value> parts;
    if (!attribute || attribute->is_none()) return parts;   // an Undefined attribute is one part (nothing has it: every item gives Undefined)
    if (!is_val<value_string>(attribute)) { parts.push_back(attribute); return parts; }
    const std::string s = attribute->as_string().str();
    size_t b = 0;
    for (;;) {
        const size_t e = s.find('.', b);
        const std::string part = s.substr(b, e == std::string::npos ? std::string::npos : e - b);
        // `int(x) if x.isdigit() else x`: str.isdigit is Unicode (Arabic-Indic digits are ints, a superscript digit passes isdigit and then
        // int() refuses it)
        bool digits = !part.empty();
        bool all_decimal = true;
        for (const char32_t c : to32(part)) { if (!is_digit_py(c)) { digits = false; break; } if (!is_decimal_py(c)) all_decimal = false; }
        if (digits && !all_decimal) fail("ValueError: invalid literal for int() with base 10: " + value_to_string_repr(mk_val<value_string>(part)));
        const std::string ascii = digits ? py_decimal_digits_to_ascii(part) : part;
        if (digits && ascii.size() < 19) parts.push_back(mk_val<value_int>(std::stoll(ascii))); else parts.push_back(mk_val<value_string>(part));
        if (e == std::string::npos) break;
        b = e + 1;
    }
    return parts;
}

// the attribute= argument of a filter, or no path when it was not passed (an Undefined that WAS passed is a path of one part)
std::vector<value> attr_arg(const func_args & args, size_t pos) {
    value v = py_arg_or_null(args, "attribute", pos);
    return v ? attr_parts(v) : std::vector<value>();
}

// ignore_case(environment.getitem(...)) along a path: Undefined where an item or key is missing
value attr_key(const value & item, const std::vector<value> & parts, bool case_sensitive, const value & default_value = nullptr) {
    value cur = item;
    for (const auto & part : parts) {
        value next = mk_val<value_undefined>();
        const bool no_getitem = is_val<value_array>(cur) && (array_seq(cur) == value_array_t::SEQ_GENERATOR || array_seq(cur) == value_array_t::SEQ_DICT_VIEW);   // an iterator has no element 0
        if (!no_getitem && (is_val<value_array>(cur) || is_val<value_string>(cur)) && is_intlike(part)) {
            const std::vector<value> els = is_val<value_string>(cur) ? iter_values(cur) : cur->as_array();
            int64_t i = part->as_int();
            if (i < 0) i += static_cast<int64_t>(els.size());
            if (i >= 0 && i < static_cast<int64_t>(els.size())) next = els[static_cast<size_t>(i)];
        } else if (is_val<value_object>(cur)) {
            for (const auto & kv : cur->as_ordered_object()) if (py_equal(kv.first, part)) { next = kv.second; break; }
        } else if (cur->is_undefined()) {
            fail("UndefinedError: an attribute of an undefined value");
        }
        if (next->is_undefined() && is_val<value_string>(part) && !cur->is_undefined()) {   // environment.getitem falls back to getattr
            if (value m = py_get_attr(cur, part->as_string().str())) next = m;
        }
        cur = next;
        if (default_value && default_value->as_bool() && cur->is_undefined()) cur = default_value;
    }
    if (!case_sensitive && is_val<value_string>(cur)) cur = mk_val<value_string>(to8(lower32(to32(cur->as_string().str()))));
    return cur;
}

bool flag(const value & v) { return v && !v->is_undefined() && v->as_bool(); }

} // namespace

value py_attr_value(const value & item, const value & attribute, const value & default_value) {
    return attr_key(item, attr_parts(attribute), true, default_value);
}

value py_filter_join(const value & input, const func_args & args) {
    args.ensure_kwargs({"d", "attribute"});
    args.ensure_count(0, 2);
    const value d = args.get_kwarg_or_pos("d", 0);
    const std::vector<value> path = attr_arg(args, 1);
    const std::string delim = d->is_undefined() ? "" : value_to_py_str(d);
    std::string out;
    bool first = true;
    for (const auto & x : iter_values(input)) {
        if (!first) out += delim;
        first = false;
        out += value_to_py_str(attr_key(x, path, true));
    }
    return mk_val<value_string>(out);
}

value py_filter_abs(const value & input) {
    if (is_val<value_float>(input)) return mk_val<value_float>(std::fabs(input->as_float()));
    if (is_intlike(input)) {
        const int64_t x = input->as_int();
        if (x == INT64_MIN) fail("OverflowError: integer overflow (kjinja integers are 64-bit)");
        return mk_val<value_int>(x < 0 ? -x : x);
    }
    fail("TypeError: bad operand type for abs(): '" + py_type_name(input) + "'");
}

value py_filter_title(const value & input) {
    // do_title: "".join(item[0].upper() + item[1:].lower() for item in re.split(r"([-\s(\{\[<]+)", s) if item): the lower case of a
    // word's tail is taken on the tail alone, so a Final_Sigma context never reaches back over the first letter of the word
    const std::u32string s = to32(value_to_py_str(input));
    std::u32string out;
    size_t i = 0;
    while (i < s.size()) {
        const bool sep = s[i] == '-' || s[i] == '(' || s[i] == '{' || s[i] == '[' || s[i] == '<' || is_space(s[i]);
        size_t j = i;
        while (j < s.size() && (s[j] == '-' || s[j] == '(' || s[j] == '{' || s[j] == '[' || s[j] == '<' || is_space(s[j])) == sep) j++;
        const std::u32string item = s.substr(i, j - i);
        out += upper32(item.substr(0, 1)) + lower32(item.substr(1));
        i = j;
    }
    return mk_val<value_string>(to8(out));
}


namespace {

std::string url_quote(const std::string & s, bool for_qs) {
    // urllib.parse.quote_from_bytes(bytes, safe=b'' if for_qs else b'/') as Jinja2's unicode_urlencode uses it
    std::string out;
    static const char * hex = "0123456789ABCDEF";
    for (unsigned char c : s) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-' || c == '~' || (!for_qs && c == '/')) out += static_cast<char>(c);
        else if (for_qs && c == ' ') out += '+';
        else { out += '%'; out += hex[c >> 4]; out += hex[c & 15]; }
    }
    return out;
}

value call_method(const value & self, const std::string & name, std::vector<value> args, context & ctx) {
    func_args fa(ctx);
    for (const auto & a : args) fa.push_back(a);
    value m = py_get_attr(self, name);
    return m->invoke(fa);
}

// pos and keyword arguments of a filter, in the order of its parameters
// str.splitlines() without keepends: the line boundaries are \n \r \r\n \v \f \x1c-\x1e \x85 U+2028 U+2029
std::vector<std::u32string> splitlines_plain(const std::u32string & s) {
    std::vector<std::u32string> out;
    size_t i = 0;
    while (i < s.size()) {
        size_t j = i;
        while (j < s.size() && !(s[j] == '\n' || s[j] == '\r' || s[j] == 0xb || s[j] == 0xc || (s[j] >= 0x1c && s[j] <= 0x1e) || s[j] == 0x85 || s[j] == 0x2028 || s[j] == 0x2029)) j++;
        out.push_back(s.substr(i, j - i));
        if (j < s.size()) j += (s[j] == '\r' && j + 1 < s.size() && s[j + 1] == '\n') ? 2 : 1;
        i = j;
    }
    return out;
}

struct FArgs {
    std::vector<value> pos;
    std::vector<std::pair<std::string, value>> kw;
    explicit FArgs(const func_args & a) {
        for (const auto & x : a.get_args()) { if (auto * k = cast_val<value_kwarg>(x)) kw.emplace_back(k->key, k->val); else pos.push_back(x); }
    }
    // parameter i named `name`, or nullptr
    value get(size_t i, const char * name) const {
        for (const auto & k : kw) if (k.first == name) return k.second;
        return i < pos.size() ? pos[i] : nullptr;
    }
    void check(const char * fname, size_t max, std::initializer_list<const char *> names) const {
        if (pos.size() > max) fail(std::string("TypeError: ") + fname + "() takes at most " + std::to_string(max) + " arguments");
        for (const auto & k : kw) if (std::find_if(names.begin(), names.end(), [&](const char * n) { return k.first == n; }) == names.end()) fail(std::string("TypeError: ") + fname + "() got an unexpected keyword argument '" + k.first + "'");
    }
};

} // namespace

bool py_apply_filter(const std::string & name, const value & input, const func_args & args, value & out) {
    FArgs fa(args);
    if (name == "wordcount") {   // len(re.findall(r"\w+", str(value)))
        fa.check("wordcount", 0, {});
        int64_t n = 0;
        bool in_word = false;
        for (char32_t c : to32(value_to_py_str(input))) {
            const bool w = is_alpha_c(c) || is_numeric_py(c) || c == '_' || (c >= 0x660 && c <= 0x669);
            if (w && !in_word) n++;
            in_word = w;
        }
        out = mk_int(n);
        return true;
    }
    if (name == "striptags") {   // Markup(str(value)).striptags(): drop <!-- --> and <tags>, squeeze whitespace, unescape entities
        fa.check("striptags", 0, {});
        const std::string s = value_to_py_str(input);
        std::string plain;
        for (size_t i = 0; i < s.size();) {
            if (s.compare(i, 4, "<!--") == 0) {
                const size_t e = s.find("-->", i + 4);
                if (e != std::string::npos) { i = e + 3; continue; }
            }
            if (s[i] == '<') {
                const size_t e = s.find('>', i + 1);
                if (e != std::string::npos) { i = e + 1; continue; }
            }
            plain += s[i++];
        }
        std::string joined;
        {
            std::u32string cur;
            std::vector<std::u32string> words;
            for (char32_t c : to32(plain)) {
                if (is_space(c)) { if (!cur.empty()) { words.push_back(cur); cur.clear(); } } else cur += c;
            }
            if (!cur.empty()) words.push_back(cur);
            for (size_t i = 0; i < words.size(); i++) joined += (i ? " " : "") + to8(words[i]);
        }
        // Markup.unescape: &name; for every HTML 4 entity name markupsafe knows, &#N; and &#xN; for any code point (a name that is neither is left as it is)
        struct ent { const char * name; uint32_t cp; };
        static const ent entities[] = {
#include "html_entities.inc"
        };
        std::string res;
        for (size_t i = 0; i < joined.size();) {
            if (joined[i] == '&') {
                size_t e = i + 1;
                while (e < joined.size() && joined[e] != '&' && joined[e] != ' ' && joined[e] != ';') e++;   // _entity_re: &([^& ;]+);
                if (e > i + 1 && e < joined.size() && joined[e] == ';') {
                    const std::string nm = joined.substr(i + 1, e - i - 1);
                    const ent * hit = std::lower_bound(std::begin(entities), std::end(entities), nm, [](const ent & x, const std::string & k) { return std::strcmp(x.name, k.c_str()) < 0; });
                    int64_t cp = -1;
                    if (hit != std::end(entities) && nm == hit->name) cp = hit->cp;
                    else if (nm.size() > 1 && nm[0] == '#') {
                        const bool hexa = nm[1] == 'x' || nm[1] == 'X';
                        int64_t v;
                        try { if (py_parse_int(nm.substr(hexa ? 2 : 1), hexa ? 16 : 10, v) && v >= 0 && v <= 0x10ffff && !(v >= 0xd800 && v <= 0xdfff)) cp = v; }
                        catch (const std::runtime_error &) {}   // beyond int64: chr() raises OverflowError, not caught in Python either; kjinja leaves the text
                    }
                    if (cp >= 0) { res += common_unicode_cpt_to_utf8(static_cast<uint32_t>(cp)); i = e + 1; continue; }
                }
            }
            res += joined[i++];
        }
        out = mk_str(res);
        return true;
    }
    if (name == "filesizeformat") {
        fa.check("filesizeformat", 1, {"binary"});
        value vb = fa.get(0, "binary");
        const bool binary = vb && vb->as_bool();
        double bytes;
        if (is_val<value_float>(input) || is_intlike(input)) bytes = input->as_float();
        else if (is_val<value_string>(input)) {
            const std::string t = input->as_string().str();
            if (!py_parse_float(t, bytes)) fail("ValueError: could not convert string to float: " + ("'" + t + "'"));
        } else if (input->is_undefined()) fail("UndefinedError: an undefined value used as a number");
        else fail("TypeError: float() argument must be a string or a real number, not '" + py_type_name(input) + "'");
        const double base = binary ? 1024.0 : 1000.0;
        static const char * dec[] = {"kB", "MB", "GB", "TB", "PB", "EB", "ZB", "YB"};
        static const char * bin[] = {"KiB", "MiB", "GiB", "TiB", "PiB", "EiB", "ZiB", "YiB"};
        auto fmt = [&](const std::string & f, std::vector<value> v) { return py_percent_format(f, tuple_of(std::move(v))); };
        if (bytes == 1) { out = mk_str("1 Byte"); return true; }
        if (bytes < base) { out = mk_str(fmt("%d Bytes", {mk_val<value_float>(bytes)})); return true; }
        // Python: `unit = base ** (i + 2)` is an exact int and `bytes < unit` compares the float with it exactly; the double
        // nearest 10**24 is 999999999999999983222784, BELOW it, so a float equal to that double is still less than the unit
        // (1e24|filesizeformat is '1000.0 ZB'). The other units are exact doubles (10**6 .. 10**21, every power of 1024) or the
        // last one, which is not compared. `base * bytes / unit` divides by the int converted to the nearest double.
        static const double decunit[] = {1e6, 1e9, 1e12, 1e15, 1e18, 1e21, 1e24, 1e27};
        double unit = 1;
        for (int i = 0; i < 8; i++) {
            unit = binary ? std::ldexp(1.0, 10 * (i + 2)) : decunit[i];
            const bool less = (!binary && i == 6) ? bytes <= unit : bytes < unit;
            if (less || i == 7) { out = mk_str(fmt("%.1f %s", {mk_val<value_float>(base * bytes / unit), mk_str(binary ? bin[i] : dec[i])})); return true; }
        }
    }
    if (name == "safe") {   // Markup(value): the text of str(value) (a Markup type is not kept)
        out = is_val<value_string>(input) ? input : mk_str(value_to_py_str(input));
        return true;
    }
    if (name == "upper" || name == "lower" || name == "capitalize") {
        fa.check(name.c_str(), 0, {});
        out = call_method(mk_str(value_to_py_str(input)), name, {}, args.ctx);
        return true;
    }
    if (name == "indent") {   // do_indent(s, width=4, first=False, blank=False, indentfirst=None): (s + "\n").splitlines() re-joined with "\n"
        fa.check("indent", 4, {"width", "first", "blank", "indentfirst"});
        value vw = fa.get(0, "width"), vf = fa.get(1, "first"), vb = fa.get(2, "blank"), vi = fa.get(3, "indentfirst");
        bool first = vf && vf->as_bool();
        if (vi && !vi->is_none()) first = vi->as_bool();
        const bool blank = vb && vb->as_bool();
        if (vw && vw->is_undefined()) fail("UndefinedError: an undefined width cannot multiply ' '");   // ' ' * Undefined: Undefined.__rmul__ raises
        if (vw && !is_intlike(vw)) fail("TypeError: can't multiply sequence by non-int of type '" + py_type_name(vw) + "'");
        const int64_t width = vw ? std::max<int64_t>(vw->as_int(), 0) : 4;
        if (width > 100000000) fail("MemoryError: the indent is too large (kjinja stops at 100 MB)");
        if (input->is_undefined()) fail("UndefinedError: an undefined value cannot be indented");
        if (is_val<value_array>(input)) fail("AttributeError: 'list' object has no attribute 'splitlines'");
        if (!is_val<value_string>(input)) fail("TypeError: unsupported operand type(s) for +=: '" + py_type_name(input) + "' and 'str'");
        const std::u32string indention(static_cast<size_t>(width), U' ');
        std::vector<std::u32string> lines = splitlines_plain(to32(input->as_string().str()) + U"\n");
        std::u32string rv;
        if (blank) {
            for (size_t i = 0; i < lines.size(); i++) rv += (i ? U"\n" + indention : std::u32string()) + lines[i];
        } else {
            rv = lines[0];
            for (size_t i = 1; i < lines.size(); i++) rv += U"\n" + (lines[i].empty() ? std::u32string() : indention) + lines[i];
        }
        if (first) rv = indention + rv;
        out = mk_str(to8(rv));
        return true;
    }
    if (name == "center") {
        fa.check("center", 1, {"width"});
        value w = fa.get(0, "width");
        out = call_method(mk_str(value_to_py_str(input)), "center", {w ? w : mk_int(80)}, args.ctx);
        return true;
    }
    if (name == "truncate") {
        fa.check("truncate", 4, {"length", "killwords", "end", "leeway"});
        value vl = fa.get(0, "length"), vk = fa.get(1, "killwords"), ve = fa.get(2, "end"), vw = fa.get(3, "leeway");
        // do_truncate(env, s, length=255, killwords=False, end='...', leeway=None), in its own order: len(end) and the two asserts
        // first, then len(s) <= length + leeway, and `end` is only joined on when the text is really cut
        const bool num_len = !vl || is_intlike(vl) || is_val<value_float>(vl);
        auto bad_operand = [](const value & v) { fail(v->is_undefined() ? "UndefinedError: " + v->type() + " is undefined" : "TypeError: '>=' not supported between instances of '" + py_type_name(v) + "' and 'int'"); };
        if (!num_len) bad_operand(vl);
        int64_t end_len = 3;
        if (ve) {
            if (is_val<value_string>(ve)) end_len = static_cast<int64_t>(to32(ve->as_string().str()).size());
            else if (is_val<value_array>(ve)) end_len = static_cast<int64_t>(ve->as_array().size());
            else if (is_val<value_object>(ve)) end_len = static_cast<int64_t>(ve->as_ordered_object().size());
            else if (ve->is_undefined()) end_len = 0;
            else fail("TypeError: object of type '" + py_type_name(ve) + "' has no len()");
        }
        const double lengthd = !vl ? 255.0 : is_val<value_float>(vl) ? vl->as_float() : static_cast<double>(vl->as_int());
        const bool kill = vk && vk->as_bool();
        if (!(lengthd >= static_cast<double>(end_len))) fail("AssertionError: expected length >= " + std::to_string(end_len));
        double leewayd = 5.0;
        if (vw && !vw->is_none()) {
            if (!is_intlike(vw) && !is_val<value_float>(vw)) bad_operand(vw);
            leewayd = is_val<value_float>(vw) ? vw->as_float() : static_cast<double>(vw->as_int());
        }
        if (!(leewayd >= 0)) fail("AssertionError: expected leeway >= 0");
        if (!is_val<value_string>(input)) {
            // len(s) <= length + leeway returns the value itself (a list, a tuple, a dict, an Undefined); a longer one cannot be cut and joined with end
            int64_t n;
            if (is_val<value_array>(input)) n = static_cast<int64_t>(input->as_array().size());
            else if (is_val<value_object>(input)) n = static_cast<int64_t>(input->as_ordered_object().size());
            else if (input->is_undefined()) n = 0;
            else fail("TypeError: object of type '" + py_type_name(input) + "' has no len()");
            if (static_cast<double>(n) <= lengthd + leewayd) { out = input; return true; }
            fail(is_val<value_object>(input) ? "TypeError: unhashable type: 'slice'" : "TypeError: can only concatenate " + py_type_name(input) + " (not \"str\") to " + py_type_name(input));
        }
        const std::u32string s = to32(input->as_string().str());
        if (static_cast<double>(s.size()) <= lengthd + leewayd) { out = input; return true; }
        if (vl && is_val<value_float>(vl)) fail("TypeError: slice indices must be integers or None or have an __index__ method");
        const int64_t length = vl ? vl->as_int() : 255;
        std::u32string head = s.substr(0, static_cast<size_t>(std::max<int64_t>(0, length - end_len)));
        if (!kill) { const size_t sp = head.rfind(U' '); if (sp != std::u32string::npos) head = head.substr(0, sp); }
        if (ve && !is_val<value_string>(ve)) fail(ve->is_undefined() ? "UndefinedError: " + ve->type() + " is undefined" : "TypeError: can only concatenate str (not \"" + py_type_name(ve) + "\") to str");
        out = mk_str(to8(head + (ve ? to32(ve->as_string().str()) : std::u32string(U"..."))));
        return true;
    }
    if (name == "escape") {   // markupsafe.escape(str(value)); the Markup type is not kept, its text is what prints
        std::string r;
        for (char c : value_to_py_str(input)) {
            switch (c) {
                case '&': r += "&amp;"; break; case '<': r += "&lt;"; break; case '>': r += "&gt;"; break;
                case '\'': r += "&#39;"; break; case '"': r += "&#34;"; break; default: r += c;
            }
        }
        out = mk_str(r);
        return true;
    }
    if (name == "urlencode") {
        fa.check("urlencode", 0, {});
        if (is_val<value_string>(input) || !(is_val<value_array>(input) || is_val<value_object>(input))) { out = mk_str(url_quote(value_to_py_str(input), false)); return true; }
        std::string r;
        bool first = true;
        auto add = [&](const value & k, const value & v) {
            if (!first) r += "&";
            first = false;
            r += url_quote(value_to_py_str(k), true) + "=" + url_quote(value_to_py_str(v), true);
        };
        if (is_val<value_object>(input)) { for (const auto & kv : input->as_ordered_object()) add(kv.first, kv.second); }
        else for (const auto & item : input->as_array()) {
            const auto els = py_iterate(item);
            if (els.size() != 2) fail("ValueError: not enough values to unpack (expected 2, got " + std::to_string(els.size()) + ")");
            add(els[0], els[1]);
        }
        out = mk_str(r);
        return true;
    }
    if (name == "batch") {
        fa.check("batch", 2, {"linecount", "fill_with"});
        value vl = fa.get(0, "linecount"), vf = fa.get(1, "fill_with");
        if (!vl) fail("TypeError: batch() missing required argument 'linecount'");
        // Jinja2 only compares len(tmp) == linecount: a float that equals the size works, anything else never matches (one row)
        const bool num = is_intlike(vl) || is_val<value_float>(vl);
        auto reached = [&](size_t size) { return num && py_num_cmp(mk_int(static_cast<int64_t>(size)), vl) == 0; };
        std::vector<value> rows, tmp;
        for (const auto & item : iter_values(input)) {
            if (reached(tmp.size())) { rows.push_back(list_of(std::move(tmp))); tmp.clear(); }
            tmp.push_back(item);
        }
        if (!tmp.empty()) {
            if (vf && !vf->is_none()) {
                if (!num) fail("TypeError: '<' not supported between instances of 'int' and '" + py_type_name(vl) + "'");
                if (py_num_cmp(mk_int(static_cast<int64_t>(tmp.size())), vl) < 0) {
                    if (!is_intlike(vl)) fail("TypeError: can't multiply sequence by non-int of type 'float'");
                    while (static_cast<int64_t>(tmp.size()) < vl->as_int()) tmp.push_back(vf);
                }
            }
            rows.push_back(list_of(std::move(tmp)));
        }
        out = list_of(std::move(rows));
        return true;
    }
    if (name == "slice") {
        fa.check("slice", 2, {"slices", "fill_with"});
        value vs = fa.get(0, "slices"), vf = fa.get(1, "fill_with");
        if (!vs) fail("TypeError: slice() missing required argument 'slices'");
        const int64_t slices = need_int(vs);
        const std::vector<value> seq = iter_values(input);
        if (slices == 0) fail("ZeroDivisionError: integer division or modulo by zero");
        const int64_t len = static_cast<int64_t>(seq.size());
        const int64_t per = len / slices, extra = len % slices;
        int64_t offset = 0;
        std::vector<value> res;
        for (int64_t i = 0; i < slices; i++) {
            const int64_t start = offset + i * per;
            if (i < extra) offset++;
            const int64_t end = offset + (i + 1) * per;
            std::vector<value> tmp(seq.begin() + std::min(start, len), seq.begin() + std::min(std::max(end, start), len));
            if (vf && !vf->is_none() && i >= extra) tmp.push_back(vf);
            res.push_back(list_of(std::move(tmp)));
        }
        out = list_of(std::move(res));
        return true;
    }
    if (name == "groupby") {
        fa.check("groupby", 1, {"attribute"});
        value va = fa.get(0, "attribute");
        if (!va) fail("TypeError: groupby() missing required argument 'attribute'");
        const std::vector<value> path = attr_parts(va);
        std::vector<std::pair<value, value>> keyed;
        for (const auto & x : iter_values(input)) keyed.emplace_back(attr_key(x, path, true), x);
        std::stable_sort(keyed.begin(), keyed.end(), [&](const auto & p, const auto & q) { return py_compare(p.first, q.first) < 0; });
        std::vector<value> groups;
        for (size_t i = 0; i < keyed.size();) {
            std::vector<value> members;
            size_t j = i;
            while (j < keyed.size() && py_equal(keyed[j].first, keyed[i].first)) members.push_back(keyed[j++].second);
            value g = tuple_of({keyed[i].first, list_of(std::move(members))});
            static_cast<value_tuple_t *>(g.get())->field_names = {"grouper", "list"};   // Jinja2's _GroupTuple
            groups.push_back(g);
            i = j;
        }
        out = list_of(std::move(groups));
        return true;
    }
    if (name == "attr") {
        fa.check("attr", 1, {"name"});
        value vn = fa.get(0, "name");
        if (!vn) fail("TypeError: attr() missing required argument 'name'");
        // Jinja2's do_attr: getattr(obj, str(name)) only, a dict key is not an attribute; a missing one is Undefined
        const std::string n = value_to_py_str(vn);
        // getattr(Undefined, name): the real attributes (__class__, __len__ ...) work, any other dunder is an AttributeError (so Undefined), anything else UndefinedError
        if (input->is_undefined() && n.compare(0, 2, "__") != 0) fail("UndefinedError: an undefined value has no attribute '" + n + "'");
        value m = py_get_attr(input, n);
        if (!m && is_val<value_object>(input) && cast_val<value_object>(input)->is_namespace) {   // a namespace's attributes are its entries
            value d = mk_val<value_undefined>(n);
            m = input->at(n, d);
            if (m->is_undefined()) m = nullptr;
        }
        out = m ? m : mk_val<value_undefined>(n);
        return true;
    }
    if (name == "random") {   // random.choice(seq): an empty sequence is an Undefined, a dict raises KeyError, a generator has no len()
        fa.check("random", 0, {});
        if (input->is_undefined()) { out = input; return true; }   // len(Undefined) is 0: choice raises IndexError and do_random returns an Undefined
        if (is_val<value_object>(input)) {   // random.choice(d) is d[randrange(len(d))]: an integer key, a KeyError without it; an empty dict is an IndexError first
            const auto n = input->as_ordered_object().size();
            if (n == 0) { out = mk_val<value_undefined>("No random item, sequence was empty."); return true; }
            static uint64_t dstate = 0xD1B54A32D192ED03ull ^ static_cast<uint64_t>(std::time(nullptr));
            dstate ^= dstate << 13; dstate ^= dstate >> 7; dstate ^= dstate << 17;
            const int64_t k = static_cast<int64_t>(dstate % n);
            value missing;
            value hit = input->at(mk_int(k), missing);
            if (!hit) fail("KeyError: " + std::to_string(k));
            out = hit;
            return true;
        }
        if (is_val<value_array>(input) && array_seq(input) != value_array_t::SEQ_LIST && array_seq(input) != value_array_t::SEQ_RANGE) fail("TypeError: object of type '" + py_type_name(input) + "' has no len()");
        if (!is_val<value_array>(input) && !is_val<value_string>(input)) fail("TypeError: object of type '" + py_type_name(input) + "' has no len()");
        const std::vector<value> items = iter_values(input);
        if (items.empty()) { out = mk_val<value_undefined>("No random item, sequence was empty."); return true; }
        static uint64_t state = 0x9E3779B97F4A7C15ull ^ static_cast<uint64_t>(std::time(nullptr));
        state ^= state << 13; state ^= state >> 7; state ^= state << 17;   // xorshift64: a printer needs no better dice
        out = items[static_cast<size_t>(state % items.size())];
        return true;
    }
    if (name == "dictsort") {
        fa.check("dictsort", 3, {"case_sensitive", "by", "reverse"});
        value vc = fa.get(0, "case_sensitive"), vb = fa.get(1, "by"), vr = fa.get(2, "reverse");
        const bool cs = vc && vc->as_bool(), rev = vr && vr->as_bool();
        const std::string by = vb ? value_to_py_str(vb) : "key";
        if (by != "key" && by != "value") fail("FilterArgumentError: You can only sort by either \"key\" or \"value\"");
        if (!is_val<value_object>(input)) fail("AttributeError: '" + py_type_name(input) + "' object has no attribute 'items'");
        std::vector<std::pair<value, value>> items;   // (sort key, (k, v) tuple)
        for (const auto & kv : input->as_ordered_object()) {
            value k = by == "key" ? kv.first : kv.second;
            if (!cs && is_val<value_string>(k)) k = mk_str(to8(lower32(to32(k->as_string().str()))));
            items.emplace_back(k, tuple_of({kv.first, kv.second}));
        }
        std::stable_sort(items.begin(), items.end(), [&](const auto & p, const auto & q) { return rev ? py_compare(q.first, p.first) < 0 : py_compare(p.first, q.first) < 0; });
        std::vector<value> res;
        for (auto & it : items) res.push_back(it.second);
        out = list_of(std::move(res));
        return true;
    }
    return false;
}

std::vector<value> py_iterate(const value & v) { return iter_values(v); }

std::string py_strip_ws(const std::string & s) {
    const std::u32string u = to32(s);
    size_t b = 0, e = u.size();
    while (b < e && is_space(u[b])) b++;
    while (e > b && is_space(u[e - 1])) e--;
    return to8(u.substr(b, e - b));
}

value py_status_get(const value & status, const value & key) {
    value missing;
    const std::string k = py_strip_ws(value_to_py_str(key));
    value & v = status->at(k, missing);
    return v;
}

// {x|sort(reverse=False, case_sensitive=False, attribute=None)}: sorted(value, key=..., reverse=...) is a stable sort
// to a list, and a reverse sort keeps equal items in their original order
value py_filter_sort(const value & input, const func_args & args) {
    args.ensure_kwargs({"reverse", "case_sensitive", "attribute"});
    args.ensure_count(0, 3);
    const bool reverse = flag(args.get_kwarg_or_pos("reverse", 0));
    const bool cs = flag(args.get_kwarg_or_pos("case_sensitive", 1));
    const value attribute = py_arg_or_null(args, "attribute", 2);
    // Jinja2 2.11 sorts by make_multi_attrgetter: the key of an item is a LIST with one entry per comma-separated attribute
    // (always a list, so two None keys or two Undefined keys compare equal and nothing raises)
    std::vector<std::vector<value>> paths;
    if (is_val<value_string>(attribute)) {
        const std::string s = attribute->as_string().str();
        size_t b = 0;
        for (;;) {
            const size_t e = s.find(',', b);
            paths.push_back(attr_parts(mk_val<value_string>(s.substr(b, e == std::string::npos ? std::string::npos : e - b))));
            if (e == std::string::npos) break;
            b = e + 1;
        }
    } else {
        paths.push_back(attr_parts(attribute));
    }
    std::vector<std::pair<value, value>> keyed;   // (key, item)
    for (const auto & x : iter_values(input)) {
        std::vector<value> key;
        for (const auto & path : paths) key.push_back(attr_key(x, path, cs));
        keyed.emplace_back(mk_val<value_array>(std::move(key)), x);
    }
    std::stable_sort(keyed.begin(), keyed.end(), [&](const auto & p, const auto & q) {
        return reverse ? py_compare(q.first, p.first) < 0 : py_compare(p.first, q.first) < 0;
    });
    std::vector<value> out;
    for (auto & kv : keyed) out.push_back(kv.second);
    return mk_val<value_array>(std::move(out));
}

// {x|min(case_sensitive=False, attribute=None)} and |max: the first smallest / largest item, Undefined when empty
value py_filter_minmax(const value & input, const func_args & args, bool want_max) {
    args.ensure_kwargs({"case_sensitive", "attribute"});
    args.ensure_count(0, 2);
    const bool cs = flag(args.get_kwarg_or_pos("case_sensitive", 0));
    const std::vector<value> path = attr_arg(args, 1);
    const std::vector<value> items = iter_values(input);
    if (items.empty()) return mk_val<value_undefined>();
    value best = items[0];
    value best_key = attr_key(items[0], path, cs);
    for (size_t i = 1; i < items.size(); i++) {
        value k = attr_key(items[i], path, cs);
        const int c = py_compare(k, best_key);
        if (want_max ? c > 0 : c < 0) { best = items[i]; best_key = k; }
    }
    return best;
}

namespace {
// Python's `a + b` for what sum() meets: ints (exact, an overflow of kjinja's 64-bit ints is an OverflowError), floats, a str and a
// str, a list and a list, a tuple and a tuple
value sum_add(const value & a, const value & b) {
    if (a->is_undefined() || b->is_undefined()) fail("UndefinedError: an undefined value cannot be added");
    auto num = [](const value & v) { return is_intlike(v) || is_val<value_float>(v); };
    if (num(a) && num(b)) {
        if (is_intlike(a) && is_intlike(b)) {
            int64_t r;
            if (__builtin_add_overflow(a->as_int(), b->as_int(), &r)) fail("OverflowError: integer overflow (kjinja integers are 64-bit)");
            return mk_val<value_int>(r);
        }
        return mk_val<value_float>(a->as_float() + b->as_float());
    }
    if (is_val<value_string>(a) && is_val<value_string>(b)) return mk_val<value_string>(a->as_string().str() + b->as_string().str());
    if (is_val<value_array>(a) && is_val<value_array>(b) && a->kind == b->kind && array_seq(a) == value_array_t::SEQ_LIST && array_seq(b) == value_array_t::SEQ_LIST) {   // a generator, a range or a view cannot be added
        std::vector<value> items = a->as_array();
        items.insert(items.end(), b->as_array().begin(), b->as_array().end());
        if (is_val<value_tuple>(a)) return mk_val<value_tuple>(std::move(items));
        return mk_val<value_array>(std::move(items));
    }
    fail("TypeError: unsupported operand type(s) for +: '" + py_type_name(a) + "' and '" + py_type_name(b) + "'");
}
} // namespace

// Jinja2's do_sum: sum(map(attrgetter, iterable), start), CPython's sum() as a loop of `+` (a bool is an int, a float anywhere makes
// the rest float, a list start concatenates); a str start is a TypeError
value py_filter_sum(const value & input, const func_args & args) {
    args.ensure_kwargs({"attribute", "start"});
    args.ensure_count(0, 2);
    const std::vector<value> path = attr_arg(args, 0);
    value acc = py_arg_or_null(args, "start", 1);
    if (!acc) acc = mk_val<value_int>(0);
    else if (acc->is_undefined()) fail("UndefinedError: an undefined value used as the start of sum()");
    if (is_val<value_string>(acc)) fail("TypeError: sum() can't sum strings [use ''.join(seq) instead]");
    for (const auto & x : iter_values(input)) {
        value v = path.empty() ? x : attr_key(x, path, true);
        acc = sum_add(acc, v);
    }
    if (is_val<value_bool>(acc)) return mk_val<value_bool>(acc->as_bool());
    return acc;
}

// {x|unique(case_sensitive=False, attribute=None)}: the first item of each distinct key, in order (a set of keys)
value py_filter_unique(const value & input, const func_args & args) {
    args.ensure_kwargs({"case_sensitive", "attribute"});
    args.ensure_count(0, 2);
    const bool cs = flag(args.get_kwarg_or_pos("case_sensitive", 0));
    const std::vector<value> path = attr_arg(args, 1);
    std::vector<value> seen, out;
    for (const auto & x : iter_values(input)) {
        value k = attr_key(x, path, cs);
        need_hashable(k);
        bool dup = false;
        for (const auto & s : seen) if (py_equal_elem(s, k)) { dup = true; break; }
        if (!dup) { seen.push_back(k); out.push_back(x); }
    }
    return mk_val<value_array>(std::move(out));
}

namespace {

// ---- dict ---------------------------------------------------------------------------------------

value_object_t & dict_of(const value & v) { return *static_cast<value_object_t *>(v.get()); }
value_array_t & list_ref(const value & v) { return *static_cast<value_array_t *>(v.get()); }

void dict_update_from(value_object_t & d, const value & other) {
    if (other->is_undefined()) fail("UndefinedError: " + other->type() + " has no attribute 'keys'");   // hasattr(x, 'keys') raises for an Undefined
    if (is_val<value_object>(other)) {
        const auto items = other->as_ordered_object();   // a copy: d.update(d) is fine
        for (const auto & kv : items) d.insert(kv.first, kv.second);
        return;
    }
    size_t n = 0;
    for (const auto & it : iter_values(other)) {
        // every item is an iterable of exactly two items (a 2-tuple or list, a 2-character str, a dict of two keys, a range(2)), as in dict(iterable)
        std::vector<value> pair;
        if (is_val<value_array>(it)) pair = array_seq(it) == value_array_t::SEQ_GENERATOR ? py_take_all(it)->as_array() : it->as_array();
        else if (is_val<value_string>(it) || is_val<value_object>(it)) pair = iter_values(it);
        else fail("TypeError: cannot convert dictionary update sequence element #" + std::to_string(n) + " to a sequence");
        if (pair.size() != 2) fail("ValueError: dictionary update sequence element #" + std::to_string(n) + " has length " + std::to_string(pair.size()) + "; 2 is required");
        d.insert(pair[0], pair[1]);
        n++;
    }
}

value dict_method(const value & self, const std::string & name) {
    auto bind = [&](func_handler h) -> value { return mk_val<value_func>(name, std::move(h), self); };
    value_object_t & d = dict_of(self);
    (void) d;
    if (name == "get") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("get", 1, 2);
        value dflt = a.pos.size() > 1 ? a.pos[1] : none();
        return a.self->has_key(a.pos[0]) ? a.self->at(a.pos[0]) : dflt;
    });
    if (name == "__getitem__") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("__getitem__", 1, 1);
        if (!a.self->has_key(a.pos[0])) fail("KeyError: " + value_to_string_repr(a.pos[0]));
        return a.self->at(a.pos[0]);
    });
    if (name == "__setitem__") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("__setitem__", 2, 2);
        a.self->insert(a.pos[0], a.pos[1]);
        return none();
    });
    if (name == "__delitem__") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("__delitem__", 1, 1);
        if (!a.self->has_key(a.pos[0])) fail("KeyError: " + value_to_string_repr(a.pos[0]));
        dict_of(a.self).erase(a.pos[0]);
        return none();
    });
    if (name == "__contains__") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("__contains__", 1, 1);
        return mk_bool(a.self->has_key(a.pos[0]));
    });
    if (name == "__len__") return bind([](const func_args & fa) -> value { Args a(fa); a.check("__len__", 0, 0); return mk_int(static_cast<int64_t>(a.self->as_ordered_object().size())); });
    if (name == "keys" || name == "values" || name == "items") return bind([name](const func_args & fa) -> value {
        Args a(fa); a.check(name.c_str(), 0, 0);
        std::vector<value> out;
        for (const auto & kv : a.self->as_ordered_object()) {
            out.push_back(name == "keys" ? kv.first : name == "values" ? kv.second : tuple_of({kv.first, kv.second}));
        }
        value r = list_of(std::move(out));
        static_cast<value_array_t *>(r.get())->seq = value_array_t::SEQ_DICT_VIEW;
        static_cast<value_array_t *>(r.get())->src = a.self;   // live: the view follows later changes of the dict
        static_cast<value_array_t *>(r.get())->aux[0] = name == "keys" ? 0 : name == "values" ? 1 : 2;   // dict_keys / dict_values / dict_items: len, no subscript
        return r;
    });
    if (name == "pop") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("pop", 1, 2);
        if (a.self->as_ordered_object().empty()) {   // an empty dict never hashes the key
            if (a.pos.size() > 1) return a.pos[1];
            fail("KeyError: " + value_to_string_repr(a.pos[0]));
        }
        if (!a.self->has_key(a.pos[0])) {
            if (a.pos.size() > 1) return a.pos[1];
            fail("KeyError: " + value_to_string_repr(a.pos[0]));
        }
        value v = a.self->at(a.pos[0]);
        dict_of(a.self).erase(a.pos[0]);
        return v;
    });
    if (name == "popitem") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("popitem", 0, 0);
        const auto & items = a.self->as_ordered_object();
        if (items.empty()) fail("KeyError: 'popitem(): dictionary is empty'");
        const auto last = items.back();
        dict_of(a.self).erase(last.first);
        return tuple_of({last.first, last.second});
    });
    if (name == "update") return bind([](const func_args & fa) -> value {
        Args a(fa);
        if (a.pos.size() > 1) fail("TypeError: update expected at most 1 argument, got " + std::to_string(a.pos.size()));
        value_object_t & dd = dict_of(a.self);
        if (!a.pos.empty()) dict_update_from(dd, a.pos[0]);
        for (const auto & k : a.kw) dd.insert(mk_str(k.first), k.second);
        return none();
    });
    if (name == "setdefault") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("setdefault", 1, 2);
        if (a.self->has_key(a.pos[0])) return a.self->at(a.pos[0]);
        value dflt = a.pos.size() > 1 ? a.pos[1] : none();
        a.self->insert(a.pos[0], dflt);
        return dflt;
    });
    if (name == "clear") return bind([](const func_args & fa) -> value { Args a(fa); a.check("clear", 0, 0); dict_of(a.self).clear(); return none(); });
    if (name == "copy") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("copy", 0, 0);
        auto out = mk_val<value_object>();
        for (const auto & kv : a.self->as_ordered_object()) out->insert(kv.first, kv.second);
        return out;
    });
    return nullptr;
}

// ---- list and tuple -----------------------------------------------------------------------------

int64_t norm_index(int64_t i, size_t n, const char * what) {
    if (i < 0) i += static_cast<int64_t>(n);
    if (i < 0 || i >= static_cast<int64_t>(n)) fail(std::string("IndexError: ") + what + " index out of range");
    return i;
}

value seq_common(const value & self, const std::string & name) {
    auto bind = [&](func_handler h) -> value { return mk_val<value_func>(name, std::move(h), self); };
    if (name == "__getitem__") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("__getitem__", 1, 1);
        const auto & arr = a.self->as_array();
        return arr[static_cast<size_t>(norm_index(need_int(a.pos[0]), arr.size(), "list"))];
    });
    if (name == "__contains__") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("__contains__", 1, 1);
        for (const auto & x : a.self->as_array()) if (py_equal_elem(x, a.pos[0])) return mk_bool(true);
        return mk_bool(false);
    });
    if (name == "__len__") return bind([](const func_args & fa) -> value { Args a(fa); a.check("__len__", 0, 0); return mk_int(static_cast<int64_t>(a.self->as_array().size())); });
    if (name == "count") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("count", 1, 1);
        int64_t n = 0;
        for (const auto & x : a.self->as_array()) if (py_equal_elem(x, a.pos[0])) n++;
        return mk_int(n);
    });
    if (name == "index") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("index", 1, 3);
        const auto & arr = a.self->as_array();
        int64_t start = a.pos.size() > 1 ? need_int(a.pos[1]) : 0, end = a.pos.size() > 2 ? need_int(a.pos[2]) : static_cast<int64_t>(arr.size());
        clamp_bounds(static_cast<int64_t>(arr.size()), start, end);
        for (int64_t i = start; i < end && i < static_cast<int64_t>(arr.size()); i++) if (py_equal_elem(arr[static_cast<size_t>(i)], a.pos[0])) return mk_int(i);
        fail("ValueError: " + value_to_string_repr(a.pos[0]) + " is not in list");
    });
    return nullptr;
}

value list_method(const value & self, const std::string & name) {
    auto bind = [&](func_handler h) -> value { return mk_val<value_func>(name, std::move(h), self); };
    if (name == "append") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("append", 1, 1);
        list_ref(a.self).push_back(a.pos[0]);
        return none();
    });
    if (name == "extend") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("extend", 1, 1);
        const auto items = iter_values(a.pos[0]);   // a copy: l.extend(l) is fine
        for (const auto & x : items) list_ref(a.self).push_back(x);
        return none();
    });
    if (name == "insert") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("insert", 2, 2);
        auto & arr = const_cast<std::vector<value> &>(a.self->as_array());
        int64_t i = need_int(a.pos[0]);
        const int64_t n = static_cast<int64_t>(arr.size());
        if (i < 0) { i += n; if (i < 0) i = 0; }
        if (i > n) i = n;
        arr.insert(arr.begin() + i, a.pos[1]);
        return none();
    });
    if (name == "pop") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("pop", 0, 1);
        auto & arr = const_cast<std::vector<value> &>(a.self->as_array());
        int64_t i = a.pos.empty() ? -1 : need_int(a.pos[0]);   // the argument is checked before the list
        if (arr.empty()) fail("IndexError: pop from empty list");
        if (i < 0) i += static_cast<int64_t>(arr.size());
        if (i < 0 || i >= static_cast<int64_t>(arr.size())) fail("IndexError: pop index out of range");
        value v = arr[static_cast<size_t>(i)];
        arr.erase(arr.begin() + i);
        return v;
    });
    if (name == "remove") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("remove", 1, 1);
        auto & arr = const_cast<std::vector<value> &>(a.self->as_array());
        for (size_t i = 0; i < arr.size(); i++) {
            if (*arr[i] == *a.pos[0]) { arr.erase(arr.begin() + static_cast<std::ptrdiff_t>(i)); return none(); }
        }
        fail("ValueError: list.remove(x): x not in list");
    });
    if (name == "reverse") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("reverse", 0, 0);
        auto & arr = const_cast<std::vector<value> &>(a.self->as_array());
        std::reverse(arr.begin(), arr.end());
        return none();
    });
    if (name == "clear") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("clear", 0, 0);
        const_cast<std::vector<value> &>(a.self->as_array()).clear();
        return none();
    });
    if (name == "copy") return bind([](const func_args & fa) -> value { Args a(fa); a.check("copy", 0, 0); return list_of(std::vector<value>(a.self->as_array())); });
    if (name == "sort") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("sort", 0, 0, {"key", "reverse"});
        auto & arr = const_cast<std::vector<value> &>(a.self->as_array());
        value key = nullptr, rev = nullptr;
        for (const auto & k : a.kw) { if (k.first == "key") key = k.second; else rev = k.second; }
        const bool reverse = rev && rev->as_bool();
        std::vector<std::pair<value, value>> keyed;   // (sort key, item)
        for (const auto & x : arr) {
            value kv = x;
            if (key && !key->is_none()) {
                if (!is_val<value_func>(key)) fail("TypeError: '" + py_type_name(key) + "' object is not callable");
                func_args call(*a.ctx);
                call.push_back(x);
                kv = key->invoke(call);
            }
            keyed.emplace_back(kv, x);
        }
        std::stable_sort(keyed.begin(), keyed.end(), [&](const auto & p, const auto & q) {
            return reverse ? py_compare(q.first, p.first) < 0 : py_compare(p.first, q.first) < 0;
        });
        for (size_t i = 0; i < arr.size(); i++) arr[i] = keyed[i].second;
        return none();
    });
    if (name == "__setitem__") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("__setitem__", 2, 2);
        auto & arr = const_cast<std::vector<value> &>(a.self->as_array());
        arr[static_cast<size_t>(norm_index(need_int(a.pos[0]), arr.size(), "list assignment"))] = a.pos[1];
        return none();
    });
    if (name == "__delitem__") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("__delitem__", 1, 1);
        auto & arr = const_cast<std::vector<value> &>(a.self->as_array());
        arr.erase(arr.begin() + norm_index(need_int(a.pos[0]), arr.size(), "list assignment"));
        return none();
    });
    return seq_common(self, name);
}

// ---- str ----------------------------------------------------------------------------------------

std::vector<value> to_str_values(const std::vector<std::u32string> & parts) {
    std::vector<value> out;
    for (const auto & p : parts) out.push_back(mk_str(to8(p)));
    return out;
}

// the character set of strip(chars) / None for whitespace
bool in_set(char32_t c, const std::u32string * chars) { return chars ? chars->find(c) != std::u32string::npos : is_space(c); }

std::u32string strip32(const std::u32string & s, bool left, bool right, const std::u32string * chars) {
    size_t a = 0, b = s.size();
    if (left) while (a < b && in_set(s[a], chars)) a++;
    if (right) while (b > a && in_set(s[b - 1], chars)) b--;
    return s.substr(a, b - a);
}

std::vector<std::u32string> split32(const std::u32string & s, const std::u32string * sep, int64_t maxsplit, bool from_right) {
    std::vector<std::u32string> out;
    if (sep && sep->empty()) fail("ValueError: empty separator");
    if (!from_right) {
        if (!sep) {
            size_t i = 0;
            while (true) {
                while (i < s.size() && is_space(s[i])) i++;
                if (i >= s.size()) break;
                if (maxsplit == 0) { out.push_back(s.substr(i)); return out; }
                size_t j = i;
                while (j < s.size() && !is_space(s[j])) j++;
                out.push_back(s.substr(i, j - i));
                i = j;
                if (maxsplit > 0) maxsplit--;
            }
            return out;
        }
        size_t i = 0;
        while (maxsplit != 0) {
            const size_t p = s.find(*sep, i);
            if (p == std::u32string::npos) break;
            out.push_back(s.substr(i, p - i));
            i = p + sep->size();
            if (maxsplit > 0) maxsplit--;
        }
        out.push_back(s.substr(i));
        return out;
    }
    if (!sep) {
        size_t j = s.size();
        while (true) {
            while (j > 0 && is_space(s[j - 1])) j--;
            if (j == 0) break;
            if (maxsplit == 0) { out.push_back(s.substr(0, j)); break; }
            size_t i = j;
            while (i > 0 && !is_space(s[i - 1])) i--;
            out.push_back(s.substr(i, j - i));
            j = i;
            if (maxsplit > 0) maxsplit--;
        }
        std::reverse(out.begin(), out.end());
        return out;
    }
    size_t end = s.size();
    while (maxsplit != 0) {
        const size_t p = end >= sep->size() ? s.rfind(*sep, end - sep->size()) : std::u32string::npos;
        if (p == std::u32string::npos) break;
        out.push_back(s.substr(p + sep->size(), end - p - sep->size()));
        end = p;
        if (maxsplit > 0) maxsplit--;
    }
    out.push_back(s.substr(0, end));
    std::reverse(out.begin(), out.end());
    return out;
}

// find sub in s[start:end] (code points); rfind from the right; npos when absent
int64_t find32(const std::u32string & s, const std::u32string & sub, int64_t start, int64_t end, bool right) {
    const int64_t n = static_cast<int64_t>(s.size());
    clamp_bounds(n, start, end);
    if (start > n || end - start < static_cast<int64_t>(sub.size())) return -1;
    const std::u32string window = s.substr(static_cast<size_t>(start), static_cast<size_t>(end - start));
    const size_t p = right ? window.rfind(sub) : window.find(sub);
    return p == std::u32string::npos ? -1 : start + static_cast<int64_t>(p);
}

value str_method(const value & self, const std::string & name);

std::u32string self32(const value & v) { return to32(v->as_string().str()); }

value str_method(const value & self, const std::string & name) {
    auto bind = [&](func_handler h) -> value { return mk_val<value_func>(name, std::move(h), self); };
    if (name == "upper" || name == "lower" || name == "swapcase" || name == "capitalize" || name == "title") {
        return bind([name](const func_args & fa) -> value {
            Args a(fa); a.check(name.c_str(), 0, 0);
            const std::u32string s = self32(a.self);
            std::u32string out;
            if (name == "upper") out = upper32(s);
            else if (name == "lower") out = lower32(s);
            else if (name == "swapcase") { for (size_t i = 0; i < s.size(); i++) { if (is_lower_c(s[i])) out += upper32(std::u32string(1, s[i])); else lower_at(s, i, out); } }
            else if (name == "capitalize") {
                for (size_t i = 0; i < s.size(); i++) { if (i == 0) out += title_of(s[i]); else lower_at(s, i, out); }
            } else {
                bool prev = false;
                for (size_t i = 0; i < s.size(); i++) {
                    const char32_t c = s[i];
                    if (is_cased(c)) { if (prev) lower_at(s, i, out); else out += title_of(c); prev = true; } else { out += c; prev = false; }
                }
            }
            return mk_str(to8(out));
        });
    }
    if (name == "strip" || name == "lstrip" || name == "rstrip") return bind([name](const func_args & fa) -> value {
        Args a(fa); a.check(name.c_str(), 0, 1);
        std::u32string chars;
        const bool have = !a.pos.empty() && !a.pos[0]->is_none();
        if (have) chars = to32(need_str(a.pos[0]));
        return mk_str(to8(strip32(self32(a.self), name != "rstrip", name != "lstrip", have ? &chars : nullptr)));
    });
    if (name == "split" || name == "rsplit") return bind([name](const func_args & fa) -> value {
        Args a(fa); a.check(name.c_str(), 0, 2, {"sep", "maxsplit"});
        value sep = a.get(0, "sep"), mx = a.get(1, "maxsplit");
        std::u32string sep32;
        const bool have = sep && !sep->is_none();
        if (have) sep32 = to32(need_str(sep));
        return list_of(to_str_values(split32(self32(a.self), have ? &sep32 : nullptr, mx ? need_int(mx) : -1, name == "rsplit")));
    });
    if (name == "splitlines") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("splitlines", 0, 1, {"keepends"});
        value ke = a.get(0, "keepends");
        const bool keep = ke && ke->as_bool();
        const std::u32string s = self32(a.self);
        std::vector<std::u32string> out;
        size_t i = 0;
        while (i < s.size()) {
            size_t j = i;
            while (j < s.size() && !(s[j] == '\n' || s[j] == '\r' || s[j] == 0xb || s[j] == 0xc || (s[j] >= 0x1c && s[j] <= 0x1e) || s[j] == 0x85 || s[j] == 0x2028 || s[j] == 0x2029)) j++;
            size_t e = j;
            if (j < s.size()) { j += (s[j] == '\r' && j + 1 < s.size() && s[j + 1] == '\n') ? 2 : 1; }
            out.push_back(s.substr(i, (keep ? j : e) - i));
            i = j;
        }
        return list_of(to_str_values(out));
    });
    if (name == "join") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("join", 1, 1);
        const std::string sep = a.self->as_string().str();
        std::string out;
        size_t n = 0;
        for (const auto & x : iter_values(a.pos[0])) {
            if (!is_val<value_string>(x)) fail("TypeError: sequence item " + std::to_string(n) + ": expected str instance, " + py_type_name(x) + " found");
            if (n++) out += sep;
            out += x->as_string().str();
        }
        return mk_str(out);
    });
    if (name == "replace") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("replace", 2, 3);
        const std::u32string s = self32(a.self), from = to32(need_str(a.pos[0])), to = to32(need_str(a.pos[1]));
        int64_t count = a.pos.size() > 2 ? need_int(a.pos[2]) : -1;
        std::u32string out;
        size_t i = 0;
        if (from.empty()) {
            // 'abc'.replace('', '-') is '-a-b-c-'
            for (size_t k = 0; k <= s.size(); k++) {
                if (count != 0) { out += to; if (count > 0) count--; }
                if (k < s.size()) out += s[k];
            }
            return mk_str(to8(out));
        }
        while (count != 0) {
            const size_t p = s.find(from, i);
            if (p == std::u32string::npos) break;
            out += s.substr(i, p - i);
            out += to;
            i = p + from.size();
            if (count > 0) count--;
        }
        out += s.substr(i);
        return mk_str(to8(out));
    });
    if (name == "startswith" || name == "endswith") return bind([name](const func_args & fa) -> value {
        Args a(fa); a.check(name.c_str(), 1, 3);
        const std::u32string s = self32(a.self);
        int64_t start = a.pos.size() > 1 && !a.pos[1]->is_none() ? need_int(a.pos[1]) : 0;
        int64_t end = a.pos.size() > 2 && !a.pos[2]->is_none() ? need_int(a.pos[2]) : static_cast<int64_t>(s.size());
        clamp_bounds(static_cast<int64_t>(s.size()), start, end);
        std::vector<value> opts;
        if (is_val<value_array>(a.pos[0]) && a.pos[0]->kind == value_kind::TUPLE) opts = a.pos[0]->as_array(); else opts.push_back(a.pos[0]);
        for (const auto & o : opts) {
            if (!is_val<value_string>(o)) fail("TypeError: " + name + " first arg must be str or a tuple of str, not " + py_type_name(o));
            const std::u32string p = to32(o->as_string().str());
            if (start > static_cast<int64_t>(s.size()) || end - start < static_cast<int64_t>(p.size())) continue;
            const std::u32string w = s.substr(static_cast<size_t>(start), static_cast<size_t>(end - start));
            if (name == "startswith" ? w.compare(0, p.size(), p) == 0 : w.compare(w.size() - p.size(), p.size(), p) == 0) return mk_bool(true);
        }
        return mk_bool(false);
    });
    if (name == "find" || name == "rfind" || name == "index" || name == "rindex" || name == "count") return bind([name](const func_args & fa) -> value {
        Args a(fa); a.check(name.c_str(), 1, 3);
        const std::u32string s = self32(a.self), sub = to32(need_str(a.pos[0]));
        int64_t start = a.pos.size() > 1 && !a.pos[1]->is_none() ? need_int(a.pos[1]) : 0;
        int64_t end = a.pos.size() > 2 && !a.pos[2]->is_none() ? need_int(a.pos[2]) : static_cast<int64_t>(s.size());
        if (name == "count") {
            clamp_bounds(static_cast<int64_t>(s.size()), start, end);
            if (start > static_cast<int64_t>(s.size()) || end < start) return mk_int(0);   // an empty needle in an empty or inverted range: 0, not 1
            const std::u32string w = s.substr(static_cast<size_t>(start), static_cast<size_t>(end > start ? end - start : 0));
            if (sub.empty()) return mk_int(static_cast<int64_t>(w.size()) + 1);
            int64_t n = 0;
            for (size_t p = w.find(sub); p != std::u32string::npos; p = w.find(sub, p + sub.size())) n++;
            return mk_int(n);
        }
        const int64_t r = find32(s, sub, start, end, name[0] == 'r');
        if (r < 0 && (name == "index" || name == "rindex")) fail("ValueError: substring not found");
        return mk_int(r);
    });
    if (name == "expandtabs") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("expandtabs", 0, 1, {"tabsize"});
        const value ts = a.get(0, "tabsize");
        const int64_t tab = ts ? need_int(ts) : 8;
        if (tab > INT32_MAX || tab < INT32_MIN) fail("OverflowError: Python int too large to convert to C int");   // tabsize is a C int
        std::u32string out;
        int64_t col = 0;
        for (char32_t c : self32(a.self)) {
            if (c == '\t') {
                if (tab > 0) {
                    const int64_t n = tab - col % tab;
                    if (n > 100000000 || static_cast<int64_t>(out.size()) + n > 100000000) fail("MemoryError: the expanded string is too large (kjinja stops at 100 MB)");
                    out += std::u32string(static_cast<size_t>(n), U' '); col += n;
                }
            } else {
                out += c;
                col++;
                if (c == '\n' || c == '\r') col = 0;
            }
        }
        return mk_str(to8(out));
    });
    if (name == "removeprefix" || name == "removesuffix") return bind([name](const func_args & fa) -> value {
        Args a(fa); a.check(name.c_str(), 1, 1);
        const std::u32string s = self32(a.self), w = to32(need_str(a.pos[0]));
        if (name == "removeprefix") return mk_str(to8(s.compare(0, w.size(), w) == 0 && s.size() >= w.size() ? s.substr(w.size()) : s));
        return mk_str(to8(s.size() >= w.size() && s.compare(s.size() - w.size(), w.size(), w) == 0 ? s.substr(0, s.size() - w.size()) : s));
    });
    if (name == "casefold") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("casefold", 0, 0);
        std::u32string out;
        for (char32_t c : lower32(self32(a.self))) {
            if (c == 0xdf || c == 0x1e9e) out += U"ss"; else if (c == 0x3c2) out += static_cast<char32_t>(0x3c3);
            else if (c == 0xb5) out += static_cast<char32_t>(0x3bc);      // micro sign folds to Greek mu
            else if (c == 0x149) out += U"\u02bcn";                       // n preceded by apostrophe
            else if (c == 0x17f) out += U's';                              // long s
            else out += c;
        }
        return mk_str(to8(out));
    });
    if (name == "istitle") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("istitle", 0, 0);
        bool prev_cased = false, any = false;
        for (char32_t c : self32(a.self)) {
            if (is_upper_c(c)) { if (prev_cased) return mk_bool(false); prev_cased = true; any = true; }
            else if (is_lower_c(c)) { if (!prev_cased) return mk_bool(false); prev_cased = true; any = true; }
            else prev_cased = false;
        }
        return mk_bool(any);
    });
    if (name == "zfill") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("zfill", 1, 1);
        const std::u32string s = self32(a.self);
        const int64_t w = need_int(a.pos[0]);
        if (static_cast<int64_t>(s.size()) >= w) return mk_str(to8(s));
        if (w > 100000000) fail("MemoryError: the padded string is too large (kjinja stops at 100 MB)");
        const size_t pad = static_cast<size_t>(w) - s.size();
        const size_t sign = !s.empty() && (s[0] == '+' || s[0] == '-') ? 1 : 0;
        return mk_str(to8(s.substr(0, sign) + std::u32string(pad, U'0') + s.substr(sign)));
    });
    if (name == "center" || name == "ljust" || name == "rjust") return bind([name](const func_args & fa) -> value {
        Args a(fa); a.check(name.c_str(), 1, 2);
        const std::u32string s = self32(a.self);
        std::u32string fill = U" ";
        if (a.pos.size() > 1) { fill = to32(need_str(a.pos[1])); if (fill.size() != 1) fail("TypeError: The fill character must be exactly one character long"); }
        const int64_t w = need_int(a.pos[0]);
        if (static_cast<int64_t>(s.size()) >= w) return mk_str(to8(s));
        if (w > 100000000) fail("MemoryError: the padded string is too large (kjinja stops at 100 MB)");
        const int64_t marg = w - static_cast<int64_t>(s.size());
        int64_t left = name == "rjust" ? marg : name == "ljust" ? 0 : marg / 2 + (marg & w & 1);
        return mk_str(to8(std::u32string(static_cast<size_t>(left), fill[0]) + s + std::u32string(static_cast<size_t>(marg - left), fill[0])));
    });
    if (name == "partition" || name == "rpartition") return bind([name](const func_args & fa) -> value {
        Args a(fa); a.check(name.c_str(), 1, 1);
        const std::u32string s = self32(a.self), sep = to32(need_str(a.pos[0]));
        if (sep.empty()) fail("ValueError: empty separator");
        const size_t p = name == "partition" ? s.find(sep) : s.rfind(sep);
        if (p == std::u32string::npos) {
            return name == "partition" ? tuple_of({mk_str(to8(s)), mk_str(""), mk_str("")}) : tuple_of({mk_str(""), mk_str(""), mk_str(to8(s))});
        }
        return tuple_of({mk_str(to8(s.substr(0, p))), mk_str(to8(sep)), mk_str(to8(s.substr(p + sep.size())))});
    });
    if (name == "isdigit" || name == "isdecimal" || name == "isnumeric" || name == "isalpha" || name == "isalnum" || name == "isspace" ||
        name == "isupper" || name == "islower" || name == "isascii" || name == "isidentifier" || name == "isprintable") {
        return bind([name](const func_args & fa) -> value {
            Args a(fa); a.check(name.c_str(), 0, 0);
            const std::u32string s = self32(a.self);
            if (name == "isprintable") return mk_bool(std::all_of(s.begin(), s.end(), [](char32_t c) { return c < 0x80 ? (c >= 0x20 && c < 0x7f) : !py_cp_nonprintable(c); }));
            if (name == "isascii") return mk_bool(std::all_of(s.begin(), s.end(), [](char32_t c) { return c < 0x80; }));
            if (name == "isupper" || name == "islower") {
                bool any = false;
                for (char32_t c : s) {
                    if (!is_cased(c)) continue;
                    if (name == "isupper" ? is_lower_c(c) : is_upper_c(c)) return mk_bool(false);
                    any = true;
                }
                return mk_bool(any);
            }
            if (name == "isidentifier") {
                if (s.empty() || is_decimal_py(s[0])) return mk_bool(false);
                return mk_bool(std::all_of(s.begin(), s.end(), [](char32_t c) { return c == '_' || is_decimal_py(c) || is_alpha_c(c); }));
            }
            if (s.empty()) return mk_bool(false);
            return mk_bool(std::all_of(s.begin(), s.end(), [&](char32_t c) {
                if (name == "isspace") return is_space(c);
                if (name == "isalpha") return is_alpha_c(c);
                if (name == "isalnum") return is_alpha_c(c) || is_numeric_py(c);
                if (name == "isdigit") return is_digit_py(c);
                if (name == "isnumeric") return is_numeric_py(c);
                return is_decimal_py(c);
            }));
        });
    }
    if (name == "format") return bind([](const func_args & fa) -> value {
        Args a(fa);
        return mk_str(py_str_format(a.self->as_string().str(), a.pos, a.kw));
    });
    if (name == "format_map") return bind([](const func_args & fa) -> value {   // format() with the fields looked up in one mapping
        Args a(fa); a.check("format_map", 1, 1);
        const value & m = a.pos[0];
        if (!is_val<value_object>(m) || cast_val<value_object>(m)->is_status || cast_val<value_object>(m)->is_namespace)
            fail("TypeError: '" + py_type_name(m) + "' object is not subscriptable");
        std::vector<std::pair<std::string, value>> kw;
        for (const auto & kv : m->as_ordered_object()) if (is_val<value_string>(kv.first)) kw.emplace_back(kv.first->as_string().str(), kv.second);
        return mk_str(py_str_format(a.self->as_string().str(), {}, kw));
    });
    if (name == "__len__") return bind([](const func_args & fa) -> value { Args a(fa); a.check("__len__", 0, 0); return mk_int(static_cast<int64_t>(self32(a.self).size())); });
    if (name == "__contains__") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("__contains__", 1, 1);
        return mk_bool(a.self->as_string().str().find(need_str(a.pos[0])) != std::string::npos);
    });
    if (name == "__getitem__") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("__getitem__", 1, 1);
        const auto chars = utf8_chars(a.self->as_string().str());
        return mk_str(chars[static_cast<size_t>(norm_index(need_int(a.pos[0]), chars.size(), "string"))]);
    });
    return nullptr;
}

} // namespace

// ---- the format-string mini language -----------------------------------------------------------------

namespace {

struct FormatSpec {
    char32_t fill = U' ';
    char32_t align = 0;   // < > ^ = or 0
    char sign = '-';
    bool alt = false, zero = false, neg_zero_fix = false;
    bool fill_set = false, sign_set = false;   // the spec named a fill character / a sign (even the default '-')
    long width = -1;
    char group = 0;       // ',' or '_'
    long prec = -1;
    char type = 0;
};

FormatSpec parse_spec(const std::u32string & spec) {
    FormatSpec f;
    size_t i = 0;
    auto is_align = [](char32_t c) { return c == '<' || c == '>' || c == '^' || c == '='; };
    if (spec.size() >= 2 && is_align(spec[1])) { f.fill = spec[0]; f.align = spec[1]; f.fill_set = true; i = 2; }
    else if (!spec.empty() && is_align(spec[0])) { f.align = spec[0]; i = 1; }
    if (i < spec.size() && (spec[i] == '+' || spec[i] == '-' || spec[i] == ' ')) { f.sign = static_cast<char>(spec[i++]); f.sign_set = true; }
    if (i < spec.size() && spec[i] == 'z') { f.neg_zero_fix = true; i++; }
    if (i < spec.size() && spec[i] == '#') { f.alt = true; i++; }
    // the 0 flag sets the fill to '0' (keeping an explicit alignment) unless a fill character was given; a 0 after a fill is part of the width
    if (i < spec.size() && spec[i] == '0' && !f.fill_set) { f.zero = true; i++; }
    if (i < spec.size() && spec[i] >= '0' && spec[i] <= '9') {
        f.width = 0;
        while (i < spec.size() && spec[i] >= '0' && spec[i] <= '9') { f.width = f.width * 10 + (spec[i] - '0'); if (f.width > 100000000) fail("ValueError: Too many decimal digits in format string"); i++; }
    } else if (f.zero) {
        f.width = 0;   // "0" alone: zero padding without a width does nothing
    }
    if (i < spec.size() && (spec[i] == ',' || spec[i] == '_')) {
        f.group = static_cast<char>(spec[i++]);
        if (i < spec.size() && (spec[i] == ',' || spec[i] == '_') && spec[i] != static_cast<char32_t>(f.group) && (f.group == '_' || spec[i] == '_')) fail("ValueError: Cannot specify both ',' and '_'.");
    }
    if (i < spec.size() && spec[i] == '.') {
        i++;
        if (!(i < spec.size() && spec[i] >= '0' && spec[i] <= '9')) fail("ValueError: Format specifier missing precision");
        f.prec = 0;
        while (i < spec.size() && spec[i] >= '0' && spec[i] <= '9') { f.prec = f.prec * 10 + (spec[i] - '0'); if (f.prec > 100000000) fail("ValueError: Too many decimal digits in format string"); i++; }
    }
    if (i < spec.size()) { f.type = static_cast<char>(spec[i++]); }
    if (i < spec.size()) fail("ValueError: Invalid format specifier '" + to8(spec) + "' for object");
    return f;
}

// fill and alignment after the 0 flag: fill '0', and for a number without an explicit alignment '=' (sign, then the padding)
void resolve_pad(const FormatSpec & f, char32_t default_align, char32_t & fill, char32_t & align) {
    fill = f.fill;
    align = f.align ? f.align : default_align;
    if (f.zero) { fill = U'0'; if (!f.align && default_align == U'>') align = U'='; }
}

std::u32string pad32(const FormatSpec & f, const std::u32string & lead, const std::u32string & body, char32_t default_align) {
    const long len = static_cast<long>(lead.size() + body.size());
    if (f.width < 0 || f.width <= len) return lead + body;
    char32_t fill, align;
    resolve_pad(f, default_align, fill, align);
    const size_t padn = static_cast<size_t>(f.width - len);
    if (align == U'<') return lead + body + std::u32string(padn, fill);
    if (align == U'>') return std::u32string(padn, fill) + lead + body;
    if (align == U'^') { const size_t l = padn / 2; return std::u32string(l, fill) + lead + body + std::u32string(padn - l, fill); }
    return lead + std::u32string(padn, fill) + body;   // '='
}

// Python's _PyUnicode_InsertThousandsGrouping: the digits grouped by `every` from the right with `sep`; with min_width > 0 (the
// zero fill of a '=' aligned number) the digits are padded with zeros on the left to that many characters, separators included
std::string group_digits_min(const std::string & digits, char sep, int every, long min_width) {
    long remaining = static_cast<long>(digits.size());
    long pos = remaining;
    std::string out;
    bool first = true;
    for (;;) {
        const long l = std::min<long>(every, std::max<long>(std::max<long>(remaining, min_width), 1));
        const long zeros = std::max<long>(0, l - remaining), chars = std::max<long>(0, std::min<long>(remaining, l));
        std::string g(static_cast<size_t>(zeros), '0');
        g += digits.substr(static_cast<size_t>(pos - chars), static_cast<size_t>(chars));
        pos -= chars;
        out = first ? g : g + sep + out;
        first = false;
        remaining -= chars;
        min_width -= l;
        if (remaining <= 0 && min_width <= 0) break;
        min_width -= 1;
    }
    return out;
}

// the zero-fill width the grouping has to reach: only for fill '0' with '=' alignment (the 0 flag, or `0=`)
long group_min_width(const FormatSpec & f, size_t other_chars) {
    char32_t fill, align;
    resolve_pad(f, U'>', fill, align);
    if (fill != U'0' || align != U'=' || f.width < 0) return 0;
    return std::max<long>(0, f.width - static_cast<long>(other_chars));
}

std::string format_integer(const FormatSpec & f, const value & v) {
    const int64_t x = v->as_int();
    const char orig = f.type;
    char t = orig ? orig : 'd';
    if (t == 'n') t = 'd';
    if (f.neg_zero_fix) fail("ValueError: Negative zero coercion (z) not allowed in format specifier for an integer");
    if (f.prec >= 0) fail("ValueError: Precision not allowed in integer format specifier");
    if (t == 'c') {
        if (f.sign_set) fail("ValueError: Sign not allowed with integer format specifier 'c'");
        if (f.alt) fail("ValueError: Alternate form (#) not allowed with integer format specifier 'c'");
        if (f.group) fail(std::string("ValueError: Cannot specify '") + f.group + "' with 'c'.");
        if (x < 0 || x > 0x10ffff) fail("OverflowError: %c arg not in range(0x110000)");
        return to8(pad32(f, U"", std::u32string(1, static_cast<char32_t>(x)), U'>'));
    }
    const bool neg = x < 0;
    const uint64_t m = neg ? 0 - static_cast<uint64_t>(x) : static_cast<uint64_t>(x);
    std::string digits;
    char buf[80];
    if (t == 'd') digits = std::to_string(m);
    else if (t == 'x' || t == 'X' || t == 'o') { snprintf(buf, sizeof(buf), t == 'o' ? "%llo" : t == 'X' ? "%llX" : "%llx", static_cast<unsigned long long>(m)); digits = buf; }
    else if (t == 'b') { if (m == 0) digits = "0"; for (uint64_t k = m; k; k >>= 1) digits.insert(digits.begin(), static_cast<char>('0' + (k & 1))); }
    else fail(std::string("ValueError: Unknown format code '") + t + "' for object of type 'int'");
    std::string lead = neg ? "-" : f.sign == '+' ? "+" : f.sign == ' ' ? " " : "";
    if (f.alt) lead += t == 'x' ? "0x" : t == 'X' ? "0X" : t == 'o' ? "0o" : t == 'b' ? "0b" : "";
    if (f.group) {
        if (orig == 'n' || (f.group == ',' && t != 'd')) fail(std::string("ValueError: Cannot specify '") + f.group + "' with '" + std::string(1, orig ? orig : 'd') + "'.");
        digits = group_digits_min(digits, f.group, t == 'd' ? 3 : 4, group_min_width(f, lead.size()));
    }
    return to8(pad32(f, to32(lead), to32(digits), U'>'));
}

// repr() digits of a finite a >= 0 as Python's dtoa mode 0 gives them: no trailing zeros, value 0.d1d2... * 10**decpt
void shortest_digits(double a, std::string & digits, long & decpt) {
    const std::string r = float_repr(a);
    const size_t e = r.find('e');
    const long ex = e == std::string::npos ? 0 : std::atol(r.c_str() + e + 1);
    const std::string m = r.substr(0, e);
    const size_t dot = m.find('.');
    const std::string ip = dot == std::string::npos ? m : m.substr(0, dot), fp = dot == std::string::npos ? "" : m.substr(dot + 1);
    std::string all = ip + fp;
    long dp = static_cast<long>(ip.size()) + ex;
    size_t z = 0;
    while (z + 1 < all.size() && all[z] == '0') { z++; dp--; }
    all = all.substr(z);
    while (all.size() > 1 && all.back() == '0') all.pop_back();
    if (all == "0") dp = 1;
    digits = all;
    decpt = dp;
}

// format(x, '') with a precision or the alternate form: Python's format_float_short for the omitted type (repr when there is no
// precision, else 'g' with at least one digit after the point; `alt` keeps trailing zeros and the point: '1.e+16')
std::string float_short(double a, long prec, bool alt) {
    std::string digits;
    long decpt;
    const bool use_r = prec < 0;
    long p = prec;
    if (use_r) {
        shortest_digits(a, digits, decpt);
    } else {
        if (p == 0) p = 1;
        char eb[512];
        snprintf(eb, sizeof(eb), "%.*e", static_cast<int>(std::min<long>(p - 1, 400)), a);
        const char * ep = std::strchr(eb, 'e');
        decpt = std::atol(ep + 1) + 1;
        for (const char * q = eb; q < ep; q++) if (*q >= '0' && *q <= '9') digits += *q;
        while (digits.size() > 1 && digits.back() == '0') digits.pop_back();
        if (a == 0.0) { digits = "0"; decpt = 1; }
    }
    long vend = static_cast<long>(digits.size());
    bool use_exp = false;
    if (use_r) { if (decpt <= -4 || decpt > 16) use_exp = true; }
    else { if (decpt <= -4 || decpt > p - 1) use_exp = true; if (alt) vend = p; }
    long exp10 = 0;
    if (use_exp) { exp10 = decpt - 1; decpt = 1; }
    const long vstart = decpt <= 0 ? decpt - 1 : 0;
    if (!use_exp) vend = vend > decpt ? vend : decpt + 1;
    else vend = vend > decpt ? vend : decpt;
    const long dl = static_cast<long>(digits.size());
    auto zeros = [](long n) { return std::string(static_cast<size_t>(n > 0 ? n : 0), '0'); };
    std::string out;
    if (decpt <= 0) out += zeros(decpt - vstart) + "." + zeros(-decpt);
    else out += zeros(-vstart);
    if (0 < decpt && decpt <= dl) out += digits.substr(0, static_cast<size_t>(decpt)) + "." + digits.substr(static_cast<size_t>(decpt));
    else out += digits;
    if (dl < decpt) out += zeros(decpt - dl) + "." + zeros(vend - decpt);
    else out += zeros(vend - dl);
    if (out.back() == '.' && !alt) out.pop_back();
    if (use_exp) { char xb[24]; snprintf(xb, sizeof(xb), "e%c%02ld", exp10 < 0 ? '-' : '+', exp10 < 0 ? -exp10 : exp10); out += xb; }
    return out;
}

std::string format_float(const FormatSpec & f, double v) {
    char t = f.type;
    if (t == 'n') t = 'g';
    if (t && std::strchr("eEfFgG%", t) == nullptr) fail(std::string("ValueError: Unknown format code '") + t + "' for object of type 'float'");
    const bool upper = t == 'E' || t == 'F' || t == 'G';
    bool neg = !std::isnan(v) && std::signbit(v);
    std::string body;
    if (!std::isfinite(v)) {
        body = std::isnan(v) ? "nan" : "inf";
        if (upper) for (char & c : body) c = static_cast<char>(c - 32);
        if (t == '%') body += "%";
    } else {
        double a = std::fabs(v);
        if (t == '%') a *= 100.0;
        std::string fmt = "%";
        if (f.alt) fmt += '#';
        fmt += ".*";
        int prec;
        char c;
        if (!t) {                                    // omitted type: repr, or 'g' with at least one digit after the point
            body = float_short(a, f.prec, f.alt);
            prec = -1; c = 0;
        } else {
            prec = f.prec < 0 ? 6 : static_cast<int>(f.prec > 100000 ? 100000 : f.prec);
            c = t == '%' ? 'f' : t;
        }
        if (c) {
            fmt += c;
            const int n = snprintf(nullptr, 0, fmt.c_str(), prec, a);
            std::vector<char> buf(static_cast<size_t>(n) + 1);
            snprintf(buf.data(), buf.size(), fmt.c_str(), prec, a);
            body = buf.data();
            if (!t && body.find_first_of(".eE") == std::string::npos) body += ".0";
        }
        if (t == '%') body += "%";
    }
    if (f.neg_zero_fix && neg && body.substr(0, body.find_first_of("eE")).find_first_not_of("0.%") == std::string::npos) neg = false;
    const std::string lead = neg ? "-" : f.sign == '+' ? "+" : f.sign == ' ' ? " " : "";
    if (f.group) {
        if (f.type == 'n') fail(std::string("ValueError: Cannot specify '") + f.group + "' with 'n'.");
        size_t n = 0;
        while (n < body.size() && body[n] >= '0' && body[n] <= '9') n++;
        if (n > 0 && std::isfinite(v)) {
            const std::string rest = body.substr(n);
            body = group_digits_min(body.substr(0, n), f.group, 3, group_min_width(f, lead.size() + rest.size())) + rest;
        }
    }
    return to8(pad32(f, to32(lead), to32(body), U'>'));
}

std::string format_string(const FormatSpec & f, const std::string & s) {
    if (f.type && f.type != 's') fail(std::string("ValueError: Unknown format code '") + f.type + "' for object of type 'str'");
    if (f.neg_zero_fix) fail("ValueError: Negative zero coercion (z) not allowed in format specifier for a string");
    if (f.sign_set) fail("ValueError: Sign not allowed in string format specifier");
    if (f.alt) fail("ValueError: Alternate form (#) not allowed in string format specifier");
    if (f.group) fail(std::string("ValueError: Cannot specify '") + f.group + "' with 's'.");
    if (f.align == U'=') fail("ValueError: '=' alignment not allowed in string format specifier");
    std::u32string t = to32(s);
    if (f.prec >= 0 && static_cast<size_t>(f.prec) < t.size()) t.resize(static_cast<size_t>(f.prec));
    return to8(pad32(f, U"", t, U'<'));
}

} // namespace

std::string py_format_value(const value & v, const std::string & spec) {
    if (spec.empty()) return value_to_py_str(v);
    // object.__format__ refuses any non-empty spec before it is parsed: None, lists, dicts
    if (!is_val<value_bool>(v) && !is_val<value_int>(v) && !is_val<value_float>(v) && !is_val<value_string>(v)) {
        if (v->is_undefined()) fail("UndefinedError: an undefined value cannot be formatted");
        fail("TypeError: unsupported format string passed to " + py_type_name(v) + ".__format__");
    }
    const FormatSpec f = parse_spec(to32(spec));
    if (is_val<value_bool>(v) || is_val<value_int>(v)) {
        const std::string tp(1, f.type);
        if (f.type && std::strchr("eEfFgG%", f.type) != nullptr) return format_float(f, v->as_float());
        return format_integer(f, v);
    }
    if (is_val<value_float>(v)) return format_float(f, v->as_float());
    if (is_val<value_string>(v)) return format_string(f, v->as_string().str());
    fail("TypeError: unsupported format string passed to " + py_type_name(v) + ".__format__");
}

namespace {

value lookup_field(const std::string & field, const std::vector<value> & args, const std::vector<std::pair<std::string, value>> & kwargs,
                   size_t & auto_idx, int & mode) {
    size_t i = 0;
    while (i < field.size() && field[i] != '.' && field[i] != '[') i++;
    const std::string first = field.substr(0, i);
    value cur;
    if (first.empty()) {
        if (mode == 2) fail("ValueError: cannot switch from manual field specification to automatic field numbering");
        mode = 1;
        if (auto_idx >= args.size()) fail("IndexError: Replacement index " + std::to_string(auto_idx) + " out of range for positional args tuple");
        cur = args[auto_idx++];
    } else if (std::all_of(first.begin(), first.end(), [](char c) { return c >= '0' && c <= '9'; })) {
        if (mode == 1) fail("ValueError: cannot switch from automatic field numbering to manual field specification");
        mode = 2;
        const size_t n = static_cast<size_t>(std::stoul(first));
        if (n >= args.size()) fail("IndexError: Replacement index " + std::to_string(n) + " out of range for positional args tuple");
        cur = args[n];
    } else {
        for (const auto & k : kwargs) if (k.first == first) cur = k.second;
        if (!cur) fail("KeyError: '" + first + "'");
    }
    while (i < field.size()) {
        if (field[i] == '.') {
            size_t j = i + 1;
            while (j < field.size() && field[j] != '.' && field[j] != '[') j++;
            const std::string attr = field.substr(i + 1, j - i - 1);
            value v = py_get_attr(cur, attr);
            if (!v) fail("AttributeError: '" + py_type_name(cur) + "' object has no attribute '" + attr + "'");
            cur = v;
            i = j;
        } else if (field[i] == '[') {
            const size_t j = field.find(']', i);
            if (j == std::string::npos) fail("ValueError: Missing ']' in format string");
            const std::string key = field.substr(i + 1, j - i - 1);
            const bool numeric = !key.empty() && std::all_of(key.begin(), key.end(), [](char c) { return c >= '0' && c <= '9'; });
            if (is_val<value_object>(cur)) {
                value k = numeric ? mk_int(std::stoll(key)) : mk_str(key);
                if (!cur->has_key(k)) fail("KeyError: " + value_to_string_repr(k));
                cur = cur->at(k);
            } else if (is_val<value_array>(cur) && (array_seq(cur) == value_array_t::SEQ_GENERATOR || array_seq(cur) == value_array_t::SEQ_DICT_VIEW)) {
                fail("TypeError: '" + py_type_name(cur) + "' object is not subscriptable");   // a dict view and a generator have no __getitem__
            } else if (is_val<value_array>(cur) || is_val<value_string>(cur)) {
                if (!numeric) fail("TypeError: " + std::string(is_val<value_string>(cur) ? "string" : "list") + " indices must be integers or slices, not str");
                const int64_t idx = std::stoll(key);
                if (is_val<value_string>(cur)) {
                    const auto chars = utf8_chars(cur->as_string().str());
                    if (idx >= static_cast<int64_t>(chars.size())) fail("IndexError: string index out of range");
                    cur = mk_str(chars[static_cast<size_t>(idx)]);
                } else {
                    if (idx >= static_cast<int64_t>(cur->as_array().size())) fail("IndexError: list index out of range");
                    cur = cur->as_array()[static_cast<size_t>(idx)];
                }
            } else {
                fail("TypeError: '" + py_type_name(cur) + "' object is not subscriptable");
            }
            i = j + 1;
        } else {
            fail("ValueError: Only '.' or '[' may follow ']' in format field specifier");
        }
    }
    return cur;
}

std::string format_impl(const std::string & fmt, const std::vector<value> & args, const std::vector<std::pair<std::string, value>> & kwargs,
                        size_t & auto_idx, int & mode, int depth) {
    if (depth > 2) fail("ValueError: Max string recursion exceeded");
    std::string out;
    for (size_t i = 0; i < fmt.size();) {
        const char c = fmt[i];
        if (c == '{') {
            if (i + 1 < fmt.size() && fmt[i + 1] == '{') { out += '{'; i += 2; continue; }
            // the matching close brace; nested {} may occur in the spec
            size_t depth_b = 1, j = i + 1;
            while (j < fmt.size() && depth_b > 0) { if (fmt[j] == '{') depth_b++; else if (fmt[j] == '}') depth_b--; j++; }
            if (depth_b > 0) fail("ValueError: expected '}' before end of string");
            const std::string inner = fmt.substr(i + 1, j - i - 2);
            // field_name [! conversion] [: spec]; the field name ends at the first ! or : (brackets may hold them)
            size_t k = 0;
            bool in_br = false;
            while (k < inner.size() && (in_br || (inner[k] != '!' && inner[k] != ':'))) { if (inner[k] == '[') in_br = true; else if (inner[k] == ']') in_br = false; k++; }
            const std::string field = inner.substr(0, k);
            char conv = 0;
            if (k < inner.size() && inner[k] == '!') {
                if (k + 1 >= inner.size()) fail("ValueError: end of string while looking for conversion specifier");
                conv = inner[k + 1];
                k += 2;
                if (k < inner.size() && inner[k] != ':') fail("ValueError: expected ':' after conversion specifier");
            }
            value v = lookup_field(field, args, kwargs, auto_idx, mode);   // the field first: {:{}} numbers the value, then the width
            std::string spec;
            if (k < inner.size() && inner[k] == ':') spec = format_impl(inner.substr(k + 1), args, kwargs, auto_idx, mode, depth + 1);
            if (conv == 'r') v = mk_str(value_to_string_repr(v));
            else if (conv == 's') v = mk_str(value_to_py_str(v));
            else if (conv == 'a') {
                std::string r = value_to_string_repr(v), asc;
                char buf[16];
                for (char32_t ch : to32(r)) { if (ch < 0x80) asc += static_cast<char>(ch); else { snprintf(buf, sizeof(buf), ch <= 0xff ? "\\x%02x" : ch <= 0xffff ? "\\u%04x" : "\\U%08x", static_cast<unsigned>(ch)); asc += buf; } }
                v = mk_str(asc);
            } else if (conv) fail(std::string("ValueError: Unknown conversion specifier ") + conv);
            out += py_format_value(v, spec);
            i = j;
        } else if (c == '}') {
            if (i + 1 < fmt.size() && fmt[i + 1] == '}') { out += '}'; i += 2; continue; }
            fail("ValueError: Single '}' encountered in format string");
        } else {
            out += c;
            i++;
        }
    }
    return out;
}

} // namespace

std::string py_str_format(const std::string & fmt, const std::vector<value> & args, const std::vector<std::pair<std::string, value>> & kwargs) {
    size_t auto_idx = 0;
    int mode = 0;   // 1 automatic numbering, 2 manual
    return format_impl(fmt, args, kwargs, auto_idx, mode, 0);
}


// ---- pprint.pformat -----------------------------------------------------------------------------------

namespace {

size_t cplen(const std::string & s) {
    size_t n = 0;
    for (unsigned char c : s) if ((c & 0xC0) != 0x80) n++;
    return n;
}

// repr() with every dict's keys sorted, as pprint's _safe_repr writes it
std::string repr_sorted(const value & v) {
    if (is_val<value_array>(v)) {
        std::string out = v->kind == value_kind::TUPLE ? "(" : "[";
        const auto & arr = v->as_array();
        for (size_t i = 0; i < arr.size(); i++) out += (i ? ", " : "") + repr_sorted(arr[i]);
        if (v->kind == value_kind::TUPLE) return out + (arr.size() == 1 ? ",)" : ")");
        return out + "]";
    }
    if (is_val<value_object>(v)) {
        auto items = v->as_ordered_object();
        std::stable_sort(items.begin(), items.end(), [](const auto & a, const auto & b) {
            try { return py_compare(a.first, b.first) < 0; } catch (const std::runtime_error &) { return py_type_name(a.first) < py_type_name(b.first); }
        });
        std::string out = "{";
        for (size_t i = 0; i < items.size(); i++) out += (i ? ", " : "") + repr_sorted(items[i].first) + ": " + repr_sorted(items[i].second);
        return out + "}";
    }
    return value_to_string_repr(v);
}

void pformat_impl(const value & v, std::string & out, long indent, long allowance, int level);

void format_items(const std::vector<value> & items, std::string & out, long indent, long allowance, int level) {
    indent += 1;
    const std::string delimnl = ",\n" + std::string(static_cast<size_t>(indent), ' ');
    std::string delim;
    for (size_t i = 0; i < items.size(); i++) {
        const bool last = i + 1 == items.size();
        out += delim;
        delim = delimnl;
        pformat_impl(items[i], out, indent, last ? allowance : 1, level);
    }
}

void pprint_str(const std::string & text, std::string & out, long indent, long allowance, int level) {
    if (text.empty()) { out += value_to_string_repr(mk_str(text)); return; }
    const std::u32string s = to32(text);
    std::vector<std::u32string> lines;
    for (size_t i = 0; i < s.size();) {   // splitlines(True)
        size_t j = i;
        while (j < s.size() && !(s[j] == '\n' || s[j] == '\r' || s[j] == 0xb || s[j] == 0xc || (s[j] >= 0x1c && s[j] <= 0x1e) || s[j] == 0x85 || s[j] == 0x2028 || s[j] == 0x2029)) j++;
        if (j < s.size()) j += (s[j] == '\r' && j + 1 < s.size() && s[j + 1] == '\n') ? 2 : 1;
        lines.push_back(s.substr(i, j - i));
        i = j;
    }
    std::vector<std::string> chunks;
    if (level == 1) { indent += 1; allowance += 1; }
    long max_width1 = 80 - indent, max_width = max_width1;
    std::string rep;
    for (size_t i = 0; i < lines.size(); i++) {
        rep = value_to_string_repr(mk_str(to8(lines[i])));
        if (i + 1 == lines.size()) max_width1 -= allowance;
        if (static_cast<long>(cplen(rep)) <= max_width1) { chunks.push_back(rep); continue; }
        std::vector<std::u32string> parts;   // re.findall(r'\S*\s*', line) without the empty last match
        for (size_t k = 0; k < lines[i].size();) {
            size_t m = k;
            while (m < lines[i].size() && !is_space(lines[i][m])) m++;
            while (m < lines[i].size() && is_space(lines[i][m])) m++;
            parts.push_back(lines[i].substr(k, m - k));
            k = m;
        }
        long max_width2 = max_width;
        std::u32string current;
        for (size_t j = 0; j < parts.size(); j++) {
            const std::u32string candidate = current + parts[j];
            if (j + 1 == parts.size() && i + 1 == lines.size()) max_width2 -= allowance;
            if (static_cast<long>(cplen(value_to_string_repr(mk_str(to8(candidate))))) > max_width2) {
                if (!current.empty()) chunks.push_back(value_to_string_repr(mk_str(to8(current))));
                current = parts[j];
            } else {
                current = candidate;
            }
        }
        if (!current.empty()) chunks.push_back(value_to_string_repr(mk_str(to8(current))));
    }
    if (chunks.size() == 1) { out += rep; return; }
    if (level == 1) out += "(";
    for (size_t i = 0; i < chunks.size(); i++) {
        if (i > 0) out += "\n" + std::string(static_cast<size_t>(indent), ' ');
        out += chunks[i];
    }
    if (level == 1) out += ")";
}

void pformat_impl(const value & v, std::string & out, long indent, long allowance, int level) {
    const std::string rep = repr_sorted(v);
    const long max_width = 80 - indent - allowance;
    if (static_cast<long>(cplen(rep)) <= max_width) { out += rep; return; }
    if (is_val<value_object>(v) && !v->as_ordered_object().empty()) {
        auto items = v->as_ordered_object();
        std::stable_sort(items.begin(), items.end(), [](const auto & a, const auto & b) {
            try { return py_compare(a.first, b.first) < 0; } catch (const std::runtime_error &) { return py_type_name(a.first) < py_type_name(b.first); }
        });
        out += "{";
        const long ind = indent + 1;
        const std::string delimnl = ",\n" + std::string(static_cast<size_t>(ind), ' ');
        for (size_t i = 0; i < items.size(); i++) {
            const bool last = i + 1 == items.size();
            const std::string krep = repr_sorted(items[i].first);
            out += krep + ": ";
            pformat_impl(items[i].second, out, ind + static_cast<long>(cplen(krep)) + 2, last ? allowance + 1 : 1, level + 1);
            if (!last) out += delimnl;
        }
        out += "}";
    } else if (is_val<value_array>(v) && !v->as_array().empty()) {
        const bool tup = v->kind == value_kind::TUPLE;
        out += tup ? "(" : "[";
        const long end_len = tup ? (v->as_array().size() == 1 ? 2 : 1) : 1;
        format_items(v->as_array(), out, indent, allowance + end_len, level + 1);
        out += tup ? (v->as_array().size() == 1 ? ",)" : ")") : "]";
    } else if (is_val<value_string>(v)) {
        pprint_str(v->as_string().str(), out, indent, allowance, level + 1);
    } else {
        out += rep;
    }
}

} // namespace

std::string py_pformat(const value & v) {
    std::string out;
    pformat_impl(v, out, 0, 0, 0);
    return out;
}

// ---- numbers ------------------------------------------------------------------------------------

namespace {

value number_attr(const value & self, const std::string & name) {
    auto bind = [&](func_handler h) -> value { return mk_val<value_func>(name, std::move(h), self); };
    const bool is_float = is_val<value_float>(self);
    if (name == "real") return is_float ? mk_val<value_float>(self->as_float()) : mk_int(self->as_int());
    if (name == "imag") return is_float ? mk_val<value_float>(0.0) : mk_int(0);
    if (!is_float && name == "numerator") return mk_int(self->as_int());
    if (!is_float && name == "denominator") return mk_int(1);
    if (is_float && name == "is_integer") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("float.is_integer", 0, 0);
        const double f = a.self->as_float();
        return mk_bool(std::isfinite(f) && f == std::floor(f));
    });
    if (!is_float && name == "bit_length") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("int.bit_length", 0, 0);
        const int64_t x = a.self->as_int();
        uint64_t m = x < 0 ? 0 - static_cast<uint64_t>(x) : static_cast<uint64_t>(x);
        int64_t n = 0;
        while (m) { n++; m >>= 1; }
        return mk_int(n);
    });
    if (!is_float && name == "bit_count") return bind([](const func_args & fa) -> value {   // 3.10+
        Args a(fa); a.check("int.bit_count", 0, 0);
        const int64_t x = a.self->as_int();
        uint64_t m = x < 0 ? 0 - static_cast<uint64_t>(x) : static_cast<uint64_t>(x);
        int64_t n = 0;
        while (m) { n += static_cast<int64_t>(m & 1); m >>= 1; }
        return mk_int(n);
    });
    if (!is_float && name == "__index__") return bind([](const func_args & fa) -> value { Args a(fa); a.check("__index__", 0, 0); return mk_int(a.self->as_int()); });
    return nullptr;
}

} // namespace

namespace {

// the name Python gives the class of a value
std::string class_name(const value & v) {
    if (const auto * a = cast_val<value_array>(v); a && a->seq == value_array_t::SEQ_DICT_VIEW) return a->aux[0] == 0 ? "dict_keys" : a->aux[0] == 1 ? "dict_values" : "dict_items";
    if (is_val<value_object>(v) && cast_val<value_object>(v)->is_status) return "GetStatusWrapper";
    if (is_val<value_object>(v) && cast_val<value_object>(v)->is_loop) return "jinja2.runtime.LoopContext";
    if (v->is_undefined()) return "jinja2.runtime.Undefined";
    if (is_val<value_func>(v)) return cast_val<value_func>(v)->class_like() ? "type" : cast_val<value_func>(v)->is_macro ? "Macro" : "function";
    return py_type_name(v);
}

// the dunder methods of lists, tuples, dicts and strs that are not in their method tables: the operators and repr/str, and
// __class__ (with __name__ on it). `l.__iadd__(x)` and `__imul__` change a list in place and return it
// the dunder methods of int, bool, float, None and Undefined that `x.__abs__()` style calls reach (nothing a macro needs, but a
// reflection-style call renders on Klipper)
int64_t float_to_int_checked(double f) {
    if (std::isnan(f)) fail("ValueError: cannot convert float NaN to integer");
    if (std::isinf(f)) fail("OverflowError: cannot convert float infinity to integer");
    if (f >= 9223372036854775808.0 || f < -9223372036854775808.0) fail("OverflowError: integer overflow (kjinja integers are 64-bit)");
    return static_cast<int64_t>(f);
}

value scalar_dunder(const value & object, const std::string & name) {
    auto bind = [&](func_handler h) -> value { return mk_val<value_func>(name, std::move(h), object); };
    auto zero = [&](const char * what, std::function<value(const value &)> fn) -> value {
        return bind([what, fn](const func_args & fa) -> value { Args a(fa); a.check(what, 0, 0); return fn(a.self); });
    };
    if (object->is_undefined()) {   // Jinja2's Undefined: len 0, '' and False without an error; everything else fails
        if (name == "__len__") return zero("__len__", [](const value &) { return mk_int(0); });
        if (name == "__str__") return zero("__str__", [](const value &) { return mk_str(""); });
        if (name == "__bool__") return zero("__bool__", [](const value &) { return mk_bool(false); });
        return nullptr;
    }
    if (is_val<value_none>(object)) {
        if (name == "__str__" || name == "__repr__") return zero(name.c_str(), [](const value &) { return mk_str("None"); });
        if (name == "__bool__") return zero("__bool__", [](const value &) { return mk_bool(false); });
        return nullptr;
    }
    const bool is_float = is_val<value_float>(object);
    if (!is_intlike(object) && !is_float) return nullptr;
    if (name == "__str__") return zero("__str__", [](const value & s) { return mk_str(value_to_py_str(s)); });
    if (name == "__repr__") return zero("__repr__", [](const value & s) { return mk_str(value_to_string_repr(s)); });
    if (name == "__bool__") return zero("__bool__", [](const value & s) { return mk_bool(is_val<value_float>(s) ? s->as_float() != 0.0 : s->as_int() != 0); });
    if (name == "__float__") return zero("__float__", [](const value & s) { return mk_val<value_float>(is_val<value_float>(s) ? s->as_float() : static_cast<double>(s->as_int())); });
    if (name == "__int__" || name == "__trunc__") return zero(name.c_str(), [](const value & s) { return mk_int(is_val<value_float>(s) ? float_to_int_checked(std::trunc(s->as_float())) : s->as_int()); });
    if (name == "__floor__") return zero("__floor__", [](const value & s) { return mk_int(is_val<value_float>(s) ? float_to_int_checked(std::floor(s->as_float())) : s->as_int()); });
    if (name == "__ceil__") return zero("__ceil__", [](const value & s) { return mk_int(is_val<value_float>(s) ? float_to_int_checked(std::ceil(s->as_float())) : s->as_int()); });
    if (name == "__pos__" || name == "conjugate") return zero(name.c_str(), [](const value & s) { return is_val<value_float>(s) ? value(mk_val<value_float>(s->as_float())) : mk_int(s->as_int()); });
    if (name == "__neg__") return zero("__neg__", [](const value & s) -> value {
        if (is_val<value_float>(s)) return mk_val<value_float>(-s->as_float());
        if (s->as_int() == INT64_MIN) fail("OverflowError: integer overflow (kjinja integers are 64-bit)");
        return mk_int(-s->as_int());
    });
    if (name == "__abs__") return zero("__abs__", [](const value & s) -> value {
        if (is_val<value_float>(s)) return mk_val<value_float>(std::fabs(s->as_float()));
        if (s->as_int() == INT64_MIN) fail("OverflowError: integer overflow (kjinja integers are 64-bit)");
        return mk_int(s->as_int() < 0 ? -s->as_int() : s->as_int());
    });
    if (!is_float && name == "__invert__") return zero("__invert__", [](const value & s) { return mk_int(~s->as_int()); });
    if (name == "__hash__") return zero("__hash__", [](const value & s) -> value {
        // hash(int) is the value modulo 2**61 - 1, and -1 is -2; an integral float hashes as the int; any other float is not modelled
        int64_t x;
        if (is_val<value_float>(s)) {
            const double f = s->as_float();
            if (std::isnan(f)) fail("NotImplementedError: hash(nan) depends on the object's address");
            const uint64_t P = (1ULL << 61) - 1;
            if (std::isinf(f)) return mk_int(f > 0 ? 314159 : -314159);
            int e;
            double m = std::frexp(std::fabs(f), &e);   // CPython's _Py_HashDouble
            uint64_t acc = 0;
            while (m != 0.0) {
                acc = ((acc << 28) & P) | (acc >> (61 - 28));
                m *= 268435456.0;
                e -= 28;
                const uint64_t y = static_cast<uint64_t>(m);
                m -= static_cast<double>(y);
                acc += y;
                if (acc >= P) acc -= P;
            }
            e = e >= 0 ? e % 61 : 61 - 1 - ((-1 - e) % 61);
            acc = ((acc << e) & P) | (acc >> (61 - e));
            int64_t h = f < 0 ? -static_cast<int64_t>(acc) : static_cast<int64_t>(acc);
            if (h == -1) h = -2;
            return mk_int(h);
        } else x = s->as_int();
        const uint64_t P = (1ULL << 61) - 1;
        const uint64_t m = (x < 0 ? 0 - static_cast<uint64_t>(x) : static_cast<uint64_t>(x)) % P;
        int64_t h = x < 0 ? -static_cast<int64_t>(m) : static_cast<int64_t>(m);
        if (h == -1) h = -2;
        return mk_int(h);
    });
    if (name == "__round__") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("__round__", 0, 1);
        const bool f = is_val<value_float>(a.self);
        if (!f && !a.pos.empty() && a.pos[0]->is_none()) fail("TypeError: 'NoneType' object cannot be interpreted as an integer");   // only float.__round__ takes None
        if (a.pos.empty() || a.pos[0]->is_none()) return f ? mk_int(float_to_int_checked(std::nearbyint(a.self->as_float()))) : mk_int(a.self->as_int());
        func_args ra(*a.ctx);
        ra.push_back(a.pos[0]);
        return py_filter_round(a.self, ra);
    });
    struct nmap { const char * dunder; const char * op; bool refl; };
    static const nmap ops[] = {{"__add__", "+", false}, {"__radd__", "+", true}, {"__mul__", "*", false}, {"__rmul__", "*", true},
                               {"__eq__", "==", false}, {"__ne__", "!=", false}, {"__lt__", "<", false}, {"__le__", "<=", false},
                               {"__gt__", ">", false}, {"__ge__", ">=", false}};
    for (const nmap & m : ops) {
        if (name != m.dunder) continue;
        const std::string op = m.op;
        const bool refl = m.refl;
        return bind([op, refl, name](const func_args & fa) -> value {
            Args a(fa); a.check(name.c_str(), 1, 1);
            // an int's method does not take a float (it returns NotImplemented, which prints as such); a float's takes an int
            if (!is_intlike(a.pos[0]) && !is_val<value_float>(a.pos[0])) fail("NotImplementedError: NotImplemented (a number's operator method with a non-number)");
            if (!is_val<value_float>(a.self) && is_val<value_float>(a.pos[0])) fail("NotImplementedError: NotImplemented (an int's operator method with a float)");
            return refl ? py_binary_op(*a.ctx, op, a.pos[0], a.self) : py_binary_op(*a.ctx, op, a.self, a.pos[0]);
        });
    }
    return nullptr;
}

value dunder_attr(const value & object, const std::string & name) {
    auto bind = [&](func_handler h) -> value { return mk_val<value_func>(name, std::move(h), object); };
    if (value r = scalar_dunder(object, name)) return r;
    if (name == "__class__") {
        auto c = mk_val<value_func>(class_name(object), [](const func_args &) -> value { fail("TypeError: cannot create instances of this class here"); });
        c->is_class = true;
        return c;
    }
    const bool container = is_val<value_array>(object) || is_val<value_object>(object) || is_val<value_string>(object);
    if (!container) return nullptr;
    if (is_val<value_array>(object) && array_seq(object) != value_array_t::SEQ_LIST) {   // a range, a view and a generator: no concatenation, repetition or ordering
        if (name != "__eq__" && name != "__ne__" && name != "__repr__" && name != "__str__" && name != "__reversed__") return nullptr;
    }
    // list, tuple and str have __rmul__ but no __radd__; a tuple (and a str) cannot change in place
    if (name == "__radd__") return nullptr;
    if ((name == "__iadd__" || name == "__imul__") && !(is_val<value_array>(object) && !is_val<value_tuple>(object))) return nullptr;
    struct opmap { const char * dunder; const char * op; bool reflected; };
    static const opmap ops[] = {{"__add__", "+", false}, {"__radd__", "+", true}, {"__mul__", "*", false}, {"__rmul__", "*", true},
                                {"__eq__", "==", false}, {"__ne__", "!=", false}, {"__lt__", "<", false}, {"__le__", "<=", false},
                                {"__gt__", ">", false}, {"__ge__", ">=", false}};
    for (const opmap & m : ops) {
        if (name != m.dunder) continue;
        const std::string op = m.op;
        const bool refl = m.reflected;
        return bind([op, refl, name](const func_args & fa) -> value {
            Args a(fa); a.check(name.c_str(), 1, 1);
            return refl ? py_binary_op(*a.ctx, op, a.pos[0], a.self) : py_binary_op(*a.ctx, op, a.self, a.pos[0]);
        });
    }
    if (name == "__iadd__") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("__iadd__", 1, 1);
        if (is_val<value_array>(a.self) && !is_val<value_tuple>(a.self) && array_seq(a.self) == value_array_t::SEQ_LIST) {   // list += any iterable
            const auto items = iter_values(a.pos[0]);
            for (const auto & x : items) list_ref(a.self).push_back(x);
            return a.self;
        }
        return py_binary_op(*a.ctx, "+", a.self, a.pos[0]);
    });
    if (name == "__imul__") return bind([](const func_args & fa) -> value {
        Args a(fa); a.check("__imul__", 1, 1);
        if (is_val<value_array>(a.self) && !is_val<value_tuple>(a.self) && array_seq(a.self) == value_array_t::SEQ_LIST) {
            value r = py_binary_op(*a.ctx, "*", a.self, a.pos[0]);
            auto & arr = const_cast<std::vector<value> &>(a.self->as_array());
            arr = r->as_array();
            return a.self;
        }
        return py_binary_op(*a.ctx, "*", a.self, a.pos[0]);
    });
    if (name == "__reversed__" && !is_val<value_string>(object) && !is_val<value_tuple>(object) && array_seq(object) != value_array_t::SEQ_GENERATOR) {
        return bind([](const func_args & fa) -> value {   // an iterator over the items, last first
            Args a(fa); a.check("__reversed__", 0, 0);
            std::vector<value> items = is_val<value_object>(a.self) ? std::vector<value>() : a.self->as_array();
            if (is_val<value_object>(a.self)) for (const auto & kv : a.self->as_ordered_object()) items.push_back(kv.first);
            std::reverse(items.begin(), items.end());
            auto g = mk_val<value_array>(std::move(items));
            g->seq = value_array_t::SEQ_GENERATOR;
            g->aux[0] = is_val<value_object>(a.self) ? 8 : 5;
            return g;
        });
    }
    if (name == "__repr__") return bind([](const func_args & fa) -> value { Args a(fa); a.check("__repr__", 0, 0); return mk_str(value_to_string_repr(a.self)); });
    if (name == "__str__") return bind([](const func_args & fa) -> value { Args a(fa); a.check("__str__", 0, 0); return mk_str(value_to_py_str(a.self)); });
    return nullptr;
}

value py_get_attr_impl(const value & object, const std::string & name);

} // namespace

value py_get_attr(const value & object, const std::string & name) {
    value r = py_get_attr_impl(object, name);
    if (!r && ((name.size() > 4 && name[0] == '_' && name[1] == '_') || name == "conjugate")) r = dunder_attr(object, name);
    return r;
}

namespace {

value py_get_attr_impl(const value & object, const std::string & name) {
    if (const auto * ra = cast_val<value_array>(object); ra && ra->seq == value_array_t::SEQ_RANGE) {   // range.start, .stop, .step
        if (name == "start") return mk_int(ra->aux[0]);
        if (name == "stop") return mk_int(ra->aux[1]);
        if (name == "step") return mk_int(ra->aux[2]);
    }
    if (is_val<value_object>(object)) {
        const auto * o = cast_val<value_object>(object);
        if (o->is_loop) {   // the LoopContext: its properties are attributes (loop|attr('index')), it has a length and a call, no dict methods
            value missing;
            if (value hit = object->at(mk_str(name), missing)) return hit;
            if (name == "__len__") return mk_val<value_func>(name, [](const func_args & fa) -> value { Args a(fa); a.check("__len__", 0, 0); value m; return a.self->at(mk_str("length"), m); }, object);
            return nullptr;
        }
        return o->is_namespace || o->is_status ? nullptr : dict_method(object, name);   // a namespace and Klipper's printer have no methods
    }
    if (object->kind == value_kind::TUPLE) {
        const auto & fn = static_cast<const value_tuple_t *>(object.get())->field_names;
        for (size_t i = 0; i < fn.size(); i++) if (fn[i] == name) return object->as_array()[i];
        return seq_common(object, name);
    }
    if (is_val<value_array>(object)) {
        // only a list has the mutators and copy(): a range has count, index and the length/item/contains hooks, a dict view the
        // length and contains hooks and isdisjoint, a generator none of them
        switch (array_seq(object)) {
            case value_array_t::SEQ_RANGE:
                return name == "count" || name == "index" || name == "__len__" || name == "__getitem__" || name == "__contains__" ? seq_common(object, name) : nullptr;
            case value_array_t::SEQ_DICT_VIEW:
                if (name == "__len__" || (name == "__contains__" && cast_val<value_array>(object)->aux[0] != 1)) return seq_common(object, name);   // dict_values has no __contains__
                if (name == "isdisjoint" && cast_val<value_array>(object)->aux[0] != 1) {
                    return mk_val<value_func>(name, [](const func_args & fa) -> value {
                        Args a(fa); a.check("isdisjoint", 1, 1);
                        const auto others = iter_values(a.pos[0]);
                        for (const auto & x : a.self->as_array()) for (const auto & y : others) if (py_equal_elem(x, y)) return mk_bool(false);
                        return mk_bool(true);
                    }, object);
                }
                return nullptr;
            case value_array_t::SEQ_GENERATOR: return nullptr;
            default: return list_method(object, name);
        }
    }
    if (is_val<value_string>(object)) return str_method(object, name);
    if (const auto * fn = cast_val<value_func>(object)) {
        if (name == "__name__" && !fn->is_macro) {   // a class or a function (loop.cycle.__name__, 'a'.upper.__name__)
            if (fn->class_like()) return mk_str(fn->name == "namespace" ? "Namespace" : fn->name.substr(fn->name.rfind('.') == std::string::npos ? 0 : fn->name.rfind('.') + 1));
            return mk_str(fn->name);
        }
        if (fn->is_macro) {   // the attributes of Jinja2's Macro
            if (name == "name") return fn->name.empty() ? mk_val<value_none>() : mk_str(fn->name);   // a call block's caller has no name
            if (name == "arguments") { std::vector<value> a; for (const auto & n : fn->macro_args) a.push_back(mk_str(n)); return tuple_of(std::move(a)); }
            if (name == "catch_kwargs") return mk_bool(fn->macro_catch_kwargs);
            if (name == "catch_varargs") return mk_bool(fn->macro_catch_varargs);
            if (name == "caller") return mk_bool(fn->macro_caller);
        }
        return nullptr;
    }
    if (is_intlike(object) || is_val<value_float>(object)) return number_attr(object, name);
    return nullptr;
}

} // namespace

} // namespace jinja
