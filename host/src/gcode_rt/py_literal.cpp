// SPDX-License-Identifier: GPL-3.0-only
// A hand-written recursive descent over the literal grammar, following CPython 3.12's tokenizer where it matters
// (numbers with underscores and prefixes, string prefixes and escapes, newline and indentation rules).
#include "ph/gcode_rt/py_literal.h"

#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <utility>
#include <vector>

namespace ph::gc {
namespace {

constexpr int kMaxNesting = 100;

struct LitError {
    std::string msg;
};

[[noreturn]] void fail(const std::string& m) { throw LitError{m}; }

bool is_digit(char c) { return c >= '0' && c <= '9'; }
bool is_ident(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || is_digit(c) || (static_cast<unsigned char>(c) >= 0x80);
}
int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

void put_utf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

// What a parsed expression is. `unary` marks a signed number (a sign applies only to a plain number constant),
// `big` an int literal of magnitude 2^63 that only a minus sign can make valid.
struct Node {
    jinja::value v;
    bool unary = false;
    bool big = false;
};

// Python equality for dict keys (str, int, float, bool, None).
bool num_of(const jinja::value& v, bool& is_int, int64_t& i, double& d) {
    switch (v->kind) {
        case jinja::value_kind::INTEGER: is_int = true; i = v->as_int(); return true;
        case jinja::value_kind::BOOLEAN: is_int = true; i = v->as_bool() ? 1 : 0; return true;
        case jinja::value_kind::REAL: is_int = false; d = v->as_float(); return true;
        default: return false;
    }
}

bool int_equals_double(int64_t i, double d) {
    if (!(d >= -9223372036854775808.0 && d < 9223372036854775808.0)) return false;  // also false for nan
    if (d != std::floor(d)) return false;
    return static_cast<int64_t>(d) == i;
}

bool keys_equal(const jinja::value& a, const jinja::value& b) {
    using jinja::value_kind;
    if (a->kind == value_kind::NONE || b->kind == value_kind::NONE) return a->kind == b->kind;
    if (a->kind == value_kind::STRING || b->kind == value_kind::STRING) {
        return a->kind == b->kind && a->as_string().str() == b->as_string().str();
    }
    bool ai = false, bi = false;
    int64_t ia = 0, ib = 0;
    double da = 0, db = 0;
    if (!num_of(a, ai, ia, da) || !num_of(b, bi, ib, db)) return false;
    if (ai && bi) return ia == ib;
    if (!ai && !bi) return da == db;
    return ai ? int_equals_double(ia, db) : int_equals_double(ib, da);
}

class Parser {
public:
    explicit Parser(std::string_view t) : s_(t) {}

    jinja::value run() {
        // ast.literal_eval strips leading blanks and tabs, then parses in eval mode
        while (p_ < s_.size() && (s_[p_] == ' ' || s_[p_] == '\t')) p_++;
        skip_blank_lines(true);
        std::vector<jinja::value> items;
        Node first = parse_expr();
        finalize(first);
        skip_ws();
        jinja::value result = first.v;
        if (peek() == ',') {
            items.push_back(first.v);
            while (peek() == ',') {
                p_++;
                skip_ws();
                if (at_end() || peek() == '\n') break;
                Node n = parse_expr();
                finalize(n);
                items.push_back(n.v);
                skip_ws();
            }
            result = jinja::mk_val<jinja::value_tuple>(std::move(items));
        }
        if (!at_end()) {
            if (peek() != '\n') fail("invalid syntax");
            p_++;
            skip_blank_lines(false);
        }
        return result;
    }

private:
    std::string_view s_;
    size_t p_ = 0;
    int brackets_ = 0;  // open brackets: newlines are blanks inside them
    int nesting_ = 0;

    bool at_end() const { return p_ >= s_.size(); }
    char peek(size_t off = 0) const { return p_ + off < s_.size() ? s_[p_ + off] : '\0'; }

    // At the start of a logical line: blank and comment-only lines are skipped; content on an indented line is
    // an error, and so is an indented empty last line. `leading` additionally requires some content.
    void skip_blank_lines(bool leading) {
        for (;;) {
            int col = 0;
            while (p_ < s_.size() && (s_[p_] == ' ' || s_[p_] == '\t' || s_[p_] == '\f')) {
                if (s_[p_] == ' ') col++;
                else if (s_[p_] == '\t') col = (col / 8 + 1) * 8;
                else col = 0;
                p_++;
            }
            if (at_end()) {
                if (leading) fail("unexpected EOF while parsing");
                if (col > 0) fail("unindent does not match / unexpected indent");
                return;
            }
            char c = s_[p_];
            if (c == '#') {
                while (p_ < s_.size() && s_[p_] != '\n') p_++;
                c = peek();
            }
            if (c == '\n') {
                p_++;
                continue;
            }
            if (c == '\0' && at_end()) continue;
            if (!leading) fail("invalid syntax");
            if (col > 0) fail("unexpected indent");
            return;
        }
    }

