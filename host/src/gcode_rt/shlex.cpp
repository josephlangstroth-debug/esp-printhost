// SPDX-License-Identifier: GPL-3.0-only
#include "ph/gcode_rt/shlex.h"

namespace ph::gc {

namespace {

inline bool is_ws(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
inline bool is_comment(char c) { return c == '#' || c == ';'; }
inline bool is_quote(char c) { return c == '\'' || c == '"'; }

}  // namespace

bool shlex_split(std::string_view s, std::vector<std::string>& out) {
    out.clear();
    enum State { Space, Word, Quote, Escape };
    State state = Space;
    char quote = 0;          // the open quote character while in Quote, or the quote an escape came from
    State escaped_from = Word;  // 'escapedstate': Word, or Quote (with `quote` set)
    std::string token;
    bool quoted = false;
    size_t i = 0;
    const size_t n = s.size();

    auto skip_line = [&]() {  // instream.readline(): through the next '\n'
        while (i < n && s[i] != '\n') i++;
        if (i < n) i++;
    };
    auto emit = [&]() {
        out.push_back(token);
        token.clear();
        quoted = false;
        state = Space;
    };

    for (;;) {
        bool eof = i >= n;
        char c = eof ? 0 : s[i++];
        switch (state) {
        case Space:
            if (eof) return true;
            if (is_ws(c)) continue;  // token empty here: nothing to emit
            if (is_comment(c)) { skip_line(); continue; }
            if (c == '\\') { escaped_from = Word; state = Escape; continue; }
            if (is_quote(c)) { quote = c; state = Quote; continue; }
            token = std::string(1, c);
            state = Word;
            continue;
        case Quote:
            quoted = true;
            if (eof) { out.clear(); return false; }  // No closing quotation
            if (c == quote) state = Word;
            else if (c == '\\' && quote == '"') { escaped_from = Quote; state = Escape; }
            else token += c;
            continue;
        case Escape:
            if (eof) { out.clear(); return false; }  // No escaped character
            // inside quotes only the quote itself or the escape character may be escaped
            if (escaped_from == Quote && c != '\\' && c != quote) token += '\\';
            token += c;
            state = escaped_from;
            continue;
        case Word:
            if (eof) { emit(); return true; }
            if (is_ws(c)) { emit(); continue; }
            if (is_comment(c)) { skip_line(); emit(); continue; }
            if (is_quote(c)) { quote = c; state = Quote; continue; }
            if (c == '\\') { escaped_from = Word; state = Escape; continue; }
            token += c;
            continue;
        }
    }
}

}  // namespace ph::gc
