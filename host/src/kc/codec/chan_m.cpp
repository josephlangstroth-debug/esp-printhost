// SPDX-License-Identifier: GPL-3.0-only
// M-channel JSON lines and hexfloat (contract sections 3.6 and 4.2). A hand-written writer and a small reader: no nlohmann (ph_kc_codec stays
// ESP-portable), no unordered containers (a file that writes a channel keeps its output order by construction), and no number goes through a
// double (clocks are uint64 and are parsed digit by digit).
#include <ph/kc/chan_m.h>
#include <ph/kc/cmdenc.h>
#include <ph/kc/pyvlq.h>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace ph::kc {

namespace {

const char kHexDigits[] = "0123456789abcdef";

bool is_hex_digit(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
bool is_digit(char c) { return c >= '0' && c <= '9'; }

}  // namespace

// ---------------------------------------------------------------------------------------------------------------- hexfloat

std::string hexfloat(double v) {
    uint64_t b;
    std::memcpy(&b, &v, sizeof b);
    const bool neg = (b >> 63) != 0;
    const int e = static_cast<int>((b >> 52) & 0x7ff);
    const uint64_t mant = b & ((uint64_t(1) << 52) - 1);
    if (e == 0x7ff) return mant ? "nan" : (neg ? "-inf" : "inf");
    std::string s = neg ? "-" : "";
    if (e == 0 && mant == 0) return s + "0x0.0p+0";
    s += e == 0 ? "0x0." : "0x1.";
    for (int shift = 48; shift >= 0; shift -= 4) s += kHexDigits[(mant >> shift) & 0xf];
    const int p = e == 0 ? -1022 : e - 1023;
    s += 'p';
    s += p < 0 ? '-' : '+';
    s += std::to_string(p < 0 ? -p : p);
    return s;
}

bool parse_hexfloat(std::string_view s, double& out) {
    size_t i = 0;
    const bool neg = !s.empty() && s[0] == '-';
    if (neg) i = 1;
    const std::string_view body = s.substr(i);
    if (body == "inf") { out = neg ? -HUGE_VAL : HUGE_VAL; return true; }
    if (body == "nan") {
        if (neg) return false;
        out = std::nan("");
        return true;
    }
    // 0x <hex digits> [. <hex digits>] p [+|-] <digits>
    if (body.size() < 3 || body[0] != '0' || body[1] != 'x') return false;
    size_t k = 2, mant_digits = 0;
    while (k < body.size() && is_hex_digit(body[k])) { k++; mant_digits++; }
    if (k < body.size() && body[k] == '.') {
        k++;
        while (k < body.size() && is_hex_digit(body[k])) { k++; mant_digits++; }
    }
    if (mant_digits == 0 || k >= body.size() || body[k] != 'p') return false;
    k++;
    if (k < body.size() && (body[k] == '+' || body[k] == '-')) k++;
    const size_t exp_start = k;
    while (k < body.size() && is_digit(body[k])) k++;
    if (k == exp_start || k != body.size()) return false;
    const std::string text(s);   // NUL-terminated copy for strtod
    char* end = nullptr;
    const double v = std::strtod(text.c_str(), &end);
    if (end != text.c_str() + text.size()) return false;
    if (v == HUGE_VAL || v == -HUGE_VAL) return false;
    out = v;
    return true;
}

// ---------------------------------------------------------------------------------------------------------------- writer

namespace {

void append_u(std::string& out, uint64_t v) { out += std::to_string(v); }
void append_i(std::string& out, int64_t v) { out += std::to_string(v); }

void append_u_escape(std::string& out, unsigned cu) {
    out += "\\u";
    for (int shift = 12; shift >= 0; shift -= 4) out += kHexDigits[(cu >> shift) & 0xf];
}

// JSON string with ensure_ascii as Python's json.dumps writes it: ", \ and the short escapes by name, everything outside space..~ as \uXXXX
// (code points above the BMP as a surrogate pair). A byte sequence that is not UTF-8 becomes U+FFFD.
void append_json_string(std::string& out, const std::string& s) {
    out += '"';
    const size_t n = s.size();
    for (size_t i = 0; i < n;) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            i++;
            if (c == '"') out += "\\\"";
            else if (c == '\\') out += "\\\\";
            else if (c == '\n') out += "\\n";
            else if (c == '\r') out += "\\r";
            else if (c == '\t') out += "\\t";
            else if (c == '\b') out += "\\b";
            else if (c == '\f') out += "\\f";
            else if (c < 0x20 || c == 0x7f) append_u_escape(out, c);
            else out += static_cast<char>(c);
            continue;
        }
        unsigned len = 0, cp = 0, min_cp = 0;
        if (c >= 0xc2 && c <= 0xdf) { len = 2; cp = c & 0x1f; min_cp = 0x80; }
        else if (c >= 0xe0 && c <= 0xef) { len = 3; cp = c & 0x0f; min_cp = 0x800; }
        else if (c >= 0xf0 && c <= 0xf4) { len = 4; cp = c & 0x07; min_cp = 0x10000; }
        bool ok = len != 0 && i + len <= n;
        for (unsigned j = 1; ok && j < len; j++) {
            const unsigned char cc = static_cast<unsigned char>(s[i + j]);
            if ((cc & 0xc0) != 0x80) ok = false;
            else cp = (cp << 6) | (cc & 0x3f);
        }
        if (ok && (cp < min_cp || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff))) ok = false;
        if (!ok) { append_u_escape(out, 0xfffd); i++; continue; }
        i += len;
        if (cp >= 0x10000) {
            cp -= 0x10000;
            append_u_escape(out, 0xd800 + (cp >> 10));
            append_u_escape(out, 0xdc00 + (cp & 0x3ff));
        } else {
            append_u_escape(out, cp);
        }
    }
    out += '"';
}

