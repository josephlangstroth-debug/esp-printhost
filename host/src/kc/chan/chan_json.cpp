// SPDX-License-Identifier: GPL-3.0-only
// The JSON text pieces shared by the E, K, settings and objects writers (contract 4.13): json.dumps(ensure_ascii=True) of a string, the hex
// object of a double, and the value encoding V of hooks._v.
#include <ph/kc/chan_json.h>
#include <ph/kc/chan_m.h>
#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

namespace ph::kc::chan {

namespace {

void put_u(std::string& out, unsigned unit) {   // \uxxxx, lower-case hex, one UTF-16 unit
    static const char hex[] = "0123456789abcdef";
    out += "\\u";
    for (int sh = 12; sh >= 0; sh -= 4) out += hex[(unit >> sh) & 0xf];
}

// Decodes one code point at s[i] (valid UTF-8 expected); advances i. A malformed or truncated sequence yields U+FFFD and consumes one byte.
uint32_t next_cp(std::string_view s, size_t& i) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    size_t len = 0; uint32_t cp = 0, min = 0;
    if (c < 0x80) { i++; return c; }
    if ((c & 0xe0) == 0xc0) { len = 2; cp = c & 0x1f; min = 0x80; }
    else if ((c & 0xf0) == 0xe0) { len = 3; cp = c & 0x0f; min = 0x800; }
    else if ((c & 0xf8) == 0xf0) { len = 4; cp = c & 0x07; min = 0x10000; }
    else { i++; return 0xfffd; }
    if (i + len > s.size()) { i++; return 0xfffd; }
    for (size_t k = 1; k < len; k++) {
        const unsigned char cc = static_cast<unsigned char>(s[i + k]);
        if ((cc & 0xc0) != 0x80) { i++; return 0xfffd; }
        cp = (cp << 6) | (cc & 0x3f);
    }
    if (cp < min || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) { i++; return 0xfffd; }
    i += len;
    return cp;
}

}  // namespace

void json_str(std::string& out, std::string_view utf8) {
    out += '"';
    for (size_t i = 0; i < utf8.size();) {
        const uint32_t cp = next_cp(utf8, i);
        switch (cp) {
            case '"': out += "\\\""; continue;
            case '\\': out += "\\\\"; continue;
            case '\n': out += "\\n"; continue;
            case '\r': out += "\\r"; continue;
            case '\t': out += "\\t"; continue;
            case '\b': out += "\\b"; continue;
            case '\f': out += "\\f"; continue;
            default: break;
        }
        if (cp >= 0x20 && cp <= 0x7e) out += static_cast<char>(cp);
        else if (cp < 0x10000) put_u(out, cp);
        else { const uint32_t v = cp - 0x10000; put_u(out, 0xd800 + (v >> 10)); put_u(out, 0xdc00 + (v & 0x3ff)); }
    }
    out += '"';
}

void json_real(std::string& out, double v) {
    out += "{\"f\":\"";
    out += hexfloat(v);
    out += "\"}";
}

void json_pyval(std::string& out, const PyVal& v) {
    switch (v.kind) {
        case PyVal::Kind::None: out += "null"; break;
        case PyVal::Kind::Bool: out += v.b ? "true" : "false"; break;
        case PyVal::Kind::Int: out += std::to_string(v.i); break;
        case PyVal::Kind::Float: json_real(out, v.f); break;
        case PyVal::Kind::Str: json_str(out, v.s); break;
        case PyVal::Kind::Tuple:
            out += '[';
            for (size_t k = 0; k < v.t.size(); k++) { if (k) out += ','; json_pyval(out, v.t[k]); }
            out += ']';
            break;
    }
}

// The status encoder (contract 4.8): value encoding V over the StatusVal tree. A coord is a plain list of its four reals. With sort_keys every Dict is
// visited in key order by std::string::compare: the byte order of valid UTF-8 equals code point order, the order of json.dumps(sort_keys=True).
void json_status(std::string& out, const StatusVal& v, bool sort_keys) {
    switch (v.kind()) {
        case StatusVal::Kind::None: out += "null"; break;
        case StatusVal::Kind::Bool: out += v.as_bool() ? "true" : "false"; break;
        case StatusVal::Kind::Int: out += std::to_string(v.as_int()); break;
        case StatusVal::Kind::Float: json_real(out, v.as_real()); break;
        case StatusVal::Kind::Str: json_str(out, v.as_str()); break;
        case StatusVal::Kind::List: {
            out += '[';
            bool first = true;
            for (const StatusVal& item : v.items()) { if (!first) out += ','; first = false; json_status(out, item, sort_keys); }
            out += ']';
            break;
        }
        case StatusVal::Kind::Dict: {
            using Entry = std::pair<std::string, StatusVal>;
            std::vector<const Entry*> order;
            order.reserve(v.entries().size());
            for (const Entry& e : v.entries()) order.push_back(&e);
            if (sort_keys)
                std::sort(order.begin(), order.end(), [](const Entry* a, const Entry* b) { return a->first.compare(b->first) < 0; });
            out += '{';
            bool first = true;
            for (const Entry* e : order) {
                if (!first) out += ',';
                first = false;
                json_str(out, e->first);
                out += ':';
                json_status(out, e->second, sort_keys);
            }
            out += '}';
            break;
        }
    }
}

}  // namespace ph::kc::chan
