#include "lexer.h"
#include "runtime.h"
#include "unicode_min.h"

#include <cctype>
#include <charconv>
#include <functional>
#include <map>
#include <string>
#include <vector>

#define FILENAME "jinja-lexer"

namespace jinja {

// Python's str.isspace() / re `\s` set, as UTF-8: Jinja2's `-` markers strip exactly these (NBSP, U+2000-U+200A, U+3000 ... included)
static size_t py_space_len(const std::string & s, size_t i) {
    if (i >= s.size()) return 0;
    const unsigned char c = static_cast<unsigned char>(s[i]);
    if ((c >= 9 && c <= 13) || (c >= 0x1c && c <= 0x20)) return 1;
    auto at = [&](size_t k) { return i + k < s.size() ? static_cast<unsigned char>(s[i + k]) : 0u; };
    if (c == 0xC2 && (at(1) == 0x85 || at(1) == 0xA0)) return 2;
    if (c == 0xE1 && at(1) == 0x9A && at(2) == 0x80) return 3;                                  // U+1680
    if (c == 0xE2 && at(1) == 0x80 && ((at(2) >= 0x80 && at(2) <= 0x8A) || at(2) == 0xA8 || at(2) == 0xA9 || at(2) == 0xAF)) return 3;   // U+2000-200A, 2028, 2029, 202F
    if (c == 0xE2 && at(1) == 0x81 && at(2) == 0x9F) return 3;                                  // U+205F
    if (c == 0xE3 && at(1) == 0x80 && at(2) == 0x80) return 3;                                  // U+3000
    return 0;
}
// the byte length of the whitespace character that ends at s[end), 0 if the character before `end` is not one
static size_t py_space_len_before(const std::string & s, size_t end) {
    for (size_t n = 1; n <= 3 && n <= end; n++) {
        if (py_space_len(s, end - n) == n) return n;
    }
    return 0;
}
static void py_lstrip(std::string & s) {
    size_t i = 0;
    while (size_t n = py_space_len(s, i)) i += n;
    s.erase(0, i);
}
static void py_rstrip(std::string & s) {
    size_t e = s.size();
    while (size_t n = py_space_len_before(s, e)) e -= n;
    s.erase(e);
}

lexer_result lexer::tokenize(const std::string & source) {
    std::vector<token> tokens;

    // NOTE: do NOT transform the source string (i.e. preprocessing), as we need to keep
    //       the original character positions for error reporting etc.
    std::string src = source;

    if (source.empty()) {
        return {tokens, src};
    }

    // Jinja2's lexer rebuilds the source as '\n'.join(source.splitlines()): every line boundary of str.splitlines() (\n \r \r\n
    // \v \f \x1c \x1d \x1e U+0085 U+2028 U+2029) becomes \n and ONE terminator at the very end disappears (keep_trailing_newline is off)
    {
        std::string out;
        out.reserve(src.size());
        size_t i = 0;
        bool pending = false;   // a line boundary was seen and no character since: a boundary at the end is dropped
        while (i < src.size()) {
            const unsigned char c = static_cast<unsigned char>(src[i]);
            size_t n = 0;
            if (c == '\r') n = (i + 1 < src.size() && src[i + 1] == '\n') ? 2 : 1;
            else if (c == '\n' || c == 0x0b || c == 0x0c || c == 0x1c || c == 0x1d || c == 0x1e) n = 1;
            else if (c == 0xC2 && i + 1 < src.size() && static_cast<unsigned char>(src[i + 1]) == 0x85) n = 2;
            else if (c == 0xE2 && i + 2 < src.size() && static_cast<unsigned char>(src[i + 1]) == 0x80 &&
                     (static_cast<unsigned char>(src[i + 2]) == 0xA8 || static_cast<unsigned char>(src[i + 2]) == 0xA9)) n = 3;
            if (n) {
                if (pending) out += '\n';   // the previous boundary now has a line after it
                pending = true;
                i += n;
                continue;
            }
            if (pending) { out += '\n'; pending = false; }
            out += static_cast<char>(c);
            i++;
        }
        // "a\n" -> "a" (the boundary is the terminator of the last line); "a\n\n" -> "a\n": one boundary pending at the end is dropped
        src = out;
    }
    if (src.empty()) {
        return {tokens, src};
    }

    size_t pos = 0;
    size_t start_pos = 0;
    size_t curly_bracket_depth = 0;

    using pred = std::function<bool(char)>;
    auto consume_while = [&](const pred & predicate) -> std::string {
        std::string str;
        while (predicate(src[pos])) {
            // check for escape char
            if (src[pos] == '\\') {
                // consume backslash
                ++pos;
                // check for end of input
                if (pos >= src.size()) {
                    throw lexer_exception("unexpected end of input after escape character", source, pos);
                }
                // add escaped char
                char escaped_char = src[pos++];
                // Jinja2 decodes a literal with Python's unicode-escape: \xhh \uhhhh \Uhhhhhhhh, octal \o \oo \ooo,
                // backslash-newline vanishes, an unknown escape keeps its backslash
                if (escaped_char == 'N') {
                    // \N{CHARACTER NAME} needs the Unicode name table (Jinja2 decodes it, a malformed one is a syntax error there)
                    throw lexer_exception("\\N{name} escapes are not supported (no Unicode name table)", source, pos);
                }
                const size_t hex_len = escaped_char == 'x' ? 2 : escaped_char == 'u' ? 4 : escaped_char == 'U' ? 8 : 0;
                if (hex_len) {
                    if (pos + hex_len > src.size()) {
                        throw lexer_exception("incomplete hexadecimal escape", source, pos);
                    }
                    unsigned int value = 0;
                    const char * first = &src[pos];
                    const char * last  = first + hex_len;
                    auto [ptr, ec] = std::from_chars(first, last, value, 16);
                    if (ec != std::errc{} || ptr != last) {
                        throw lexer_exception("invalid hexadecimal escape", source, pos);
                    }
                    if (value > 0x10ffff) {
                        throw lexer_exception("illegal Unicode character in a \\U escape", source, pos);
                    }
                    if (value >= 0xD800 && value <= 0xDFFF) {
                        // Python keeps a lone surrogate as one code point (a pair written as two escapes stays two); UTF-8 strings cannot
                        throw lexer_exception("a surrogate escape (\\ud800-\\udfff) cannot be held in a UTF-8 string", source, pos);
                    }
                    str += common_unicode_cpt_to_utf8(value);
                    pos += hex_len;
                    continue;
                }
                if (escaped_char >= '0' && escaped_char <= '7') {
                    unsigned int value = static_cast<unsigned int>(escaped_char - '0');
                    for (int k = 0; k < 2 && pos < src.size() && src[pos] >= '0' && src[pos] <= '7'; k++) {
                        value = value * 8 + static_cast<unsigned int>(src[pos++] - '0');
                    }
                    str += common_unicode_cpt_to_utf8(value);
                    continue;
                }
                if (escaped_char == '\n') {
                    continue;
                }
                if (escaped_char == 'a') {
                    str += '\a';
                    continue;
                }
                if (escape_chars.find(escaped_char) == escape_chars.end()) {
                    str += '\\';
                    str += escaped_char;
                    continue;
                }
                char unescaped_char = escape_chars.at(escaped_char);
                str += unescaped_char;
                continue;
            }

            str += src[pos++];
            if (pos > src.size()) {
                throw lexer_exception("unexpected end of input during consume_while", source, pos);
            }
        }
        return str;
    };

    // Jinja2 2.11: integer (\d+_)*\d+, float int "." int, or int ["." int] [eE] [+-] int; the underscores are dropped
    auto consume_digit_run = [&](std::string & out) {
        while (pos < src.size() && (is_integer(src[pos]) || (src[pos] == '_' && pos + 1 < src.size() && is_integer(src[pos + 1])))) {
            if (src[pos] != '_') out += src[pos];
            ++pos;
        }
    };
    auto consume_numeric = [&]() -> std::string {
        std::string num;
        consume_digit_run(num);
        if (pos + 1 < src.size() && src[pos] == '.' && is_integer(src[pos + 1])) {
            ++pos; // Consume '.'
            num += '.';
            consume_digit_run(num);
        }
        if (pos < src.size() && (src[pos] == 'e' || src[pos] == 'E')) {
            size_t q = pos + 1;
            if (q < src.size() && (src[q] == '+' || src[q] == '-')) ++q;
            if (q < src.size() && is_integer(src[q])) {
                num += 'e';
                if (src[pos + 1] == '-') num += '-';
                pos = q;
                consume_digit_run(num);
            }
        }
        return num;
    };

    auto next_pos_is = [&](std::initializer_list<char> chars, size_t n = 1) -> bool {
        if (pos + n >= src.size()) return false;
        for (char c : chars) {
            if (src[pos + n] == c) return true;
        }
        return false;
    };

    // kjinja: Klipper's jinja2.Environment('{%', '%}', '{', '}') sets neither trim_blocks nor
    // lstrip_blocks, so both are off (upstream turns both on for chat templates).

    // text\n[space]{block} --> text\n{block}
    bool opt_lstrip_blocks = false;

    // {block}\n[space]text --> {block}[space]text
    bool opt_trim_blocks = false;

    // kjinja: true between an expression's "{" and its matching "}"
    bool in_expression = false;

    // options set dynamically based on current/last block
    bool is_lstrip_block = false; // example: {%-
    bool is_rstrip_block = false; // example: -%}

    while (pos < src.size()) {
        start_pos = pos;
        // JJ_DEBUG("lexer main loop at pos %zu: '%s...'", pos, src.substr(pos, 10).c_str());

        // First, consume all text that is outside of a Jinja statement or expression
        token::type last_token_type = tokens.empty()
                                            ? token::close_statement // initial state
                                            : tokens.back().t;
        if (last_token_type == token::close_statement ||
            last_token_type == token::close_expression ||
            last_token_type == token::comment) {

            bool last_block_can_rm_newline = false;
            is_rstrip_block = false;
            if (pos > 3) {
                char c0 = src[pos - 3];
                char c1 = src[pos - 2];
                char c2 = src[pos - 1];
                // strip if: -[%}#]}text
                is_rstrip_block = c0 == '-'
                                    && (c1 == '%' || c1 == '#')
                                    && c2 == '}';
                // `{#-#}` is the opener `{#-` and a plain `#}`: the dash right after the opener is not a closing `-#}`
                if (is_rstrip_block && last_token_type == token::comment && pos - 3 <= tokens.back().pos + 2) is_rstrip_block = false;
                // kjinja: an expression closed by "-}" (the old "-}}") strips the same way
                if (last_token_type == token::close_expression && tokens.back().value == "-}") {
                    is_rstrip_block = true;
                }
                // match behavior of hf.js: exclude {{ and }} cases, regex: ([#%-]})
                last_block_can_rm_newline = (c1 == '#' || c1 == '%' || c1 == '-') && c2 == '}';
            }

            size_t start = pos;
            size_t end = start;
            while (pos < src.size() &&
                    // Keep going until we hit the next Jinja statement or expression
                    // kjinja: any "{" starts a tag, {% and {# are told apart below
                    src[pos] != '{') {
                end = ++pos;
            }

            // equivalent to hf.js code: template.replace(/^[ \t]*({[#%-])/gm, "$1");
            if (opt_lstrip_blocks && src[pos] == '{' && next_pos_is({'%', '#', '-'})) {
                size_t current = end;
                while (current > start) {
                    char c = src[current - 1];
                    if (current == 1) {
                        end = 0; // Trim from the start of the string
                        break;
                    }
                    if (c == '\n') {
                        end = current; // Trim from the start of the line
                        break;
                    }
                    if (!std::isspace(static_cast<unsigned char>(c))) {
                        break; // Found non-whitespace before newline, keep
                    }
                    --current;
                }
            }

            std::string text = src.substr(start, end - start);

            // equivalent to hf.js code: template.replace(/([#%-]})\n/g, "$1");
            if (opt_trim_blocks && last_block_can_rm_newline) {
                if (!text.empty() && text.front() == '\n') {
                    text.erase(text.begin());
                }
            }

            if (is_rstrip_block) {
                // example: {last_block}[space]text
                // doing lstrip on text, effectively rstrip the LAST block
                // JJ_DEBUG("RSTRIP block detected, current text: '%s'", text.c_str());
                py_lstrip(text);
            }

            // kjinja: "{-" is an expression opener that strips (the old "{{-"), as "{%-" and "{#-"
            is_lstrip_block = src[pos] == '{' && ((next_pos_is({'%', '#'}) && next_pos_is({'-'}, 2)) || next_pos_is({'-'}));
            if (is_lstrip_block) {
                // example: text[space]{current_block}
                // doing rstrip on text, effectively lstrip the CURRENT block
                // JJ_DEBUG("LSTRIP block detected, current text: '%s'", text.c_str());
                py_rstrip(text);
            }

            if (!text.empty()) {
                // JJ_DEBUG("consumed text: '%s'", text.c_str());
                tokens.push_back({token::text, text, start_pos});
                continue;
            }
        }

        // Possibly consume a comment
        // TODO: handle lstrip/rstrip for comments? (not important for now)
        if (src[pos] == '{' && next_pos_is( {'#'} )) {
            start_pos = pos;
            pos += 2; // Skip the opening {#
            std::string comment;
            while (!(src[pos] == '#' && next_pos_is( {'}'} ))) {
                if (pos + 2 >= src.size()) {
                    throw lexer_exception("missing end of comment tag", source, pos);
                }
                comment += src[pos++];
            }
            JJ_DEBUG("consumed comment: '%s'", comment.c_str());
            tokens.push_back({token::comment, comment, start_pos});
            pos += 2; // Skip the closing #}
            continue;
        }

        bool ate_dash = false;
        if (src[pos] == '-' && (
                last_token_type == token::open_expression ||
                last_token_type == token::open_statement)
        ) {
            ate_dash = true;
            JJ_DEBUG("lexer main loop at pos %zu: '%s...'", pos, src.substr(pos, 10).c_str());
            pos++; // consume '-' in {%- or {{-
            if (pos >= src.size()) break;
        }

        if (src[pos] == '+' && last_token_type == token::open_expression && !ate_dash) {
            pos++; // "{+" is the no-strip form of the expression opener in Jinja2 (the same as "{%+"): the "+" is not an operator
            if (pos >= src.size()) break;
        }

        // Consume (and ignore) all whitespace inside Jinja statements or expressions
        // (Jinja2's \s+ is Unicode: NBSP, U+2003 and the other Python spaces are skipped too)
        while (size_t n = py_space_len(src, pos)) pos += n;

        if (pos >= src.size()) break;

        char ch = src[pos];

        // kjinja: the expression delimiters. "{%" and "{#" were already handled (statement via the
        // table below, comment above), so a "{" outside any tag is an expression opener. Inside an
        // expression, "}" closes it only at brace depth 0; deeper ones belong to dict literals.
        // String literals are consumed whole further down, so braces inside them never get here.
        if (ch == '{' && !in_expression && !(pos + 1 < src.size() && src[pos + 1] == '%') &&
            (last_token_type == token::close_statement || last_token_type == token::close_expression ||
             last_token_type == token::comment || last_token_type == token::text)) {
            start_pos = pos;
            tokens.push_back({token::open_expression, "{", start_pos});
            in_expression = true;
            curly_bracket_depth = 0;
            ++pos;
            continue;
        }
        if (ch == '-' && in_expression && curly_bracket_depth == 0 && pos + 1 < src.size() && src[pos + 1] == '}') {
            start_pos = pos;
            tokens.push_back({token::close_expression, "-}", start_pos});
            in_expression = false;
            pos += 2;
            continue;
        }
        if (ch == '}' && in_expression && curly_bracket_depth == 0) {
            start_pos = pos;
            tokens.push_back({token::close_expression, "}", start_pos});
            in_expression = false;
            ++pos;
            continue;
        }

        // Try to match one of the tokens in the mapping table
        bool matched = false;
        for (const auto & [seq, typ] : ordered_mapping_table) {
            start_pos = pos;
            if (pos + seq.size() <= src.size() && src.substr(pos, seq.size()) == seq) {
                tokens.push_back({typ, seq, start_pos});
                if (typ == token::open_statement) {
                    curly_bracket_depth = 0;
                } else if (typ == token::open_curly_bracket) {
                    ++curly_bracket_depth;
                } else if (typ == token::close_curly_bracket) {
                    if (curly_bracket_depth > 0) --curly_bracket_depth;
                }

                pos += seq.size();
                matched = true;
                // kjinja: `{% raw %}...{% endraw %}` is literal text, as in Jinja2 (the tags vanish, `-` strips whitespace)
                const size_t nt = tokens.size();
                if (typ == token::close_statement && nt >= 3 && tokens[nt - 2].t == token::identifier && tokens[nt - 2].value == "raw" &&
                        tokens[nt - 3].t == token::open_statement) {
                    const bool strip_head = seq == "-%}";
                    size_t scan = pos;
                    size_t body_end = std::string::npos, after = 0;
                    bool strip_tail = false, strip_after = false;
                    while ((scan = src.find("{%", scan)) != std::string::npos) {
                        size_t q = scan + 2;
                        const bool minus_before = q < src.size() && (src[q] == '-' || src[q] == '+');
                        const bool is_minus = q < src.size() && src[q] == '-';
                        if (minus_before) ++q;
                        while (size_t sn = py_space_len(src, q)) q += sn;
                        if (src.compare(q, 6, "endraw") == 0) {
                            q += 6;
                            while (size_t sn = py_space_len(src, q)) q += sn;
                            if (q < src.size() && src[q] == '-') { strip_after = true; ++q; }
                            if (q + 1 < src.size() && src[q] == '%' && src[q + 1] == '}') {
                                body_end = scan; strip_tail = is_minus; after = q + 2;
                                break;
                            }
                            strip_after = false;
                        }
                        scan += 2;
                    }
                    if (body_end == std::string::npos) {
                        // Jinja2 2.11: a raw block that never ends is a syntax error, except at the very end of the template ("{% raw %}" alone renders "")
                        if (pos < src.size()) throw lexer_exception("Missing end of raw directive", source, pos);
                        body_end = pos; after = src.size(); strip_tail = false; strip_after = false;
                    }
                    std::string body = src.substr(pos, body_end - pos);
                    if (strip_head) py_lstrip(body);
                    if (strip_tail) py_rstrip(body);
                    const size_t raw_start = tokens[nt - 3].pos;
                    tokens.resize(nt - 3);
                    if (!body.empty()) tokens.push_back({token::text, body, raw_start});
                    pos = after;
                    if (strip_after) while (size_t sn = py_space_len(src, pos)) pos += sn;
                    // an empty comment makes the next text count as text after a closed tag
                    tokens.push_back({token::comment, "", pos});
                }
                break; // continue main loop
            }
        }
        if (matched) continue; // continue main loop

        // Strings
        if (ch == '\'' || ch == '"') {
            start_pos = pos;
            ++pos; // Skip opening quote
            std::string str = consume_while([ch](char c) { return c != ch; });
            // JJ_DEBUG("consumed string literal: '%s'", str.c_str());
            tokens.push_back({token::string_literal, str, start_pos});
            ++pos; // Skip closing quote
            continue;
        }

        // Numbers
        if (is_integer(ch)) {
            start_pos = pos;
            std::string num;
            if (start_pos > 0 && src[start_pos - 1] == '.') consume_digit_run(num);   // Jinja2's float pattern has a (?<!\.) lookbehind: `a.0.1` is a.0 then .1
            else num = consume_numeric();
            // JJ_DEBUG("consumed numeric literal: '%s'", num.c_str());
            tokens.push_back({token::numeric_literal, num, start_pos});
            continue;
        }

        // Identifiers
        if (is_word(ch)) {
            start_pos = pos;
            std::string word = consume_while(is_word);
            // JJ_DEBUG("consumed identifier: '%s'", word.c_str());
            tokens.push_back({token::identifier, word, start_pos});
            continue;
        }

        throw lexer_exception(std::string("unexpected character: ") + ch, source, pos);
    }

    return {std::move(tokens), src};
}

} // namespace jinja
