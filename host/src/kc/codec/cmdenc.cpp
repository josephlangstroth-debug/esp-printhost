// SPDX-License-Identifier: GPL-3.0-only
// CommandEncoder (contract section 3.2): MessageFormat.encode / encode_by_name and MessageParser.lookup_command / create_command of msgproto.py
// (:171-180, :299-355) over the Dictionary tables. The integer VLQ is PyVlq, never wire.cpp's 32-bit encoder.
#include <ph/kc/cmdenc.h>
#include <cstdint>
#include <map>
#include <stdexcept>

namespace ph::kc {
namespace {

bool fail(std::string* err, std::string msg) {
    if (err) *err = std::move(msg);
    return false;
}

// str.split() on a text of ASCII: runs of whitespace separate (Python also counts \x1c-\x1f as whitespace); no empty fields
bool py_space(unsigned char c) { return c == ' ' || (c >= 9 && c <= 13) || (c >= 0x1c && c <= 0x1f); }

std::vector<std::string_view> py_split(std::string_view s) {
    std::vector<std::string_view> out;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && py_space(static_cast<unsigned char>(s[i]))) i++;
        size_t j = i;
        while (j < s.size() && !py_space(static_cast<unsigned char>(s[j]))) j++;
        if (j > i) out.push_back(s.substr(i, j - i));
        i = j;
    }
    return out;
}

bool is_dynamic(PT t) { return t == PT::Str || t == PT::ProgmemBuf || t == PT::Buf; }

unsigned digit_value(char c) {
    if (c >= '0' && c <= '9') return static_cast<unsigned>(c - '0');
    if (c >= 'a' && c <= 'z') return static_cast<unsigned>(c - 'a') + 10;
    if (c >= 'A' && c <= 'Z') return static_cast<unsigned>(c - 'A') + 10;
    return 99;
}

// The grammar of CPython 3.12's PyLong_FromString for base 0 and base 16, on text without surrounding whitespace (create_command's
// values come out of str.split()): an optional sign, an optional 0x / 0o / 0b prefix (the one that fits the base; base 0 picks the base from
// it), then digits with single underscores between them, one underscore also allowed right after the prefix. With base 0 and no prefix a leading
// zero means "old octal", which is an error unless every digit is zero ("00" and "0_0" are fine, "010" and "0_1" are not).
struct IntLit {
    bool neg = false;
    int base = 10;
    std::string digits;   // the digit characters, underscores removed, at least one
};

bool scan_int_literal(std::string_view s, int base_arg, IntLit& lit) {
    lit = IntLit();
    size_t i = 0;
    if (i < s.size() && (s[i] == '+' || s[i] == '-')) lit.neg = (s[i++] == '-');
    std::string_view r = s.substr(i);
    int base = base_arg;
    bool zero_only = false;
    if (base == 0) {
        if (r.empty() || r[0] != '0') base = 10;
        else if (r.size() >= 2 && (r[1] == 'x' || r[1] == 'X')) base = 16;
        else if (r.size() >= 2 && (r[1] == 'o' || r[1] == 'O')) base = 8;
        else if (r.size() >= 2 && (r[1] == 'b' || r[1] == 'B')) base = 2;
        else { base = 10; zero_only = true; }
    }
    if (r.size() >= 2 && r[0] == '0' &&
        ((base == 16 && (r[1] == 'x' || r[1] == 'X')) || (base == 8 && (r[1] == 'o' || r[1] == 'O')) || (base == 2 && (r[1] == 'b' || r[1] == 'B')))) {
        r.remove_prefix(2);
        if (!r.empty() && r[0] == '_') r.remove_prefix(1);
    }
    if (!r.empty() && r[0] == '_') return false;   // may not start with an underscore
    char prev = 0;
    size_t j = 0;
    for (; j < r.size(); j++) {
        const char c = r[j];
        if (c == '_') { if (prev == '_') return false; }   // only one underscore at a time
        else if (digit_value(c) < static_cast<unsigned>(base)) lit.digits += c;
        else break;
        prev = c;
    }
    if (prev == '_') return false;       // no trailing underscore
    if (j != r.size() || lit.digits.empty()) return false;
    if (zero_only)
        for (char c : lit.digits) if (c != '0') return false;
    lit.base = base;
    return true;
}

enum class IntRes { Ok, Syntax, Range };

