// SPDX-License-Identifier: GPL-3.0-only
#include "result_json.h"

#include "ph/cfg/pyrules.h"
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

}  // namespace cfgt
