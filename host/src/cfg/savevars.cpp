// SPDX-License-Identifier: GPL-3.0-only
// save_variables.py:23-59 (Klipper pin 2817b348) on the text of the variables file; see savevars.h.
#include "ph/cfg/savevars.h"

#include "ph/cfg/interp.h"
#include "ph/cfg/limits.h"
#include "ph/cfg/pyrules.h"
#include "ph/cfg/reader.h"
#include "ph/cfg/store.h"
#include "ph/gcode_rt/py_literal.h"

#include <kjinja/kjinja_rt.h>

#include <algorithm>
#include <optional>
#include <unordered_map>
#include <utility>

namespace ph::cfg {

namespace {

constexpr const char* kLoadFailed = "Unable to parse existing variable file";

bool has_high_byte(std::string_view s) {
    for (char c : s)
        if (static_cast<unsigned char>(c) >= 0x80) return true;
    return false;
}

// open(filename) in text mode: universal newlines
std::string universal_newlines(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\r') {
            out += '\n';
            if (i + 1 < raw.size() && raw[i + 1] == '\n') ++i;
        } else {
            out += raw[i];
        }
    }
    return out;
}

}  // namespace

VarsRead variables_read(std::string_view file_text) {
    VarsRead r;
    if (!utf8_valid(file_text)) return r;
    std::string text = universal_newlines(file_text);
    ConfigStore store;
    uint16_t file = store.add_file("variables");
    ParserProfile profile;
    profile.inline_prefixes = false;  // ConfigParser(): inline_comment_prefixes=None
    profile.strict = true;
    ParserCore core(store, Limits{}, profile);
    ReadStatus rs = core.read(text, "variables", file, 1);
    if (!rs.host.empty()) r.host_refused = true;
    if (rs.code != ReadStatus::Ok) return r;
    const SectionRec* sec = store.find("Variables");
    if (!sec) {
        r.ok = true;
        return r;
    }
    // items(): d = defaults.copy(); d.update(section); keys in the order of d (a section option overriding a default keeps its place)
    std::vector<std::pair<std::string, std::string>> d;
    std::unordered_map<std::string, size_t> pos;
    auto put = [&](const OptionRec& o) {
        std::string name(store.name_of(o));
        std::string value(store.value_of(o));
        auto it = pos.find(name);
        if (it != pos.end()) {
            d[it->second].second = std::move(value);
        } else {
            pos.emplace(name, d.size());
            d.emplace_back(std::move(name), std::move(value));
        }
    };
    for (const OptionRec& o : store.defaults().opts) put(o);
    for (const OptionRec& o : sec->opts) put(o);
    auto lookup = [&](std::string_view name) -> std::optional<std::string> {
        if (has_high_byte(name)) r.host_refused = true;
        auto it = pos.find(std::string(name));
        if (it == pos.end()) return std::nullopt;
        return d[it->second].second;
    };
    std::vector<std::string> got;
    got.reserve(d.size());
    for (const auto& kv : d) {
        std::string out;
        if (!interp_before_get(kv.second, lookup, out)) return r;
        got.push_back(std::move(out));
    }
    std::vector<VarEntry> vars;
    for (size_t i = 0; i < d.size(); ++i) {
        gc::LiteralResult lit = gc::py_literal_eval(got[i]);
        if (!lit.ok) return r;
        vars.push_back(VarEntry{d[i].first, lit.value});
    }
    r.vars = std::move(vars);
    r.ok = true;
    return r;
}

SaveVarResult variables_save(const std::vector<VarEntry>& current, std::string_view varname, std::string_view value_text) {
    SaveVarResult res;
    gc::LiteralResult lit = gc::py_literal_eval(value_text);
    if (!lit.ok) {
        res.code = SaveVarCode::LiteralRejected;
        res.message = "Unable to parse '" + std::string(value_text) + "' as a literal";
        return res;
    }
    std::vector<VarEntry> newvars = current;  // dict(self.allVariables)
    bool replaced = false;
    for (VarEntry& e : newvars)
        if (e.name == varname) {
            e.value = lit.value;
            replaced = true;
        }
    if (!replaced) newvars.push_back(VarEntry{std::string(varname), lit.value});
    for (const VarEntry& e : newvars)
        if (has_high_byte(e.name)) {
            res.code = SaveVarCode::HostRefusedName;
            res.message = "a variable name with a byte >= 0x80 is not handled (Python's str.lower() is not reproduced)";
            return res;
        }
    std::sort(newvars.begin(), newvars.end(), [](const VarEntry& a, const VarEntry& b) { return a.name < b.name; });
    // varfile.set('Variables', name, repr(val)): optionxform lower-cases, before_set checks the repr; a dict keeps the first position
    std::vector<std::pair<std::string, std::string>> items;
    for (const VarEntry& e : newvars) {
        std::string key = ascii_lower(e.name);
        std::string rep = kj_repr(e.value);
        if (!interp_before_set_ok(rep)) {
            res.code = SaveVarCode::SetValueError;
            res.message = "invalid interpolation syntax in the repr of variable '" + e.name + "'";
            return res;
        }
        bool found = false;
        for (auto& kv : items)
            if (kv.first == key) {
                kv.second = std::move(rep);
                found = true;
                break;
            }
        if (!found) items.emplace_back(std::move(key), std::move(rep));
    }
    // ConfigParser.write: "[Variables]\n", "key = value\n" with every '\n' of the value followed by a tab, then a blank line
    std::string text = "[Variables]\n";
    for (const auto& kv : items) {
        text += kv.first;
        text += " = ";
        for (char c : kv.second) {
            text += c;
            if (c == '\n') text += '\t';
        }
        text += '\n';
    }
    text += '\n';
    res.file_text = text;
    VarsRead back = variables_read(text);
    if (!back.ok) {
        res.code = SaveVarCode::ReloadFailed;
        res.message = kLoadFailed;
        return res;
    }
    res.vars = std::move(back.vars);
    return res;
}

}  // namespace ph::cfg
