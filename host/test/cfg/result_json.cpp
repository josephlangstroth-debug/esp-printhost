// SPDX-License-Identifier: GPL-3.0-only
#include "result_json.h"

#include "ph/cfg/loader.h"
#include "ph/cfg/pyrules.h"
#include "ph/cfg/vfs.h"
#include "ph/cfg/reader.h"
#include "testkit.h"

namespace cfgt {

using namespace ph::cfg;
using nlohmann::json;

json store_sections_json(const ConfigStore& st) {
    json out = json::array();
    for (const SectionRec& s : st.sections()) {
        json opts = json::array();
        for (const OptionRec& o : s.opts) opts.push_back(json::array({std::string(st.name_of(o)), std::string(st.value_of(o))}));
        out.push_back({{"name", std::string(st.name_of(s))}, {"options", opts}});
    }
    return out;
}

json store_defaults_json(const ConfigStore& st) {
    json out = json::array();
    for (const OptionRec& o : st.defaults().opts) out.push_back(json::array({std::string(st.name_of(o)), std::string(st.value_of(o))}));
    return out;
}

namespace {
std::string text_mode(const std::string& s) {
    std::string r;
    r.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\r') {
            r += '\n';
            if (i + 1 < s.size() && s[i + 1] == '\n') ++i;
        } else {
            r += s[i];
        }
    }
    return r;
}
}  // namespace

json run_parser_case(const json& c) {
    const std::string main = c["main"];
    if (!c["files"].contains(main)) return {{"skip", "no main file"}};
    const json& f = c["files"][main];
    std::string text;
    if (f.is_object()) text = hex_decode(f["hex"]);
    else text = f.get<std::string>();
    if (!utf8_valid(text)) return {{"skip", "invalid UTF-8"}};
    text = text_mode(text);
    ConfigStore st;
    uint16_t file = st.add_file(main);
    ReadStatus rs = append_fileconfig(st, Limits{}, text, main, file, 1);
    json r;
    r["ok"] = rs.code == ReadStatus::Ok;
    if (rs.code == ReadStatus::Ok) {
        r["error"] = nullptr;
    } else {
        r["error"] = {{"class", rs.code == ReadStatus::ParsingError ? "ParsingError" : "MissingSectionHeaderError"},
                      {"text", rs.text},
                      {"inexact", rs.inexact}};
    }
    json host = json::array();
    for (const HostIssue& h : rs.host) host.push_back(h.code);
    r["host"] = host;
    r["sections"] = store_sections_json(st);
    r["defaults"] = store_defaults_json(st);
    return r;
}

json store_raw_config_json(const ConfigStore& st) {
    json out = json::array();
    std::vector<std::string_view> names;
    for (const SectionRec& s : st.sections()) {
        names.clear();
        st.options(st.name_of(s), names);
        json opts = json::array();
        for (std::string_view o : names) {
            auto v = st.get_raw(st.name_of(s), o);
            opts.push_back(json::array({std::string(o), v ? std::string(*v) : std::string()}));
        }
        out.push_back(json::array({std::string(st.name_of(s)), opts}));
    }
    return out;
}

json result_json(const Loaded& l) {
    const ConfigStore& st = *l.config;
    const LoadReport& rep = l.report;
    json r;
    r["ok"] = rep.loaded();
    const Diag* first = rep.klipper_first();
    const Diag* e = first;
    json host = json::array();
    for (const Diag& d : rep.diags) {
        if (d.sev != Sev::Error) continue;
        if (!e) e = &d;
        if (d.klipper_text.empty()) host.push_back(d.code);
    }
    if (!e) {
        r["error"] = nullptr;
    } else {
        const char* cls = "Error";
        if (e->code == "parse.errors") cls = "ParsingError";
        else if (e->code == "parse.no-section-header") cls = "MissingSectionHeaderError";
        r["error"] = {{"class", cls}, {"text", e->text}, {"inexact", e->inexact}, {"klipper", first != nullptr}};
    }
    r["host"] = host;
    json files = json::array();
    for (const std::string& f : st.files()) files.push_back(f);
    r["files"] = files;
    if (rep.loaded()) {
        r["sections"] = store_sections_json(st);
        r["defaults"] = store_defaults_json(st);
        r["raw_config"] = store_raw_config_json(st);
    } else {
        r["sections"] = json::array();
        r["defaults"] = json::array();
        r["raw_config"] = json::array();
    }
    if (rep.loaded() && l.autosave) {
        r["autosave"] = {{"found", l.autosave_found}, {"sections", store_sections_json(*l.autosave)}, {"defaults", store_defaults_json(*l.autosave)}};
        r["warnings"] = l.warnings;
    } else {
        r["autosave"] = {{"found", false}, {"sections", json::array()}, {"defaults", json::array()}};
        r["warnings"] = json::array();
    }
    return r;
}

json run_reader_case(const json& c) {
    MemBackend mem;
    for (auto it = c["files"].begin(); it != c["files"].end(); ++it) {
        const std::string key = it.key();
        if (key.compare(0, 3, "/v/") != 0) continue;
        std::string rel = key.substr(2);  // "/..." below the /v mount
        if (rel.size() > 1 && rel.back() == '/') {
            mem.mkdir(rel.substr(0, rel.size() - 1));
        } else if (it.value().is_object()) {
            mem.put(rel, hex_decode(it.value()["hex"]));
        } else {
            mem.put(rel, it.value().get<std::string>());
        }
    }
    Vfs vfs;
    vfs.mount("/v", &mem);
    Loaded l = load_main_config(vfs, c["main"].get<std::string>());
    return result_json(l);
}

}  // namespace cfgt
