// SPDX-License-Identifier: GPL-3.0-only
// Dictionary: the message tables of msgproto.py built from the dictionary JSON text (contract section 3.2).
#include <ph/kc/dictionary.h>
#include <ph/json_mini.h>
#include <ph/kc/errors.h>   // KcError is header-only: the codec gains no link dependency
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>

namespace ph::kc {
namespace {

bool is_space(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }

// str.split(): runs of whitespace separate, no empty fields
std::vector<std::string> split_ws(const std::string& s) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && is_space(s[i])) i++;
        size_t j = i;
        while (j < s.size() && !is_space(s[j])) j++;
        if (j > i) out.push_back(s.substr(i, j - i));
        i = j;
    }
    return out;
}

// MessageTypes (msgproto.py:112-116)
bool type_of(const std::string& tok, PT& t) {
    if (tok == "%u") t = PT::U32;
    else if (tok == "%i") t = PT::I32;
    else if (tok == "%hu") t = PT::U16;
    else if (tok == "%hi") t = PT::I16;
    else if (tok == "%c") t = PT::Byte;
    else if (tok == "%s") t = PT::Str;
    else if (tok == "%.*s") t = PT::ProgmemBuf;
    else if (tok == "%*s") t = PT::Buf;
    else return false;
    return true;
}

bool ends_with(const std::string& s, const std::string& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// lookup_output_params (msgproto.py:129-146), the quirk of re-scanning from the second '%' of "%%" included
bool output_params(const std::string& fmt, std::vector<MsgParam>& out) {
    std::string args = fmt;
    for (;;) {
        size_t pos = args.find('%');
        if (pos == std::string::npos) break;
        if (pos + 1 >= args.size() || args[pos + 1] != '%') {
            bool found = false;
            for (size_t i = 0; i < 4; i++) {
                PT t;
                if (type_of(args.substr(pos, 1 + i), t)) { out.push_back({std::string(), t, std::string()}); found = true; break; }
            }
            if (!found) return false;
        }
        args = args.substr(pos + 1);
    }
    return true;
}

// A JSON number as the text of a constant: an integral value as its decimal integer text (Python str(int)), any other as %.17g
std::string number_text(double v) {
    char buf[40];
    if (std::floor(v) == v && std::fabs(v) < 9.0e18) std::snprintf(buf, sizeof buf, "%lld", static_cast<long long>(v));
    else std::snprintf(buf, sizeof buf, "%.17g", v);
    return buf;
}

}  // namespace

bool Dictionary::add_message(const std::string& format, int id, MsgDef::Kind kind, std::string* err) {
    std::vector<std::string> parts = split_ws(format);
    if (parts.empty()) { if (err) *err = "empty message format"; return false; }
    MsgDef m;
    m.id = id;
    m.name = parts[0];
    m.format = format;
    m.kind = kind;
    PyVlq::encode(m.id_bytes, id);
    if (kind == MsgDef::Kind::Output) {
        if (!output_params(format, m.params)) { if (err) *err = "Invalid output format for '" + format + "'"; return false; }
    } else {
        for (size_t i = 1; i < parts.size(); i++) {   // lookup_params (msgproto.py:125-140)
            size_t eq = parts[i].find('=');
            if (eq == std::string::npos || parts[i].find('=', eq + 1) != std::string::npos) {
                if (err) *err = "bad parameter '" + parts[i] + "' in '" + format + "'";
                return false;
            }
            MsgParam p;
            p.name = parts[i].substr(0, eq);
            if (!type_of(parts[i].substr(eq + 1), p.type)) {
                if (err) *err = "unknown parameter type '" + parts[i].substr(eq + 1) + "' in '" + format + "'";
                return false;
            }
            for (const auto& e : enums_)
                if (p.name == e.first || ends_with(p.name, "_" + e.first)) { p.enum_name = e.first; break; }
            m.params.push_back(std::move(p));
        }
    }
    defs_.push_back(std::move(m));
    const MsgDef* d = &defs_.back();
    by_id_[id] = d;
    by_format_[format] = d;
    if (kind != MsgDef::Kind::Output) by_name_[d->name] = d;
    return true;
}