void append_hex(std::string& out, const uint8_t* p, size_t n) {
    for (size_t i = 0; i < n; i++) { out += kHexDigits[p[i] >> 4]; out += kHexDigits[p[i] & 15]; }
}

[[noreturn]] void undecodable(const Dictionary& d, const McuMsg& m, size_t index, const std::string& why) {
    size_t pos = 0;
    int64_t id = 0;
    if (PyVlq::decode(m.bytes.data(), m.bytes.size(), pos, true, id) && !((id >= INT_MIN && id <= INT_MAX) && d.by_id(static_cast<int>(id))))
        throw std::runtime_error("unknown msgid " + std::to_string(id));
    throw std::runtime_error("undecodable payload of record " + std::to_string(index) + ": " + why);
}

}  // namespace

void write_m_jsonl(std::FILE* f, const RecordingSink& sink, const Dictionary& d) {
    const auto& recs = sink.records();
    std::string line;
    for (size_t idx = 0; idx < recs.size(); idx++) {
        const RecordingSink::Rec& r = recs[idx];
        const McuMsg& m = r.msg;
        DecodedMsg dm;
        std::string why;
        if (!decode_payload(d, m.bytes.data(), m.bytes.size(), dm, &why)) undecodable(d, m, idx, why);
        line.clear();
        line += "{\"i\":";
        append_u(line, idx);
        if (r.case_id >= 0) { line += ",\"case\":"; append_i(line, r.case_id); }
        line += ",\"q\":";
        append_u(line, m.cq);
        line += ",\"phase\":\"";
        line += r.phase;
        line += "\",\"py\":";
        line += m.from_python ? "true" : "false";
        line += ",\"name\":";
        append_json_string(line, dm.def->name);
        line += ",\"bytes\":\"";
        append_hex(line, m.bytes.data(), m.bytes.size());
        line += "\",\"args\":[";
        // a CommandWrapper send: its integers as given (the reference's Python ints), not the 32-bit masked decode
        const bool given = m.from_python && m.py_ints.size() == dm.args.size();
        for (size_t a = 0; a < dm.args.size(); a++) {
            const auto& arg = dm.args[a];
            if (a) line += ',';
            line += '[';
            append_json_string(line, arg.first);
            line += ',';
            switch (arg.second.k) {
                case CmdValue::K::Int: append_i(line, given ? m.py_ints[a] : arg.second.i); break;
                case CmdValue::K::Str: append_json_string(line, arg.second.s); break;
                case CmdValue::K::Bytes:
                    line += '"';
                    append_hex(line, arg.second.b.data(), arg.second.b.size());
                    line += '"';
                    break;
            }
            line += ']';
        }
        line += "],\"min_clock\":";
        append_u(line, m.min_clock);
        line += ",\"req_clock\":";
        append_u(line, m.req_clock);
        line += ",\"notify_id\":";
        append_u(line, m.notify_id);
        line += "}\n";
        if (std::fwrite(line.data(), 1, line.size(), f) != line.size()) throw std::runtime_error("write_m_jsonl: write error");
    }
}