// int(value, 0) as far as int64 reaches
IntRes parse_py_int64(std::string_view s, int64_t& out) {
    IntLit lit;
    if (!scan_int_literal(s, 0, lit)) return IntRes::Syntax;
    const uint64_t base = static_cast<uint64_t>(lit.base);
    uint64_t mag = 0;
    for (char c : lit.digits) {
        const uint64_t dv = digit_value(c);
        if (mag > (UINT64_MAX - dv) / base) return IntRes::Range;
        mag = mag * base + dv;
    }
    const uint64_t lim = static_cast<uint64_t>(INT64_MAX);
    if (!lit.neg) {
        if (mag > lim) return IntRes::Range;
        out = static_cast<int64_t>(mag);
    } else {
        if (mag > lim + 1) return IntRes::Range;
        out = (mag == lim + 1) ? INT64_MIN : -static_cast<int64_t>(mag);
    }
    return IntRes::Ok;
}

// MessageParser._parse_buffer (msgproto.py:299-307): the empty text is no bytes; otherwise tval = int(value, 16) and len(value)//2 bytes of it
// are taken from the low end (tval & 0xff, tval >>= 8, then reversed). tval has no size limit and may be negative (two's complement), so it
// is handled as digits: the n low bytes of the magnitude, negated within n bytes for a negative value.
bool parse_buffer_text(std::string_view v, std::vector<uint8_t>& bytes) {
    bytes.clear();
    if (v.empty()) return true;
    IntLit lit;
    if (!scan_int_literal(v, 16, lit)) return false;
    const size_t n = v.size() / 2;
    std::vector<uint8_t> le(n, 0);
    const std::string& dg = lit.digits;
    for (size_t k = 0; k < dg.size() && k / 2 < n; k++) {   // k-th digit from the low end
        const uint8_t nib = static_cast<uint8_t>(digit_value(dg[dg.size() - 1 - k]));
        le[k / 2] = static_cast<uint8_t>(le[k / 2] | ((k % 2) ? nib << 4 : nib));
    }
    if (lit.neg) {
        unsigned carry = 1;
        for (size_t i = 0; i < n; i++) {
            const unsigned x = static_cast<uint8_t>(~le[i]) + carry;
            le[i] = static_cast<uint8_t>(x & 0xff);
            carry = x >> 8;
        }
    }
    bytes.assign(le.rbegin(), le.rend());
    return true;
}

enum class Enc { Ok, Unable, EnumError };

// one parameter: MessageFormat.encode's t.encode(out, v). Enumeration.encode takes the key (an Int never is one); the integer PTs take an Int
// and the buffer PTs Bytes (Python raises TypeError for anything else, which create_command reports as "Unable to encode").
Enc encode_one(const Dictionary& d, const MsgParam& p, const CmdValue& v, std::vector<uint8_t>& out, std::string& enum_msg) {
    if (!p.enum_name.empty()) {
        if (v.k == CmdValue::K::Bytes) return Enc::Unable;
        int64_t val = 0;
        if (v.k != CmdValue::K::Str || !d.enum_value(p.enum_name, v.s, val)) {
            enum_msg = "Unknown value '" + (v.k == CmdValue::K::Str ? v.s : std::to_string(v.i)) + "' in enumeration '" + p.enum_name + "'";
            return Enc::EnumError;
        }
        if (is_dynamic(p.type)) return Enc::Unable;
        PyVlq::encode(out, p.type, val);
        return Enc::Ok;
    }
    if (is_dynamic(p.type)) {
        if (v.k != CmdValue::K::Bytes) return Enc::Unable;
        try {
            PyVlq::encode_string(out, v.b.data(), v.b.size());   // throws above 255 bytes (Klipper keeps a length above 255 in its list and fails later)
        } catch (const std::length_error&) {
            return Enc::Unable;
        }
        return Enc::Ok;
    }
    if (v.k != CmdValue::K::Int) return Enc::Unable;
    PyVlq::encode(out, p.type, v.i);
    return Enc::Ok;
}