    // Blanks between tokens: spaces, tabs, form feeds, comments, backslash-newline; a newline only inside brackets.
    void skip_ws() {
        for (;;) {
            if (at_end()) return;
            char c = s_[p_];
            if (c == ' ' || c == '\t' || c == '\f') {
                p_++;
            } else if (c == '#') {
                while (p_ < s_.size() && s_[p_] != '\n') p_++;
            } else if (c == '\\') {
                if (peek(1) != '\n') fail("unexpected character after line continuation character");
                p_ += 2;
                if (at_end()) fail("unexpected EOF while parsing");
            } else if (c == '\n' && brackets_ > 0) {
                p_++;
            } else {
                return;
            }
        }
    }

    void finalize(const Node& n) {
        if (n.big) fail("integer literal out of range (int64)");
    }

    Node parse_expr() {
        skip_ws();
        char c = peek();
        if (c == '-' || c == '+') {
            p_++;
            skip_ws();
            Node operand = parse_atom();
            if (!operand.v || operand.unary) fail("malformed node or string");
            if (operand.v->kind != jinja::value_kind::INTEGER && operand.v->kind != jinja::value_kind::REAL) {
                fail("malformed node or string");
            }
            Node out;
            out.unary = true;
            if (operand.big) {
                if (c == '+') fail("integer literal out of range (int64)");
                out.v = kj_int(INT64_MIN);
            } else if (operand.v->kind == jinja::value_kind::INTEGER) {
                int64_t i = operand.v->as_int();
                out.v = kj_int(c == '-' ? -i : i);
            } else {
                double d = operand.v->as_float();
                out.v = kj_float(c == '-' ? -d : d);
            }
            return out;
        }
        return parse_atom();
    }

    struct DepthGuard {
        Parser& p;
        explicit DepthGuard(Parser& pp) : p(pp) {
            if (++p.nesting_ > kMaxNesting) fail("too many nested brackets");
        }
        ~DepthGuard() { p.nesting_--; }
    };

    // length of a str prefix (r, R, u, U or none) when it is directly followed by a quote, else -1
    int string_prefix_len() const {
        char c = peek();
        if (c == '\'' || c == '"') return 0;
        if ((c == 'r' || c == 'R' || c == 'u' || c == 'U') && (peek(1) == '\'' || peek(1) == '"')) return 1;
        return -1;
    }

    Node parse_atom() {
        DepthGuard guard(*this);
        skip_ws();
        if (at_end()) fail("unexpected EOF while parsing");
        char c = peek();
        if (is_digit(c) || (c == '.' && is_digit(peek(1)))) return parse_number();
        if (string_prefix_len() >= 0) return parse_strings();
        if (c == '[') return parse_list();
        if (c == '(') return parse_paren();
        if (c == '{') return parse_dict();
        if (is_ident(c)) {
            size_t start = p_;
            while (p_ < s_.size() && is_ident(s_[p_])) p_++;
            std::string_view w = s_.substr(start, p_ - start);
            Node n;
            if (w == "True") n.v = kj_bool(true);
            else if (w == "False") n.v = kj_bool(false);
            else if (w == "None") n.v = kj_none();
            else fail("malformed node or string: name '" + std::string(w) + "'");
            return n;
        }
        fail(std::string("invalid syntax at '") + c + "'");
    }

    // digits with single underscores between them, at least one digit
    void digitpart() {
        if (!is_digit(peek())) fail("invalid decimal literal");
        for (;;) {
            while (is_digit(peek())) p_++;
            if (peek() == '_') {
                p_++;
                if (!is_digit(peek())) fail("invalid decimal literal");
            } else {
                return;
            }
        }
    }