// ---------------------------------------------------------------------------------------------------------------- reader

namespace {

struct ParseError {
    std::string why;
};

// A cursor over one line. Every parse_* throws ParseError; read_m_jsonl turns it into the error text.
class Cursor {
public:
    Cursor(const char* p, const char* e) : p_(p), e_(e) {}

    void ws() { while (p_ < e_ && (*p_ == ' ' || *p_ == '\t')) p_++; }
    bool at_end() { ws(); return p_ == e_; }
    bool peek_is(char c) { ws(); return p_ < e_ && *p_ == c; }
    const char* pos() const { return p_; }

    void expect(char c) {
        ws();
        if (p_ >= e_ || *p_ != c) fail(std::string("expected '") + c + "'");
        p_++;
    }
    bool accept(char c) {
        if (!peek_is(c)) return false;
        p_++;
        return true;
    }
    bool accept_word(const char* w) {
        ws();
        const size_t n = std::strlen(w);
        if (static_cast<size_t>(e_ - p_) < n || std::memcmp(p_, w, n) != 0) return false;
        p_ += n;
        return true;
    }
    [[noreturn]] void fail(const std::string& why) const { throw ParseError{why}; }

    // a JSON string, decoded to UTF-8; the span including the quotes is available through the two positions around the call
    std::string parse_string() {
        expect('"');
        std::string out;
        for (;;) {
            if (p_ >= e_) fail("unterminated string");
            const unsigned char c = static_cast<unsigned char>(*p_++);
            if (c == '"') return out;
            if (c < 0x20) fail("control character in string");
            if (c != '\\') { out += static_cast<char>(c); continue; }
            if (p_ >= e_) fail("unterminated string");
            const char esc = *p_++;
            switch (esc) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    unsigned cp = hex4();
                    if (cp >= 0xd800 && cp <= 0xdbff) {
                        if (e_ - p_ < 2 || p_[0] != '\\' || p_[1] != 'u') fail("lone surrogate in string");
                        p_ += 2;
                        const unsigned lo = hex4();
                        if (lo < 0xdc00 || lo > 0xdfff) fail("lone surrogate in string");
                        cp = 0x10000 + ((cp - 0xd800) << 10) + (lo - 0xdc00);
                    } else if (cp >= 0xdc00 && cp <= 0xdfff) {
                        fail("lone surrogate in string");
                    }
                    put_utf8(out, cp);
                    break;
                }
                default: fail("bad escape in string");
            }
        }
    }

    // The digits of a JSON integer (an optional '-', no leading zeros, no fraction or exponent), as text.
    std::string integer_text() {
        ws();
        const char* s = p_;
        if (p_ < e_ && *p_ == '-') p_++;
        if (p_ >= e_ || !is_digit(*p_)) fail("expected an integer");
        if (*p_ == '0') p_++;
        else while (p_ < e_ && is_digit(*p_)) p_++;
        if (p_ < e_ && (is_digit(*p_) || *p_ == '.' || *p_ == 'e' || *p_ == 'E')) fail("expected an integer");
        return std::string(s, static_cast<size_t>(p_ - s));
    }

    uint64_t parse_u64() {
        ws();
        if (p_ < e_ && *p_ == '-') fail("expected a non-negative integer");
        const std::string t = integer_text();
        uint64_t v = 0;
        for (char c : t) {
            const unsigned dgt = static_cast<unsigned>(c - '0');
            if (v > (UINT64_MAX - dgt) / 10) fail("integer out of range");
            v = v * 10 + dgt;
        }
        return v;
    }

    int64_t parse_i64() {
        ws();
        const bool neg = p_ < e_ && *p_ == '-';
        const std::string t = integer_text();
        uint64_t mag = 0;
        for (size_t k = neg ? 1 : 0; k < t.size(); k++) {
            const unsigned dgt = static_cast<unsigned>(t[k] - '0');
            if (mag > (UINT64_MAX - dgt) / 10) fail("integer out of range");
            mag = mag * 10 + dgt;
        }
        if (neg ? mag > (uint64_t(1) << 63) : mag > static_cast<uint64_t>(INT64_MAX)) fail("integer out of range");
        return neg ? static_cast<int64_t>(0 - mag) : static_cast<int64_t>(mag);
    }

    bool parse_bool() {
        if (accept_word("true")) return true;
        if (accept_word("false")) return false;
        fail("expected true or false");
    }

    // any JSON value, skipped
    void skip_value(int depth = 0) {
        if (depth > 32) fail("nesting too deep");
        ws();
        if (p_ >= e_) fail("expected a value");
        const char c = *p_;
        if (c == '"') { parse_string(); return; }
        if (c == '{' || c == '[') {
            const char close = c == '{' ? '}' : ']';
            p_++;
            if (accept(close)) return;
            for (;;) {
                if (c == '{') { parse_string(); expect(':'); }
                skip_value(depth + 1);
                if (accept(',')) continue;
                expect(close);
                return;
            }
        }
        if (accept_word("true") || accept_word("false") || accept_word("null")) return;
        if (c == '-' || is_digit(c)) {   // a number of any shape
            p_++;
            while (p_ < e_ && (is_digit(*p_) || *p_ == '.' || *p_ == 'e' || *p_ == 'E' || *p_ == '+' || *p_ == '-')) p_++;
            return;
        }
        fail("unexpected character");
    }