bool Dictionary::load_json(std::string_view json, std::string* err) {
    defs_.clear(); by_id_.clear(); by_name_.clear(); by_format_.clear(); enums_.clear(); config_.clear(); constants_.clear();
    version_.clear(); typed_.clear(); build_versions_.clear(); bad_real_.clear(); command_count_ = response_count_ = 0;
    auto fail = [&](const std::string& why) {
        if (err) *err = why;
        defs_.clear(); by_id_.clear(); by_name_.clear(); by_format_.clear(); enums_.clear(); config_.clear(); constants_.clear();
        version_.clear(); typed_.clear(); build_versions_.clear(); bad_real_.clear(); command_count_ = response_count_ = 0;
        return false;
    };

    JVal root;
    std::string jerr;
    if (!json_parse(std::string(json), root, &jerr)) return fail("dictionary JSON: " + jerr);
    if (root.type != JVal::Obj) return fail("dictionary JSON: not an object");
    const JVal* commands = root.get("commands");
    const JVal* responses = root.get("responses");
    if (!commands || commands->type != JVal::Obj) return fail("dictionary has no 'commands' object");
    if (!responses || responses->type != JVal::Obj) return fail("dictionary has no 'responses' object");
    const JVal* output = root.get("output");
    if (output && output->type != JVal::Obj) return fail("dictionary 'output' is not an object");

    // fill_enumerations (msgproto.py:356-376); the enumerations come first because parameter binding needs them
    if (const JVal* en = root.get("enumerations")) {
        if (en->type != JVal::Obj) return fail("dictionary 'enumerations' is not an object");
        for (const auto& e : en->obj) {
            if (e.second.type != JVal::Obj) return fail("enumeration '" + e.first + "' is not an object");
            Enum& dst = enums_[e.first];
            auto put = [&](const std::string& key, int64_t v) {
                dst.by_key[key] = v;
                dst.by_value[v] = key;
            };
            for (const auto& kv : e.second.obj) {
                if (kv.second.type == JVal::Num) { put(kv.first, kv.second.as_int()); continue; }
                if (kv.second.type != JVal::Arr || kv.second.arr.size() != 2 || kv.second.arr[0].type != JVal::Num || kv.second.arr[1].type != JVal::Num)
                    return fail("enumeration '" + e.first + "' key '" + kv.first + "' is neither a number nor [start, count]");
                std::string root_name = kv.first;
                while (!root_name.empty() && std::isdigit(static_cast<unsigned char>(root_name.back()))) root_name.pop_back();
                int64_t start_enum = 0;
                if (root_name.size() != kv.first.size()) start_enum = std::strtoll(kv.first.c_str() + root_name.size(), nullptr, 10);
                int64_t start_value = kv.second.arr[0].as_int(), count = kv.second.arr[1].as_int();
                for (int64_t i = 0; i < count; i++) put(root_name + std::to_string(start_enum + i), start_value + i);
            }
        }
    }

    std::string merr;
    // the two DefaultMessages first, as MessageParser.__init__ does (msgproto.py:9-12, 285); both are responses until the file says otherwise
    if (!add_message("identify_response offset=%u data=%.*s", 0, MsgDef::Kind::Response, &merr)) return fail(merr);
    if (!add_message("identify offset=%u count=%c", 1, MsgDef::Kind::Response, &merr)) return fail(merr);

    // process_identify (msgproto.py:395-412): all_messages = commands, updated by responses, updated by output; a message is a command when
    // its id is one of the commands' ids, an output when it is one of the output ids, else a response
    std::set<int> command_ids, output_ids;
    std::map<std::string, int> all;
    for (const auto* grp : {commands, responses, output}) {
        if (!grp) continue;
        for (const auto& kv : grp->obj) {
            if (kv.second.type != JVal::Num) return fail("message '" + kv.first + "' has no numeric id");
            all[kv.first] = static_cast<int>(kv.second.as_int());
            if (grp == commands) command_ids.insert(static_cast<int>(kv.second.as_int()));
            if (grp == output) output_ids.insert(static_cast<int>(kv.second.as_int()));
        }
    }
    for (const auto& kv : all) {
        MsgDef::Kind k = MsgDef::Kind::Response;
        if (command_ids.count(kv.second)) k = MsgDef::Kind::Command;
        else if (output_ids.count(kv.second)) k = MsgDef::Kind::Output;
        if (!add_message(kv.first, kv.second, k, &merr)) return fail(merr);
    }
    command_count_ = commands->obj.size();
    response_count_ = responses->obj.size();

    if (const JVal* cfg = root.get("config")) {
        if (cfg->type != JVal::Obj) return fail("dictionary 'config' is not an object");
        for (const auto& kv : cfg->obj) {
            if (kv.second.type == JVal::Num) {
                config_[kv.first] = kv.second.num;
                constants_.emplace_back(kv.first, number_text(kv.second.num));
                // msgproto.get_constants(): a JSON integer is an Int; json_mini keeps every number as a real, so an integral value is
                // taken as an Int (a written 4095.0 would read as one: none occurs) and any other is remembered for typed_constants
                const double n = kv.second.num;
                if (std::floor(n) == n && std::fabs(n) < 9.0e18) typed_.push_back({kv.first, true, static_cast<int64_t>(n), std::string()});
                else if (bad_real_.empty()) bad_real_ = kv.first;
                continue;
            }
            if (kv.second.type == JVal::Str) {   // the text as it is
                constants_.emplace_back(kv.first, kv.second.str);
                typed_.push_back({kv.first, false, 0, kv.second.str});
            }
            if (kv.second.type == JVal::Str && !kv.second.str.empty()) {   // Python converts a numeric string constant here
                char* end = nullptr;
                double v = std::strtod(kv.second.str.c_str(), &end);
                if (end && *end == '\0' && !is_space(kv.second.str[0])) config_[kv.first] = v;
            }
        }
    }
    if (const JVal* v = root.get("version")) if (v->type == JVal::Str) version_ = v->str;
    if (const JVal* b = root.get("build_versions")) if (b->type == JVal::Str) build_versions_ = b->str;   // msgproto.py:409 get('build_versions', '')
    return true;
}

