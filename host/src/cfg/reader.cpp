// SPDX-License-Identifier: GPL-3.0-only
// Port of configparser.RawConfigParser._read (CPython 3.12.3, Lib/configparser.py:974-1096) as Klipper configures it:
// RawConfigParser(strict=False, inline_comment_prefixes=(';', '#')), default comment prefixes ('#', ';'), delimiters '=' and ':',
// empty_lines_in_values=True, no valueless options, optionxform = lower (ASCII here, non-ASCII names are a host issue).
#include "ph/cfg/reader.h"

#include "ph/cfg/pyrules.h"

#include <cstdio>
#include <set>
#include <string>
#include <utility>

namespace ph::cfg {

namespace {

constexpr size_t kNone = static_cast<size_t>(-1);
constexpr size_t kMaxRepeatedIssues = 16;  // listed issues per code and buffer (B1)

// line[index-1].isspace(), the code point that ends right before `index`.
bool prev_is_space(std::string_view line, size_t index) {
    if (index == 0) return false;
    size_t j = index - 1;
    while (j > 0 && (static_cast<unsigned char>(line[j]) & 0xC0) == 0x80 && index - j < 4) --j;
    char32_t cp = 0;
    size_t n = utf8_decode(line, j, cp);
    if (n == 0 || j + n != index) return false;
    return is_py_space(cp);
}

bool has_high_byte(std::string_view s) {
    for (char c : s)
        if (static_cast<unsigned char>(c) >= 0x80) return true;
    return false;
}

// SECTCRE.match(value): '[' + greedy '.+' + ']' ; the header is value[1:rfind(']')], needs one character at least.
bool match_header(std::string_view value, std::string_view& header) {
    if (value.empty() || value[0] != '[') return false;
    size_t close = value.rfind(']');
    if (close == std::string_view::npos || close < 2) return false;
    header = value.substr(1, close - 1);
    return true;
}

// OPTCRE.match(value): (.*?)\s*(=|:)\s*(.*)$ ; the name ends where the whitespace run before the FIRST delimiter starts.
bool match_option(std::string_view value, std::string_view& name, std::string_view& val) {
    size_t d = value.find_first_of("=:");
    if (d == std::string_view::npos) return false;
    // walk back over the whitespace code points that directly precede d
    size_t w = d;
    while (w > 0) {
        size_t j = w - 1;
        while (j > 0 && (static_cast<unsigned char>(value[j]) & 0xC0) == 0x80 && w - j < 4) --j;
        char32_t cp = 0;
        size_t n = utf8_decode(value, j, cp);
        if (n == 0 || j + n != w || !is_py_space(cp)) break;
        w = j;
    }
    name = value.substr(0, w);
    val = value.substr(d + 1);
    return true;
}

}  // namespace

ParserCore::ParserCore(ConfigStore& st, const Limits& lim, ParserProfile p) : store_(st), lim_(lim), prof_(p) {}

ReadStatus ParserCore::read(std::string_view text, std::string_view source, uint16_t file, uint32_t first_line) {
    ReadStatus rs;
    SectionRec* cursect = nullptr;
    // the open option: only it accumulates; flushed at the next option, header or the end of the buffer
    bool open = false;
    std::string open_name, open_value;
    Origin open_origin;
    size_t indent_level = 0;
    bool have_err = false;
    std::string err_text;
    bool inexact = false;
    std::string overflow_seen;

    auto issue = [&](const char* code, uint32_t lineno, std::string t) {
        rs.host.push_back(HostIssue{code, Origin{file, first_line + lineno - 1}, std::move(t)});
    };
    // B1: the per-line host issues (non-ASCII names, over-long lines) are listed for the first kMaxRepeatedIssues of each code in this
    // buffer; the rest are counted and ONE summary issue per code (HostIssue::count > 1) follows at the end, so the first issue never moves
    // and a file of 50,000 such lines cannot grow the report without bound.
    struct Capped { const char* code; size_t listed = 0, extra = 0; uint32_t first_line = 0; };
    Capped capped[2] = {{"ph-nonascii-name"}, {"ph-limit-line"}};
    auto capped_issue = [&](int k, uint32_t lineno, const char* t) {
        Capped& c = capped[k];
        if (c.listed < kMaxRepeatedIssues) {
            ++c.listed;
            issue(c.code, lineno, t);
        } else if (c.extra++ == 0) {
            c.first_line = lineno;
        }
    };
    auto flush = [&]() {
        if (!open) return;
        std::string_view v = py_rstrip(open_value);
        store_.set_value(*cursect, open_name, v, open_origin);
        open = false;
    };
    auto note_overflow = [&](uint32_t lineno) {
        std::string_view o = store_.overflow();
        if (!o.empty() && overflow_seen != o) {
            overflow_seen = std::string(o);
            issue(overflow_seen.c_str(), lineno, "limit reached, nothing more is stored");
        }
    };
    auto bad_line = [&](uint32_t lineno, std::string_view line) {
        PyRepr r = py_repr_str(line);
        inexact = inexact || r.inexact;
        if (!have_err) {
            PyRepr sr = py_repr_str(source);
            inexact = inexact || sr.inexact;
            err_text = "Source contains parsing errors: " + sr.text;
            have_err = true;
        }
        char buf[32];
        std::snprintf(buf, sizeof buf, "\n\t[line %2u]: ", lineno);
        err_text += buf;
        err_text += r.text;
    };

    uint32_t lineno = 0;
    size_t pos = 0;
    bool missing = false;
    // strict profile: elements_added of _read (sections other than [DEFAULT], and (section, option) pairs)
    ReadStatus::Code dup = ReadStatus::Ok;
    std::set<std::string> sections_added;
    std::set<std::pair<std::string, std::string>> options_added;
    std::string cur_name;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        size_t end = nl == std::string_view::npos ? text.size() : nl + 1;
        std::string_view line = text.substr(pos, end - pos);
        pos = end;
        ++lineno;
        std::string_view body = (nl == std::string_view::npos) ? line : line.substr(0, line.size() - 1);
        if (body.size() > lim_.max_line_bytes) capped_issue(1, lineno, "line longer than the limit");

        // strip inline comments (nested while of _read, ported literally)
        size_t comment_start = kNone;
        if (prof_.inline_prefixes) {
            struct P { char c; size_t next; bool active; } ps[2] = {{';', 0, true}, {'#', 0, true}};
            while (comment_start == kNone && (ps[0].active || ps[1].active)) {
                for (auto& p : ps) {
                    if (!p.active) continue;
                    size_t idx = line.find(p.c, p.next);
                    if (idx == std::string_view::npos) {
                        p.active = false;
                        continue;
                    }
                    p.next = idx + 1;
                    if (idx == 0 || prev_is_space(line, idx)) comment_start = comment_start < idx ? comment_start : idx;
                }
            }
        }
        // strip full line comments
        {
            std::string_view st = py_strip(line);
            if (!st.empty() && (st[0] == '#' || st[0] == ';')) comment_start = 0;
        }
        std::string_view value = py_strip(comment_start == kNone ? line : line.substr(0, comment_start));
        if (value.empty()) {
            // an empty line is added to the open value, but only if there was no comment on the line
            if (comment_start == kNone && cursect && open) open_value += '\n';
            continue;
        }
        size_t cur_indent = py_indent(line);
        if (cursect && open && cur_indent > indent_level) {
            open_value += '\n';
            open_value.append(value);
            continue;
        }
        indent_level = cur_indent;
        std::string_view header;
        std::string_view oname, oval;
        if (match_header(value, header)) {
            flush();
            if (prof_.strict && header != "DEFAULT" && !sections_added.emplace(header).second) {
                dup = ReadStatus::DuplicateSection;
                break;
            }
            cur_name.assign(header);
            if (has_high_byte(header)) capped_issue(0, lineno, "section name has a byte >= 0x80");
            cursect = &store_.open_section(header, Origin{file, first_line + lineno - 1});
            note_overflow(lineno);
        } else if (!cursect) {
            PyRepr fr = py_repr_str(source), lr = py_repr_str(line);
            inexact = inexact || fr.inexact || lr.inexact;
            char buf[32];
            std::snprintf(buf, sizeof buf, "%u", lineno);
            err_text = "File contains no section headers.\nfile: " + fr.text + ", line: " + buf + "\n" + lr.text;
            missing = true;
            break;
        } else if (match_option(value, oname, oval)) {
            flush();
            if (oname.empty()) bad_line(lineno, line);
            std::string lname = ascii_lower(oname);
            if (prof_.strict && !options_added.emplace(cur_name, lname).second) {
                dup = ReadStatus::DuplicateOption;
                break;
            }
            if (has_high_byte(oname)) capped_issue(0, lineno, "option name has a byte >= 0x80");
            Origin where{file, first_line + lineno - 1};
            std::string_view v = py_strip(oval);
            if (lname.empty()) {
                // optname '' is falsy in _read: stored, never continued
                store_.set_value(*cursect, lname, py_rstrip(v), where);
            } else {
                open = true;
                open_name = std::move(lname);
                open_value.assign(v);
                open_origin = where;
            }
            note_overflow(lineno);
        } else {
            bad_line(lineno, line);
        }
    }
    flush();  // finally: _join_multiline_values()
    note_overflow(lineno);
    for (const Capped& c : capped) {
        if (c.extra == 0) continue;
        HostIssue h{c.code, Origin{file, first_line + c.first_line - 1}, std::to_string(c.extra) + " more " + c.code + " issues in this buffer are not listed"};
        h.count = c.extra;
        rs.host.push_back(std::move(h));
    }
    if (dup != ReadStatus::Ok) {
        rs.code = dup;  // Python raises at once: a pending ParsingError and the text are dropped
    } else if (missing) {
        rs.code = ReadStatus::MissingSectionHeader;
        rs.text = err_text;
    } else if (have_err) {
        rs.code = ReadStatus::ParsingError;
        rs.text = err_text;
    }
    rs.inexact = inexact && rs.code != ReadStatus::Ok && dup == ReadStatus::Ok;
    return rs;
}

ReadStatus append_fileconfig(ConfigStore& st, const Limits& lim, std::string_view data, std::string_view source, uint16_t file, uint32_t first_line) {
    if (data.empty()) return ReadStatus{};
    if (data.find('#') == std::string_view::npos) {  // nothing to cut (the include walker has cut every line already): no second copy of the text
        ParserCore plain(st, lim);
        return plain.read(data, source, file, first_line);
    }
    std::string buf;
    buf.reserve(data.size());
    size_t pos = 0;
    while (pos <= data.size()) {
        size_t nl = data.find('\n', pos);
        size_t end = nl == std::string_view::npos ? data.size() : nl;
        std::string_view line = data.substr(pos, end - pos);
        size_t h = line.find('#');
        buf.append(h == std::string_view::npos ? line : line.substr(0, h));
        if (nl == std::string_view::npos) break;
        buf += '\n';
        pos = nl + 1;
    }
    ParserCore core(st, lim);
    return core.read(buf, source, file, first_line);
}

}  // namespace ph::cfg