private:
    unsigned hex4() {
        if (e_ - p_ < 4) fail("bad \\u escape");
        unsigned v = 0;
        for (int k = 0; k < 4; k++) {
            const char c = *p_++;
            if (!is_hex_digit(c)) fail("bad \\u escape");
            v = v * 16 + static_cast<unsigned>(is_digit(c) ? c - '0' : (c | 0x20) - 'a' + 10);
        }
        return v;
    }
    static void put_utf8(std::string& out, unsigned cp) {
        if (cp < 0x80) { out += static_cast<char>(cp); }
        else if (cp < 0x800) { out += static_cast<char>(0xc0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3f)); }
        else if (cp < 0x10000) { out += static_cast<char>(0xe0 | (cp >> 12)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3f)); out += static_cast<char>(0x80 | (cp & 0x3f)); }
        else { out += static_cast<char>(0xf0 | (cp >> 18)); out += static_cast<char>(0x80 | ((cp >> 12) & 0x3f)); out += static_cast<char>(0x80 | ((cp >> 6) & 0x3f)); out += static_cast<char>(0x80 | (cp & 0x3f)); }
    }

    const char* p_;
    const char* e_;
};

enum Key { kI = 1, kQ = 2, kPhase = 4, kPy = 8, kName = 16, kBytes = 32, kArgs = 64, kRequired = 127 };