    Node parse_number() {
        size_t start = p_;
        Node n;
        char c = peek();
        if (c == '0' && (peek(1) == 'x' || peek(1) == 'X' || peek(1) == 'o' || peek(1) == 'O' || peek(1) == 'b' || peek(1) == 'B')) {
            char k = peek(1);
            unsigned base = (k == 'x' || k == 'X') ? 16 : (k == 'o' || k == 'O') ? 8 : 2;
            p_ += 2;
            unsigned long long mag = 0;
            bool overflow = false;
            for (;;) {
                if (peek() == '_') p_++;
                int d = hex_val(peek());
                if (d < 0 || static_cast<unsigned>(d) >= base) fail("invalid digit in literal");
                while ((d = hex_val(peek())) >= 0 && static_cast<unsigned>(d) < base) {
                    if (mag > (UINT64_MAX - static_cast<unsigned>(d)) / base) overflow = true;
                    else mag = mag * base + static_cast<unsigned>(d);
                    p_++;
                }
                if (peek() != '_') break;
            }
            after_number();
            return int_node(mag, overflow);
        }
        bool is_float = false;
        if (c == '.') {
            p_++;
            digitpart();
            is_float = true;
        } else {
            digitpart();
            if (peek() == '.') {
                p_++;
                if (is_digit(peek())) digitpart();
                is_float = true;
            }
        }
        if (peek() == 'e' || peek() == 'E') {
            size_t q = 1;
            if (peek(q) == '+' || peek(q) == '-') q++;
            if (is_digit(peek(q))) {
                p_ += q;
                digitpart();
                is_float = true;
            }
        }
        std::string text;
        for (size_t i = start; i < p_; i++) {
            if (s_[i] != '_') text += s_[i];
        }
        after_number();
        if (is_float) {
            n.v = kj_float(std::strtod(text.c_str(), nullptr));
            return n;
        }
        // an int: leading zeros are only legal when every digit is zero
        if (text.size() > 1 && text[0] == '0') {
            for (char d : text) {
                if (d != '0') fail("leading zeros in decimal integer literals are not permitted");
            }
        }
        unsigned long long mag = 0;
        bool overflow = false;
        for (char d : text) {
            unsigned dv = static_cast<unsigned>(d - '0');
            if (mag > (UINT64_MAX - dv) / 10) overflow = true;
            else mag = mag * 10 + dv;
        }
        return int_node(mag, overflow);
    }

    // a number must not run into a name, a suffix such as j, or a stray digit
    void after_number() {
        if (is_ident(peek())) fail("invalid number literal");
    }

    Node int_node(unsigned long long mag, bool overflow) {
        Node n;
        if (overflow || mag > (1ULL << 63)) fail("integer literal out of range (int64)");
        if (mag == (1ULL << 63)) {
            n.big = true;
            n.v = kj_int(INT64_MIN);
            return n;
        }
        n.v = kj_int(static_cast<long long>(mag));
        return n;
    }

    Node parse_strings() {
        std::string out;
        for (;;) {
            int plen = string_prefix_len();
            if (plen < 0) break;
            bool raw = plen == 1 && (peek() == 'r' || peek() == 'R');
            p_ += static_cast<size_t>(plen);
            string_body(out, raw);
            skip_ws();
        }
        Node n;
        n.v = kj_str(out);
        return n;
    }

    void string_body(std::string& out, bool raw) {
        char q = s_[p_++];
        bool triple = false;
        if (peek() == q && peek(1) == q) {
            triple = true;
            p_ += 2;
        } else if (peek() == q) {
            p_++;  // the empty string ''
            return;
        }
        for (;;) {
            if (at_end()) fail("unterminated string literal");
            char c = s_[p_];
            if (c == q) {
                if (!triple) {
                    p_++;
                    return;
                }
                if (peek(1) == q && peek(2) == q) {
                    p_ += 3;
                    return;
                }
                out += c;
                p_++;
                continue;
            }
            if (c == '\n' && !triple) fail("unterminated string literal");
            if (c != '\\') {
                out += c;
                p_++;
                continue;
            }
            p_++;
            if (at_end()) fail("unterminated string literal");
            char e = s_[p_];
            if (raw) {
                out += '\\';
                out += e;
                p_++;
                continue;
            }
            switch (e) {
                case '\n': p_++; break;
                case '\\': out += '\\'; p_++; break;
                case '\'': out += '\''; p_++; break;
                case '"': out += '"'; p_++; break;
                case 'a': out += '\a'; p_++; break;
                case 'b': out += '\b'; p_++; break;
                case 'f': out += '\f'; p_++; break;
                case 'n': out += '\n'; p_++; break;
                case 'r': out += '\r'; p_++; break;
                case 't': out += '\t'; p_++; break;
                case 'v': out += '\v'; p_++; break;
                case '0': case '1': case '2': case '3': case '4': case '5': case '6': case '7': {
                    uint32_t v = 0;
                    int n = 0;
                    while (n < 3 && peek() >= '0' && peek() <= '7') {
                        v = v * 8 + static_cast<uint32_t>(peek() - '0');
                        p_++;
                        n++;
                    }
                    put_utf8(out, v);
                    break;
                }
                case 'x': case 'u': case 'U': {
                    int digits = e == 'x' ? 2 : e == 'u' ? 4 : 8;
                    p_++;
                    uint32_t v = 0;
                    for (int i = 0; i < digits; i++) {
                        int h = hex_val(peek());
                        if (h < 0) fail("truncated escape");
                        v = v * 16 + static_cast<uint32_t>(h);
                        p_++;
                    }
                    if (v > 0x10FFFF) fail("illegal Unicode character");
                    if (v >= 0xD800 && v <= 0xDFFF) fail("lone surrogate escape (documented deviation)");
                    put_utf8(out, v);
                    break;
                }
                case 'N': fail("\\N{...} escapes are not supported (documented deviation)");
                default:
                    out += '\\';  // an unknown escape keeps its backslash; the next char is handled normally
                    break;
            }
        }
    }