// msgid bytes, then every parameter in order; get(i, param) returns the value or null for a missing one. `out` is replaced only on success.
template <class Get>
bool encode_with(const Dictionary& d, const MsgDef& m, Get get, std::vector<uint8_t>& out, std::string* err) {
    out.clear();
    std::vector<uint8_t> buf = m.id_bytes;
    for (size_t i = 0; i < m.params.size(); i++) {
        const CmdValue* v = get(i, m.params[i]);
        std::string enum_msg;
        const Enc r = v ? encode_one(d, m.params[i], *v, buf, enum_msg) : Enc::Unable;
        if (r == Enc::Unable) return fail(err, "Unable to encode: " + m.name);
        if (r == Enc::EnumError) return fail(err, enum_msg);
    }
    out = std::move(buf);
    return true;
}

}  // namespace

const MsgDef* CommandEncoder::lookup_command(std::string_view msgformat, std::string* err) const {
    const std::vector<std::string_view> parts = py_split(msgformat);
    const std::string name = parts.empty() ? std::string() : std::string(parts[0]);
    const MsgDef* mp = parts.empty() ? nullptr : d_.by_name(name);
    if (!mp) { fail(err, "Unknown command: " + name); return nullptr; }
    if (msgformat != mp->format) { fail(err, "Command format mismatch: " + std::string(msgformat) + " vs " + mp->format); return nullptr; }
    return mp;
}

bool CommandEncoder::encode(const MsgDef& m, const std::vector<CmdValue>& positional, std::vector<uint8_t>& out, std::string* err) const {
    return encode_with(d_, m, [&](size_t i, const MsgParam&) -> const CmdValue* { return i < positional.size() ? &positional[i] : nullptr; }, out, err);
}

bool CommandEncoder::encode_by_name(std::string_view name, const std::vector<std::pair<std::string, CmdValue>>& named, std::vector<uint8_t>& out,
                                    std::string* err) const {
    const MsgDef* m = d_.by_name(name);
    if (!m) { out.clear(); return fail(err, "Unknown command: " + std::string(name)); }
    return encode_with(d_, *m, [&](size_t, const MsgParam& p) -> const CmdValue* {
        for (auto it = named.rbegin(); it != named.rend(); ++it) if (it->first == p.name) return &it->second;   // a later pair wins
        return nullptr;
    }, out, err);
}

bool CommandEncoder::create_command(std::string_view text, std::vector<uint8_t>& out, std::string* err) const {
    out.clear();
    const std::vector<std::string_view> parts = py_split(text);
    if (parts.empty()) return true;
    const MsgDef* mp = d_.by_name(parts[0]);
    if (!mp) return fail(err, "Unknown command: " + std::string(parts[0]));
    const std::string extract_failed = "Unable to extract params from: " + mp->name;

    // dict(arg.split('=', 1) for arg in parts[1:]): a later argument of one name replaces the earlier one before anything is converted
    std::map<std::string_view, std::string_view> args;
    for (size_t i = 1; i < parts.size(); i++) {
        const size_t eq = parts[i].find('=');
        if (eq == std::string_view::npos) return fail(err, extract_failed);
        args[parts[i].substr(0, eq)] = parts[i].substr(eq + 1);
    }

    std::map<std::string, CmdValue, std::less<>> values;
    bool out_of_range = false;
    for (const auto& a : args) {
        const MsgParam* p = nullptr;
        for (const MsgParam& q : mp->params) if (q.name == a.first) p = &q;   // name_to_type = dict(param_names): the last of equal names
        if (!p) return fail(err, extract_failed);
        if (!p->enum_name.empty()) {                                  // an Enumeration is neither is_dynamic_string nor is_int: the text is the key
            values[std::string(a.first)] = CmdValue::Str(std::string(a.second));
        } else if (is_dynamic(p->type)) {
            std::vector<uint8_t> b;
            if (!parse_buffer_text(a.second, b)) return fail(err, extract_failed);
            values[std::string(a.first)] = CmdValue::Bytes(std::move(b));
        } else {
            int64_t v = 0;
            const IntRes r = parse_py_int64(a.second, v);
            if (r == IntRes::Syntax) return fail(err, extract_failed);
            if (r == IntRes::Range) out_of_range = true;              // reported after every argument has been read: a syntax error comes first
            else values[std::string(a.first)] = CmdValue::Int(v);
        }
    }
    if (out_of_range) return fail(err, "Integer out of int64 range in: " + mp->name);

    return encode_with(d_, *mp, [&](size_t, const MsgParam& p) -> const CmdValue* {
        auto it = values.find(p.name);
        return it == values.end() ? nullptr : &it->second;
    }, out, err);
}

}  // namespace ph::kc