void parse_args(Cursor& c, std::vector<std::pair<std::string, std::string>>& args) {
    args.clear();
    c.expect('[');
    if (c.accept(']')) return;
    for (;;) {
        c.expect('[');
        std::string name = c.parse_string();
        c.expect(',');
        std::string value;
        if (c.peek_is('"')) {
            const char* s = c.pos();
            c.parse_string();
            value.assign(s, static_cast<size_t>(c.pos() - s));
        } else {
            value = c.integer_text();
        }
        c.expect(']');
        args.emplace_back(std::move(name), std::move(value));
        if (c.accept(',')) continue;
        c.expect(']');
        return;
    }
}

// null -> false (and the value left alone); an integer -> true
bool parse_u64_or_null(Cursor& c, uint64_t& v) {
    if (c.accept_word("null")) return false;
    v = c.parse_u64();
    return true;
}

MRec parse_record(Cursor& c) {
    MRec r;
    r.i = 0; r.q = 0; r.q_null = false; r.phase = 'C'; r.py = false;
    unsigned seen = 0;
    c.expect('{');
    if (!c.accept('}')) {
        for (;;) {
            const std::string key = c.parse_string();
            c.expect(':');
            if (key == "i") { r.i = c.parse_i64(); seen |= kI; }
            else if (key == "case") { r.case_id = c.parse_i64(); }
            else if (key == "q") {
                if (c.accept_word("null")) { r.q_null = true; r.q = 0; }
                else { r.q_null = false; r.q = c.parse_i64(); }
                seen |= kQ;
            }
            else if (key == "phase") {
                const std::string p = c.parse_string();
                if (p != "C" && p != "R") c.fail("phase must be \"C\" or \"R\"");
                r.phase = p[0];
                seen |= kPhase;
            }
            else if (key == "py") { r.py = c.parse_bool(); seen |= kPy; }
            else if (key == "name") { r.name = c.parse_string(); seen |= kName; }
            else if (key == "bytes") { r.bytes_hex = c.parse_string(); seen |= kBytes; }
            else if (key == "args") { parse_args(c, r.args_json); seen |= kArgs; }
            else if (key == "min_clock") { r.has_min = parse_u64_or_null(c, r.min_clock); if (!r.has_min) r.min_clock = 0; }
            else if (key == "req_clock") { r.has_req = parse_u64_or_null(c, r.req_clock); if (!r.has_req) r.req_clock = 0; }
            else if (key == "notify_id") { if (!parse_u64_or_null(c, r.notify_id)) r.notify_id = 0; }
            else c.skip_value();
            if (c.accept(',')) continue;
            c.expect('}');
            break;
        }
    }
    if (!c.at_end()) c.fail("text after the record");
    if ((seen & kRequired) != kRequired) {
        static const char* const names[] = {"i", "q", "phase", "py", "name", "bytes", "args"};
        for (int k = 0; k < 7; k++)
            if (!(seen & (1u << k))) c.fail(std::string("missing key \"") + names[k] + "\"");
    }
    return r;
}

}  // namespace

bool read_m_jsonl(std::istream& in, std::vector<MRec>& out, std::string* err) {
    std::string text;
    size_t lineno = 0;
    while (std::getline(in, text)) {
        lineno++;
        if (!text.empty() && text.back() == '\r') text.pop_back();
        Cursor probe(text.data(), text.data() + text.size());
        if (probe.at_end()) continue;
        try {
            Cursor c(text.data(), text.data() + text.size());
            out.push_back(parse_record(c));
        } catch (const ParseError& e) {
            if (err) *err = "line " + std::to_string(lineno) + ": " + e.why;
            return false;
        }
    }
    if (in.bad()) {
        if (err) *err = "read error after line " + std::to_string(lineno);
        return false;
    }
    return true;
}

}  // namespace ph::kc