const MsgDef* Dictionary::by_id(int id) const {
    auto it = by_id_.find(id);
    return it == by_id_.end() ? nullptr : it->second;
}
const MsgDef* Dictionary::by_name(std::string_view name) const {
    auto it = by_name_.find(std::string(name));
    return it == by_name_.end() ? nullptr : it->second;
}
const MsgDef* Dictionary::by_format(std::string_view format) const {
    auto it = by_format_.find(std::string(format));
    return it == by_format_.end() ? nullptr : it->second;
}

bool Dictionary::enum_value(std::string_view enum_name, std::string_view key, int64_t& out) const {
    auto e = enums_.find(enum_name);
    if (e == enums_.end()) return false;
    auto k = e->second.by_key.find(key);
    if (k == e->second.by_key.end()) return false;
    out = k->second;
    return true;
}

bool Dictionary::enum_key(std::string_view enum_name, int64_t value, std::string& out) const {
    auto e = enums_.find(enum_name);
    if (e == enums_.end()) return false;
    auto k = e->second.by_value.find(value);
    out = k == e->second.by_value.end() ? "?" + std::to_string(value) : k->second;
    return true;
}

bool Dictionary::config_num(std::string_view name, double& out) const {
    auto it = config_.find(name);
    if (it == config_.end()) return false;
    out = it->second;
    return true;
}

// Amendment of plan 2 (contract 4.12, C8)
bool Dictionary::config_str(std::string_view name, std::string& out) const {
    for (const auto& kv : constants_)
        if (kv.first == name) { out = kv.second; return true; }
    return false;
}

const std::vector<std::pair<std::string, std::string>>& Dictionary::constants() const { return constants_; }

bool Dictionary::enum_exists(std::string_view enum_name) const { return enums_.find(enum_name) != enums_.end(); }

bool Dictionary::enum_key_exact(std::string_view enum_name, int64_t value, std::string& out) const {
    auto e = enums_.find(enum_name);
    if (e == enums_.end()) return false;
    auto k = e->second.by_value.find(value);
    if (k == e->second.by_value.end()) return false;
    out = k->second;
    return true;
}

const std::map<std::string, int64_t, std::less<>>* Dictionary::enumeration(std::string_view enum_name) const {
    auto e = enums_.find(enum_name);
    return e == enums_.end() ? nullptr : &e->second.by_key;
}

// ---- plan 3 (contract 4.13; mcu) ----

// msgproto.get_constants() (msgproto.py:423-424): the `config` entries typed, in the order of constants(); a real number is a KcError here, while
// load_json and constants() accept it as before
const std::vector<DictConstant>& Dictionary::typed_constants() const {
    if (!bad_real_.empty()) throw KcError("Dictionary.typed_constants: constant " + bad_real_ + " is a real number");
    return typed_;
}

// msgproto.get_version_info()[1]: the build_versions text read at msgproto.py:409
const std::string& Dictionary::build_versions() const { return build_versions_; }

}  // namespace ph::kc