    Node parse_list() {
        p_++;
        brackets_++;
        auto arr = jinja::mk_val<jinja::value_array>();
        skip_ws();
        while (peek() != ']') {
            Node e = parse_expr();
            finalize(e);
            arr->push_back(e.v);
            skip_ws();
            if (peek() == ',') {
                p_++;
                skip_ws();
            } else if (peek() != ']') {
                fail("invalid syntax in list");
            }
        }
        p_++;
        brackets_--;
        Node n;
        n.v = arr;
        return n;
    }

    Node parse_paren() {
        p_++;
        brackets_++;
        skip_ws();
        Node n;
        if (peek() == ')') {
            p_++;
            brackets_--;
            n.v = jinja::mk_val<jinja::value_tuple>(std::vector<jinja::value>{});
            return n;
        }
        Node first = parse_expr();
        skip_ws();
        if (peek() == ')') {
            p_++;
            brackets_--;
            return first;  // (expr) is the expression itself; a sign inside is remembered
        }
        if (peek() != ',') fail("invalid syntax in parentheses");
        finalize(first);
        std::vector<jinja::value> items{first.v};
        while (peek() == ',') {
            p_++;
            skip_ws();
            if (peek() == ')') break;
            Node e = parse_expr();
            finalize(e);
            items.push_back(e.v);
            skip_ws();
        }
        if (peek() != ')') fail("invalid syntax in tuple");
        p_++;
        brackets_--;
        n.v = jinja::mk_val<jinja::value_tuple>(std::move(items));
        return n;
    }

    Node parse_dict() {
        p_++;
        brackets_++;
        std::vector<std::pair<jinja::value, jinja::value>> entries;
        skip_ws();
        while (peek() != '}') {
            Node k = parse_expr();
            finalize(k);
            using jinja::value_kind;
            value_kind kk = k.v->kind;
            if (kk != value_kind::STRING && kk != value_kind::INTEGER && kk != value_kind::REAL &&
                kk != value_kind::BOOLEAN && kk != value_kind::NONE) {
                // unhashable (list, dict) raises TypeError; a tuple key makes json.dumps raise TypeError
                fail("dict key type is not str, int, float, bool or None");
            }
            skip_ws();
            if (peek() != ':') fail("invalid syntax in dict");
            p_++;
            Node v = parse_expr();
            finalize(v);
            bool found = false;
            for (auto& e : entries) {
                if (keys_equal(e.first, k.v)) {
                    e.second = v.v;  // the first key object and its position stay, the last value wins
                    found = true;
                    break;
                }
            }
            if (!found) entries.emplace_back(k.v, v.v);
            skip_ws();
            if (peek() == ',') {
                p_++;
                skip_ws();
            } else if (peek() != '}') {
                fail("invalid syntax in dict");
            }
        }
        p_++;
        brackets_--;
        auto o = jinja::mk_val<jinja::value_object>();
        for (auto& e : entries) o->insert(e.first, e.second);
        Node n;
        n.v = o;
        return n;
    }
};

}  // namespace

LiteralResult py_literal_eval(std::string_view text) {
    LiteralResult r;
    // CPython rejects a NUL byte; universal newlines turn \r\n and \r into \n before tokenizing
    std::string norm;
    norm.reserve(text.size());
    for (size_t i = 0; i < text.size(); i++) {
        char c = text[i];
        if (c == '\0') {
            r.error = "source code string cannot contain null bytes";
            return r;
        }
        if (c == '\r') {
            if (i + 1 < text.size() && text[i + 1] == '\n') i++;
            norm += '\n';
        } else {
            norm += c;
        }
    }
    try {
        Parser p(norm);
        r.value = p.run();
        r.ok = true;
    } catch (const LitError& e) {
        r.error = e.msg;
        r.value = jinja::value();
    }
    return r;
}

}  // namespace ph::gc
