// SPDX-License-Identifier: GPL-3.0-only
#include "replay.h"

#include "result_json.h"
#include "testkit.h"

#include "ph/cfg/autosave.h"
#include "ph/cfg/glob.h"
#include "ph/cfg/loader.h"
#include "ph/cfg/modules.h"
#include "ph/cfg/pins.h"
#include "ph/cfg/savevars.h"
#include "ph/cfg/validate.h"
#include "ph/cfg/vfs.h"
#include "ph/cfg/wrapper.h"
#include "ph/gcode_rt/py_literal.h"

#include <kjinja/kjinja_rt.h>

#include <set>
#include <string>
#include <vector>

namespace cfgt {

using namespace ph::cfg;
using nlohmann::json;

namespace {

// The oracle's main file: cfg, then (block not empty) the header and every block line behind '#*# ' (oracle_wrapper.file_text).
std::string file_text(const std::string& cfg, const std::string& block) {
    if (block.empty()) return cfg;
    std::string out = cfg + std::string(kAutosaveHeader);
    size_t pos = 0;
    while (pos < block.size()) {
        size_t nl = block.find('\n', pos);
        std::string line = block.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        out += line.empty() ? "#*#" : "#*# " + line;
        out += '\n';
        if (nl == std::string::npos) break;
        pos = nl + 1;
    }
    return out;
}

struct WFx {
    MemBackend mem;
    Vfs vfs;
    Loaded l;
    AccessTracker tr;
    DeprecationLog dep;
    explicit WFx(const std::string& text) {
        vfs.mount("/v", &mem);
        mem.put("/printer.cfg", text);
        l = load_main_config(vfs, "/v/printer.cfg");
    }
    ConfigWrapper w(const std::string& section = "a") { return ConfigWrapper(*l.config, tr, section, &dep); }
};

template <class F>
std::string err(F f) {
    try {
        f();
    } catch (const ConfigError& e) {
        return e.what();
    }
    return "<no throw>";
}

json warning_json(const DeprecationLog::Warning& w) {
    json j = {{"type", w.type}, {"message", w.message}};
    if (w.type != "runtime_warning") {
        if (w.value) j["value"] = *w.value;
        j["section"] = w.section;
        j["option"] = w.option;
    }
    return j;
}

std::optional<PyNum> opt_num(const json& c, const char* key) {
    if (!c.contains(key) || c[key].is_null()) return std::nullopt;
    return pynum_from_json(c[key]);
}

json run_call(WFx& fx, const json& c) {
    ConfigWrapper w = fx.w(c["section"].get<std::string>());
    const std::string op = c["op"];
    const std::string opt = c.value("option", "");
    Dflt d;
    if (c.contains("default") && !c["default"].contains("required")) d = pyval_from_json(c["default"]);
    const bool note = c.value("note", true);
    try {
        PyVal v = PyVal::none();
        if (op == "get") {
            v = w.get(opt, d, note);
        } else if (op == "getint") {
            v = w.getint(opt, d, opt_num(c, "minval"), opt_num(c, "maxval"), note);
        } else if (op == "getfloat") {
            v = w.getfloat(opt, d, opt_num(c, "minval"), opt_num(c, "maxval"), opt_num(c, "above"), opt_num(c, "below"), note);
        } else if (op == "getboolean") {
            v = w.getboolean(opt, d, note);
        } else if (op == "getchoice") {
            std::vector<std::pair<PyVal, PyVal>> ch;
            for (const json& kv : c["choices"]) ch.push_back({pyval_from_json(kv[0]), pyval_from_json(kv[1])});
            v = w.getchoice(opt, ch, d, note);
        } else if (op == "getlists") {
            std::vector<std::string> seps = c["seps"].get<std::vector<std::string>>();
            std::optional<int> count;
            if (c.contains("count") && !c["count"].is_null()) count = c["count"].get<int>();
            const std::string e = c.value("elem", "str");
            v = w.getlists(opt, d, seps, count, e == "int" ? ElemKind::Int : e == "float" ? ElemKind::Float : ElemKind::Str, note);
        } else if (op == "has_section") {
            v = PyVal::boolean(w.has_section(opt));
        } else if (op == "prefix_options") {
            std::vector<PyVal> t;
            for (const std::string& o : w.get_prefix_options(opt)) t.push_back(PyVal::str(o));
            v = PyVal::tuple(std::move(t));
        } else if (op == "prefix_sections") {
            std::vector<PyVal> t;
            for (const ConfigWrapper& s : w.get_prefix_sections(opt)) t.push_back(PyVal::str(s.get_name()));
            v = PyVal::tuple(std::move(t));
        } else if (op == "deprecate") {
            std::optional<std::string> val;
            if (c.contains("value") && !c["value"].is_null()) val = c["value"].get<std::string>();
            w.deprecate(opt, val);
        } else if (op == "runtime_warning") {
            fx.dep.runtime_warning(c["message"].get<std::string>());
        } else {
            CHECK(false);
        }
        return {{"ok", true}, {"value", pyval_to_json(v)}};
    } catch (const ConfigError& e) {
        return {{"ok", false}, {"error", e.what()}};
    }
}

json run_wrapper_case_impl(const json& c) {
    WFx fx(file_text(c["cfg"].get<std::string>(), c.value("autosave", "")));
    if (!fx.l.report.loaded()) return {{"load_failed", true}};
    json results = json::array();
    for (const json& call : c["calls"]) results.push_back(run_call(fx, call));
    json tracker = json::array();
    for (const auto& it : fx.tr.items()) tracker.push_back(json::array({it.first.first, it.first.second, pyval_to_json(it.second)}));
    json warnings = json::array();
    for (const auto& w : fx.dep.status_warnings()) warnings.push_back(warning_json(w));
    std::set<std::string> objects;
    for (const json& o : c["objects"]) objects.insert(o.get<std::string>());
    LoadReport rep;
    std::vector<SettingEntry> settings;
    check_unused(*fx.l.config, fx.tr, *fx.l.autosave, objects, rep, settings);
    json st = json::array();
    for (const SettingEntry& e : settings) st.push_back(json::array({e.section, e.option, pyval_to_json(e.value)}));
    const Diag* first = rep.klipper_first();
    json check = {{"ok", rep.loaded()}, {"error", first ? json(first->text) : json(nullptr)}, {"settings", st}};
    return {{"results", results}, {"tracker", tracker}, {"warnings", warnings}, {"check", check}};
}


json params_json(const PinParams& p, bool with_share) {
    json j = {{"chip_name", p.chip_name}, {"pin", p.pin}, {"invert", p.invert}, {"pullup", p.pullup}};
    if (with_share) j["share_type"] = p.share_type ? json(*p.share_type) : json(nullptr);
    return j;
}

json state_json(PinSpace& ps) {
    json st = json::object();
    for (const std::string& n : ps.chip_names()) {
        json a = json::object(), r = json::object();
        for (const auto& kv : ps.get_pin_resolver(n).aliases()) a[kv.first] = kv.second;
        for (const auto& kv : ps.get_pin_resolver(n).reserved()) r[kv.first] = kv.second;
        st[n] = {{"aliases", a}, {"reserved", r}};
    }
    return st;
}

json run_op(PinSpace& ps, const json& o) {
    const std::string op = o["op"];
    try {
        json v = nullptr;
        if (op == "register_chip") {
            ps.register_chip(o["name"].get<std::string>(), ChipKind::Virtual);
        } else if (op == "alias") {
            ps.get_pin_resolver(o["chip"].get<std::string>()).alias_pin(o["alias"].get<std::string>(), o["pin"].get<std::string>());
        } else if (op == "reserve") {
            ps.get_pin_resolver(o["chip"].get<std::string>()).reserve_pin(o["pin"].get<std::string>(), o["name"].get<std::string>());
        } else if (op == "parse") {
            v = params_json(ps.parse_pin(o["desc"].get<std::string>(), o.value("invert", false), o.value("pullup", false)), false);
        } else if (op == "lookup") {
            std::optional<std::string> share;
            if (o.contains("share") && !o["share"].is_null()) share = o["share"].get<std::string>();
            v = params_json(ps.lookup_pin(o["desc"].get<std::string>(), o.value("invert", false), o.value("pullup", false), share), true);
        } else if (op == "setup") {
            v = params_json(ps.setup_pin(o["type"].get<std::string>(), o["desc"].get<std::string>()), true);
        } else if (op == "allow_multi") {
            ps.allow_multi_use_pin(o["desc"].get<std::string>());
        } else if (op == "reset") {
            PinParams p;
            p.chip_name = o["chip"].get<std::string>();
            p.pin = o["pin"].get<std::string>();
            ps.reset_pin_sharing(p);
        } else if (op == "claim") {
            v = ps.get_pin_resolver(o["chip"].get<std::string>()).claim(o["name"].get<std::string>());
        } else if (op == "update_command") {
            v = ps.get_pin_resolver(o["chip"].get<std::string>()).update_command(o["cmd"].get<std::string>());
        } else {
            CHECK(false);
        }
        return {{"ok", true}, {"value", v}};
    } catch (const PinError& e) {
        return {{"ok", false}, {"error", e.what()}};
    }
}


json run_pins_case_impl(const json& c) {
    PinSpace ps;
    for (const json& n : c["chips"]) ps.register_chip(n.get<std::string>(), ChipKind::Virtual);
    json results = json::array();
    for (const json& o : c["ops"]) results.push_back(run_op(ps, o));
    return {{"results", results}, {"state", state_json(ps)}};
}

std::string text_of(const json& t) { return t.is_object() ? hex_decode(t["hex"].get<std::string>()) : t.get<std::string>(); }

json vars_json(const std::vector<VarEntry>& v) {
    json a = json::array();
    for (const VarEntry& e : v) a.push_back(json::array({e.name, kj_repr(e.value)}));
    return a;
}

VarEntry entry(const std::string& name, const std::string& literal) {
    ph::gc::LiteralResult r = ph::gc::py_literal_eval(literal);
    CHECK(r.ok);
    return VarEntry{name, r.value};
}

std::vector<VarEntry> entries(const json& current) {
    std::vector<VarEntry> v;
    for (const json& c : current) v.push_back(entry(c[0].get<std::string>(), c[1].get<std::string>()));
    return v;
}

std::string code_name(SaveVarCode c) {
    switch (c) {
        case SaveVarCode::Ok: return "ok";
        case SaveVarCode::LiteralRejected: return "literal";
        case SaveVarCode::SetValueError: return "set_value";
        case SaveVarCode::ReloadFailed: return "reload";
        case SaveVarCode::HostRefusedName: return "host_refused";
    }
    return "?";
}


}  // namespace

json run_wrapper_case(const json& c) { return run_wrapper_case_impl(c); }

json run_pins_case(const json& c) { return run_pins_case_impl(c); }

json pins_state_json(PinSpace& ps) { return state_json(ps); }

std::vector<std::string> run_glob_case(const json& c) {
    MemBackend mem;
    for (auto it = c["files"].begin(); it != c["files"].end(); ++it) {
        const std::string key = it.key();
        if (key.back() == '/') mem.mkdir(key.substr(2, key.size() - 3));
        else mem.put(key.substr(2), "");
    }
    if (c.contains("dirs"))
        for (const json& d : c["dirs"]) mem.mkdir(d.get<std::string>().substr(2));
    Vfs vfs;
    vfs.mount("/v", &mem);
    return glob_match(vfs, c["pattern"].get<std::string>());
}

std::string vars_case_diff(const json& c) {
    const json& exp = c["expect"];
    auto msg = [&](const char* what, const json& e, const json& g) { return std::string(what) + ": expected " + e.dump() + " got " + g.dump(); };
    if (c["op"] == "read") {
        VarsRead r = variables_read(text_of(c["text"]));
        if (r.host_refused) return "host_refused";
        if (r.ok != exp["ok"].get<bool>()) return msg("ok", exp["ok"], r.ok);
        if (r.ok) {
            json got = vars_json(r.vars);
            if (got != exp["vars"]) return msg("vars", exp["vars"], got);
        }
        return "";
    }
    SaveVarResult r = variables_save(entries(c["current"]), c["name"].get<std::string>(), c["value"].get<std::string>());
    const std::string code = code_name(r.code);
    if (code != exp["code"].get<std::string>()) return msg("code", exp["code"], code);
    if ((code == "ok" || code == "reload") && r.file_text != exp["file_text"].get<std::string>()) return msg("file_text", exp["file_text"], r.file_text);
    if (code == "ok") {
        json got = vars_json(r.vars);
        if (got != exp["vars"]) return msg("vars", exp["vars"], got);
    }
    return "";
}

}  // namespace cfgt
