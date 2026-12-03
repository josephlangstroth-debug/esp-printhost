// SPDX-License-Identifier: GPL-3.0-only
// decode_payload and format_text (contract section 3.2): MessageFormat.parse / format_params of msgproto.py over the Dictionary tables.
#include <ph/kc/cmdenc.h>
#include <climits>
#include <cstdio>

namespace ph::kc {

CmdValue CmdValue::Int(int64_t v) { CmdValue c; c.k = K::Int; c.i = v; return c; }
CmdValue CmdValue::Str(std::string v) { CmdValue c; c.k = K::Str; c.s = std::move(v); return c; }
CmdValue CmdValue::Bytes(std::vector<uint8_t> v) { CmdValue c; c.k = K::Bytes; c.b = std::move(v); return c; }

namespace {

bool is_dynamic(PT t) { return t == PT::Str || t == PT::ProgmemBuf || t == PT::Buf; }
bool is_signed(PT t) { return t == PT::I32 || t == PT::I16; }

// repr() of a Python bytes object: single quotes unless the content has ' and no "; \\, \n, \r, \t and \xNN escapes
std::string bytes_repr(const std::vector<uint8_t>& b) {
    bool has_sq = false, has_dq = false;
    for (uint8_t c : b) { if (c == '\'') has_sq = true; if (c == '"') has_dq = true; }
    const char quote = (has_sq && !has_dq) ? '"' : '\'';
    std::string out = "b";
    out += quote;
    for (uint8_t c : b) {
        if (c == static_cast<uint8_t>(quote) || c == '\\') { out += '\\'; out += static_cast<char>(c); }
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c < 0x20 || c >= 0x7f) { char h[5]; std::snprintf(h, sizeof h, "\\x%02x", c); out += h; }
        else out += static_cast<char>(c);
    }
    out += quote;
    return out;
}

std::string arg_text(const CmdValue& v) {
    switch (v.k) {
        case CmdValue::K::Int: return std::to_string(v.i);
        case CmdValue::K::Str: return v.s;
        case CmdValue::K::Bytes: return bytes_repr(v.b);
    }
    return std::string();
}

void replace_all(std::string& s, const std::string& from, const std::string& to) {
    for (size_t pos = 0; (pos = s.find(from, pos)) != std::string::npos; pos += to.size()) s.replace(pos, from.size(), to);
}

// OutputFormat.parse's text: convert_msg_format (every type token to %s, in msgproto.py's order), then Python's % operator over the values
bool output_text(const MsgDef& d, const std::vector<std::string>& vals, std::string& out) {
    std::string f = d.format;
    for (const char* t : {"%u", "%i", "%hu", "%hi", "%c", "%.*s", "%*s"}) replace_all(f, t, "%s");
    size_t next = 0;
    out.clear();
    for (size_t i = 0; i < f.size(); i++) {
        if (f[i] != '%') { out += f[i]; continue; }
        if (i + 1 < f.size() && f[i + 1] == '%') { out += '%'; i++; continue; }
        if (i + 1 < f.size() && f[i + 1] == 's' && next < vals.size()) { out += vals[next++]; i++; continue; }
        return false;   // Python's % raises here (a specifier it cannot fill)
    }
    return next == vals.size();
}

}  // namespace

bool decode_payload(const Dictionary& d, const uint8_t* p, size_t n, DecodedMsg& out, std::string* err) {
    auto fail = [&](const std::string& why) { if (err) *err = why; return false; };
    out = DecodedMsg();
    size_t pos = 0;
    int64_t id = 0;
    if (!PyVlq::decode(p, n, pos, true, id)) return fail("empty or truncated message id");
    const MsgDef* def = (id >= INT_MIN && id <= INT_MAX) ? d.by_id(static_cast<int>(id)) : nullptr;
    if (!def) return fail("unknown message id " + std::to_string(id));

    DecodedMsg m;
    m.def = def;
    std::vector<std::string> texts;   // Output messages only
    for (const MsgParam& mp : def->params) {
        CmdValue v;
        if (is_dynamic(mp.type)) {   // PT_string.parse: a length byte, then the bytes
            if (pos >= n || n - pos - 1 < p[pos]) return fail("truncated " + def->name + " parameter " + mp.name);
            size_t len = p[pos];
            v = CmdValue::Bytes(std::vector<uint8_t>(p + pos + 1, p + pos + 1 + len));
            pos += 1 + len;
        } else {
            int64_t x = 0;
            if (!PyVlq::decode(p, n, pos, is_signed(mp.type), x)) return fail("truncated " + def->name + " parameter " + mp.name);
            std::string key;
            if (!mp.enum_name.empty() && d.enum_key(mp.enum_name, x, key)) v = CmdValue::Str(key);   // Enumeration.parse
            else v = CmdValue::Int(x);
        }
        if (def->kind == MsgDef::Kind::Output) texts.push_back(arg_text(v));
        else m.args.emplace_back(mp.name, std::move(v));
    }
    if (pos != n) return fail("extra data at end of " + def->name + " message");
    if (def->kind == MsgDef::Kind::Output) {
        std::string t;
        if (!output_text(*def, texts, t)) return fail("output format '" + def->format + "' does not take " + std::to_string(texts.size()) + " values");
        m.args.emplace_back("#msg", CmdValue::Str(t));
    }
    out = std::move(m);
    return true;
}

std::string format_text(const DecodedMsg& m) {
    if (!m.def) return std::string();
    if (m.def->kind == MsgDef::Kind::Output) return "#output " + (m.args.empty() ? std::string() : m.args[0].second.s);
    std::string s = m.def->name;
    for (const auto& a : m.args) s += " " + a.first + "=" + arg_text(a.second);
    return s;
}

}  // namespace ph::kc
