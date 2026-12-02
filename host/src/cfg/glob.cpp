// SPDX-License-Identifier: GPL-3.0-only
#include "ph/cfg/glob.h"

#include "ph/cfg/path.h"
#include "ph/cfg/pyrules.h"

#include <algorithm>

namespace ph::cfg {

bool glob_has_magic(std::string_view s) { return s.find_first_of("*?[") != std::string_view::npos; }

namespace {

using U32 = std::u32string;

// One element of a translated pattern (fnmatch.translate output, before the STAR pass).
struct Tok {
    enum Kind { Lit, Any, Set, Never, Star } kind = Lit;
    char32_t cp = 0;
    bool negate = false;
    std::vector<std::pair<char32_t, char32_t>> ranges;  // Set members, inclusive
    Tok() = default;
    explicit Tok(Kind k) : kind(k) {}
    bool matches(char32_t c) const {
        switch (kind) {
            case Lit: return c == cp;
            case Any: return true;
            case Never: return false;
            default: break;
        }
        bool in = false;
        for (auto& r : ranges) {
            if (c >= r.first && c <= r.second) { in = true; break; }
        }
        return in != negate;
    }
};

bool decode_all(std::string_view s, U32& out) {
    if (!utf8_valid(s)) return false;
    for (size_t i = 0; i < s.size();) {
        char32_t cp = 0;
        size_t n = utf8_decode(s, i, cp);
        if (n == 0) return false;
        out.push_back(cp);
        i += n;
    }
    return true;
}

// The regex class body that fnmatch.translate builds (its escapes included) is parsed the way sre_parse reads a class:
// '\x' is the literal x, an unescaped '-' between two items makes a range, a leading ']' is a member.
Tok parse_class(const U32& cls) {
    Tok t;
    t.kind = Tok::Set;
    size_t i = 0;
    if (i < cls.size() && cls[i] == U'^') {
        t.negate = true;
        ++i;
    }
    auto item = [&](size_t& k) -> char32_t {
        char32_t c = cls[k++];
        if (c == U'\\' && k < cls.size()) c = cls[k++];
        return c;
    };
    while (i < cls.size()) {
        char32_t c1 = item(i);
        if (i < cls.size() && cls[i] == U'-') {
            ++i;
            if (i >= cls.size()) {  // '-' just before the closing ']': both are literals
                t.ranges.push_back({c1, c1});
                t.ranges.push_back({U'-', U'-'});
                break;
            }
            char32_t c2 = item(i);
            if (c2 < c1) return Tok(Tok::Never);  // re.error "bad character range" in Python; fnmatch removes these, kept for safety
            t.ranges.push_back({c1, c2});
        } else {
            t.ranges.push_back({c1, c1});
        }
    }
    return t;
}

// The '[' branch of fnmatch.translate (fnmatch.py:93-145). i is just after the '['. Returns false (leaving i) when there is no closing ']'.
bool translate_set(const U32& pat, size_t& i, Tok& out) {
    const size_t n = pat.size();
    size_t j = i;
    if (j < n && pat[j] == U'!') ++j;
    if (j < n && pat[j] == U']') ++j;
    while (j < n && pat[j] != U']') ++j;
    if (j >= n) return false;
    U32 stuff = pat.substr(i, j - i);
    if (stuff.find(U'-') == U32::npos) {
        U32 r;
        for (char32_t c : stuff) {
            r.push_back(c);
            if (c == U'\\') r.push_back(c);
        }
        stuff = r;
    } else {
        std::vector<U32> chunks;
        size_t k = pat[i] == U'!' ? i + 2 : i + 1;
        size_t ii = i;
        for (;;) {
            size_t f = k > j ? U32::npos : pat.find(U'-', k);
            if (f == U32::npos || f >= j) break;
            k = f;
            chunks.push_back(pat.substr(ii, k - ii));
            ii = k + 1;
            k = k + 3;
        }
        U32 chunk = pat.substr(ii, j - ii);
        if (!chunk.empty()) chunks.push_back(chunk);
        else if (!chunks.empty()) chunks.back().push_back(U'-');
        for (size_t m = chunks.size(); m-- > 1;) {
            if (chunks[m - 1].empty() || chunks[m].empty()) continue;  // IndexError in Python; unreachable (middle chunks have 2+ characters)
            if (chunks[m - 1].back() > chunks[m][0]) {
                chunks[m - 1] = chunks[m - 1].substr(0, chunks[m - 1].size() - 1) + chunks[m].substr(1);
                chunks.erase(chunks.begin() + static_cast<std::ptrdiff_t>(m));
            }
        }
        U32 r;
        for (size_t m = 0; m < chunks.size(); ++m) {
            if (m) r.push_back(U'-');
            for (char32_t c : chunks[m]) {
                if (c == U'\\' || c == U'-') r.push_back(U'\\');
                r.push_back(c);
            }
        }
        stuff = r;
    }
    U32 esc;
    for (char32_t c : stuff) {
        if (c == U'&' || c == U'~' || c == U'|') esc.push_back(U'\\');
        esc.push_back(c);
    }
    stuff = esc;
    i = j + 1;
    if (stuff.empty()) {
        out = Tok(Tok::Never);
    } else if (stuff == U"!") {
        out = Tok(Tok::Any);
    } else {
        if (stuff[0] == U'!') stuff = U'^' + stuff.substr(1);
        else if (stuff[0] == U'^' || stuff[0] == U'[') stuff = U'\\' + stuff;
        out = parse_class(stuff);
    }
    return true;
}

std::vector<Tok> translate(const U32& pat) {
    std::vector<Tok> res;
    size_t i = 0;
    const size_t n = pat.size();
    while (i < n) {
        char32_t c = pat[i++];
        if (c == U'*') {
            if (res.empty() || res.back().kind != Tok::Star) res.push_back(Tok(Tok::Star));
        } else if (c == U'?') {
            res.push_back(Tok(Tok::Any));
        } else if (c == U'[') {
            Tok t;
            if (translate_set(pat, i, t)) {
                res.push_back(t);
            } else {
                Tok l;
                l.cp = U'[';
                res.push_back(l);
            }
        } else {
            Tok l;
            l.cp = c;
            res.push_back(l);
        }
    }
    return res;
}

bool seg_at(const std::vector<Tok>& toks, size_t b, size_t e, const U32& name, size_t pos) {
    if (pos + (e - b) > name.size()) return false;
    for (size_t k = b; k < e; ++k)
        if (!toks[k].matches(name[pos + (k - b)])) return false;
    return true;
}

}  // namespace

bool fnmatch_case(std::string_view name, std::string_view pattern) {
    U32 n, p;
    if (!decode_all(name, n) || !decode_all(pattern, p)) return false;
    std::vector<Tok> toks = translate(p);
    // Segments between stars: first (anchored at the start), interior ones (atomic first occurrence), last (anchored at the end).
    std::vector<std::pair<size_t, size_t>> segs;
    size_t b = 0;
    for (size_t k = 0; k <= toks.size(); ++k) {
        if (k == toks.size() || toks[k].kind == Tok::Star) {
            segs.push_back({b, k});
            b = k + 1;
        }
    }
    if (segs.size() == 1) return n.size() == segs[0].second - segs[0].first && seg_at(toks, segs[0].first, segs[0].second, n, 0);
    size_t pos = 0;
    if (!seg_at(toks, segs[0].first, segs[0].second, n, 0)) return false;
    pos = segs[0].second - segs[0].first;
    for (size_t s = 1; s + 1 < segs.size(); ++s) {
        size_t len = segs[s].second - segs[s].first;
        bool found = false;
        for (size_t q = pos; q + len <= n.size(); ++q) {
            if (seg_at(toks, segs[s].first, segs[s].second, n, q)) {
                pos = q + len;
                found = true;
                break;
            }
        }
        if (!found) return false;
    }
    const auto& last = segs.back();
    size_t len = last.second - last.first;
    if (len == 0) return true;
    if (n.size() < pos + len) return false;
    return seg_at(toks, last.first, last.second, n, n.size() - len);
}

namespace {

std::string join_nz(const std::string& d, const std::string& b) { return py_join(d, b); }

// _glob1: names of the literal directory `dir` that match `pattern` (dironly keeps directories only).
std::vector<std::string> glob1(const FileSource& fs, const std::string& dir, const std::string& pattern, bool dironly) {
    std::vector<std::string> names, out;
    if (!fs.list(dir, names)) return out;
    const bool pattern_hidden = !pattern.empty() && pattern[0] == '.';
    for (auto& nm : names) {
        if (dironly && fs.stat(join_nz(dir, nm)) != NodeKind::Dir) continue;
        if (!pattern_hidden && !nm.empty() && nm[0] == '.') continue;  // plan P1: hidden names are dropped unless the PATTERN starts with '.'
        if (fnmatch_case(nm, pattern)) out.push_back(nm);
    }
    return out;
}

// _glob0: a literal basename only needs to exist; an empty one (pattern ended with '/') needs the directory.
std::vector<std::string> glob0(const FileSource& fs, const std::string& dir, const std::string& base) {
    if (!base.empty()) {
        if (fs.stat(join_nz(dir, base)) != NodeKind::None) return {base};
    } else if (fs.stat(dir) == NodeKind::Dir) {
        return {base};
    }
    return {};
}

std::vector<std::string> iglob(const FileSource& fs, const std::string& pathname) {
    std::string dirname, basename;
    py_split(pathname, dirname, basename);
    if (!glob_has_magic(pathname)) {
        if (!basename.empty()) {
            if (fs.stat(pathname) != NodeKind::None) return {pathname};
        } else if (fs.stat(dirname) == NodeKind::Dir) {
            return {pathname};
        }
        return {};
    }
    // The directory part, innermost last: level 0 is the whole pattern, level k+1 the dirname of level k while that has magic.
    struct Level { std::string base; };
    std::vector<Level> levels;
    std::string cur = pathname, d = dirname, b = basename;
    for (;;) {
        levels.push_back({b});
        if (d.empty() || d == cur || !glob_has_magic(d)) break;
        cur = d;
        py_split(cur, d, b);
    }
    std::vector<std::string> dirs = {d};  // the literal directory below the innermost level ("" lists the working directory)
    for (size_t lv = levels.size(); lv-- > 0;) {
        const bool dironly = lv != 0;
        const std::string& base = levels[lv].base;
        std::vector<std::string> next;
        for (auto& dir : dirs) {
            std::vector<std::string> names = glob_has_magic(base) ? glob1(fs, dir, base, dironly) : glob0(fs, dir, base);
            for (auto& nm : names) next.push_back(py_join(dir, nm));
        }
        dirs.swap(next);
    }
    return dirs;
}

}  // namespace

std::vector<std::string> glob_match(const FileSource& fs, std::string_view pattern) {
    std::vector<std::string> r = iglob(fs, std::string(pattern));
    std::sort(r.begin(), r.end());
    return r;
}

}  // namespace ph::cfg
