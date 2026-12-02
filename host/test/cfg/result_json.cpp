// SPDX-License-Identifier: GPL-3.0-only
#include "result_json.h"

#include "ph/cfg/loader.h"
#include "ph/cfg/pack.h"
#include "ph/cfg/modules.h"
#include "ph/cfg/wrapper.h"
#include "ph/cfg/pyrules.h"
#include "ph/cfg/vfs.h"
#include "ph/gcode_rt/py_num.h"
#include "ph/cfg/reader.h"
#include "testkit.h"
#include "pack_writer.h"

#include <algorithm>
#include <memory>
#include <set>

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
    bool host_first = false, seen_error = false;
    for (const Diag& d : rep.diags) {
        if (d.sev != Sev::Error) continue;
        if (!e) e = &d;
        if (!seen_error) host_first = d.klipper_text.empty();
        seen_error = true;
        if (d.klipper_text.empty()) host.push_back(d.code);
    }
    r["host_first"] = host_first;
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

namespace {
// A pack plus a memory tree of the empty directories (the pack format has no directory entries): the pack answers first.
class PackOverlay : public FileSource {
 public:
    PackOverlay(PackBackend& pack, MemBackend& dirs) : pack_(pack), dirs_(dirs) {}
    NodeKind stat(std::string_view p) const override {
        const NodeKind k = pack_.stat(p);
        return k != NodeKind::None ? k : dirs_.stat(p);
    }
    bool list(std::string_view p, std::vector<std::string>& names) const override {
        std::vector<std::string> a, b;
        const bool la = pack_.list(p, a), lb = dirs_.list(p, b);
        names = a;
        for (const std::string& n : b)
            if (std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
        return la || lb;
    }
    int read(std::string_view p, std::string& out, size_t max) override {
        const int r = pack_.read(p, out, max);
        return r == kFsNotFound ? dirs_.read(p, out, max) : r;
    }

 private:
    PackBackend& pack_;
    MemBackend& dirs_;
};
}  // namespace

json run_reader_case(const json& c, bool via_pack) {
    MemBackend mem;
    std::vector<std::pair<std::string, std::string>> packed;
    for (auto it = c["files"].begin(); it != c["files"].end(); ++it) {
        const std::string key = it.key();
        if (key.compare(0, 3, "/v/") != 0) continue;
        std::string rel = key.substr(2);  // "/..." below the /v mount
        if (rel.size() > 1 && rel.back() == '/') {
            mem.mkdir(rel.substr(0, rel.size() - 1));
        } else {
            std::string data = it.value().is_object() ? hex_decode(it.value()["hex"]) : it.value().get<std::string>();
            if (via_pack) packed.emplace_back(rel.substr(1), data);
            else mem.put(rel, std::move(data));
        }
    }
    Vfs vfs;
    std::string image;
    PackBackend pack;
    std::unique_ptr<PackOverlay> overlay;
    if (via_pack) {
        const uint8_t id[20] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20};
        image = pack_build(packed, 1, id, id, false);
        CHECK(PackBackend::open(mem_reader(image), static_cast<uint32_t>(image.size()), pack) == kPackOk);
        overlay.reset(new PackOverlay(pack, mem));  // `mem` holds only the directory keys here
        vfs.mount("/v", overlay.get());
    } else {
        vfs.mount("/v", &mem);
    }
    Loaded l = load_main_config(vfs, c["main"].get<std::string>());
    return result_json(l);
}

json pending_json(const PendingStatus& p) {
    json items = json::array();
    for (const auto& it : p.items) {
        json v = nullptr;
        if (it.second) {
            v = json::array();
            for (const auto& kv : *it.second) v.push_back(json::array({kv.first, kv.second}));
        }
        items.push_back(json::array({it.first, v}));
    }
    return {{"pending", p.pending}, {"items", items}};
}

namespace {
void walk_files(const FileSource& fs, const std::string& dir, json& out, MemBackend& mem) {
    std::vector<std::string> names;
    if (!fs.list(dir, names)) return;
    std::sort(names.begin(), names.end());
    for (const std::string& n : names) {
        const std::string p = (dir == "/" ? "" : dir) + "/" + n;
        const NodeKind k = fs.stat(p);
        if (k == NodeKind::Dir) walk_files(fs, p, out, mem);
        else if (k == NodeKind::File) {
            std::string data;
            mem.read(p.substr(2), data, size_t(1) << 28);  // p starts with "/v"
            out[p] = data;
        }
    }
}
}  // namespace

json run_save_case(const json& c) {
    MemBackend mem;
    for (auto it = c["files"].begin(); it != c["files"].end(); ++it) {
        const std::string key = it.key();
        if (key.compare(0, 3, "/v/") != 0) continue;
        std::string rel = key.substr(2);
        if (rel.size() > 1 && rel.back() == '/') mem.mkdir(rel.substr(0, rel.size() - 1));
        else mem.put(rel, it.value().is_object() ? hex_decode(it.value()["hex"]) : it.value().get<std::string>());
    }
    Vfs vfs;
    vfs.mount("/v", &mem, &mem);
    const std::string main = c.value("main", std::string("/v/printer.cfg"));
    Loaded l = load_main_config(vfs, main);
    json r;
    json set_results = json::array();
    AutoSave as(*l.autosave);
    for (const json& op : c["ops"]) {
        if (op["op"] == "set") {
            PyVal v = pyval_from_json(op["value"]);
            set_results.push_back(as.set(op["section"].get<std::string>(), op["option"].get<std::string>(), v.to_str()) == 0 ? 0 : -1);
        } else {
            as.remove_section(op["section"].get<std::string>());
            set_results.push_back(0);
        }
    }
    if (c.contains("after_load")) {
        for (auto it = c["after_load"].begin(); it != c["after_load"].end(); ++it) {
            const std::string rel = it.key().substr(2);
            if (it.value().is_null()) mem.remove(rel);
            else mem.put(rel, it.value().get<std::string>());
        }
    }
    SavePlan p = as.plan(main, vfs, FixedClock("-20260101_120000"), Limits{});
    bool ok = p.ok || p.noop;
    json error = nullptr;
    bool restart = false;
    if (!p.ok && !p.noop) {
        error = p.error.klipper_text.empty() ? p.error.text : p.error.klipper_text;
    } else if (p.ok) {
        if (as.apply(p, vfs) != 0) {
            ok = false;
            error = "Unable to write config file during SAVE_CONFIG";
        } else {
            restart = true;
        }
    }
    json files = json::object();
    walk_files(vfs, "/v", files, mem);
    r["ok"] = ok;
    r["error"] = error;
    r["set_results"] = set_results;
    r["pending"] = pending_json(as.pending());
    r["files"] = files;
    r["restart"] = restart;
    r["reload"] = result_json(load_main_config(vfs, main));
    return r;
}

json pyval_to_json(const PyVal& v) {
    switch (v.kind) {
        case PyVal::Kind::None: return {{"none", true}};
        case PyVal::Kind::Bool: return {{"bool", v.b}};
        case PyVal::Kind::Int: return {{"int", v.repr()}};
        case PyVal::Kind::Float: return {{"float", v.repr()}};
        case PyVal::Kind::Str: return {{"str", v.s}};
        case PyVal::Kind::Tuple: {
            json a = json::array();
            for (const PyVal& x : v.t) a.push_back(pyval_to_json(x));
            return {{"tuple", a}};
        }
    }
    return nullptr;
}

PyVal pyval_from_json(const json& j) {
    if (j.contains("none")) return PyVal::none();
    if (j.contains("bool")) return PyVal::boolean(j["bool"].get<bool>());
    if (j.contains("int")) {
        int64_t i = 0;
        CHECK(ph::gc::py_int(j["int"].get<std::string>(), i));
        return PyVal::integer(i);
    }
    if (j.contains("float")) {
        double f = 0;
        CHECK(ph::gc::py_float(j["float"].get<std::string>(), f));
        return PyVal::real(f);
    }
    if (j.contains("str")) return PyVal::str(j["str"].get<std::string>());
    std::vector<PyVal> t;
    for (const json& x : j["tuple"]) t.push_back(pyval_from_json(x));
    return PyVal::tuple(std::move(t));
}

PyNum pynum_from_json(const json& j) {
    PyVal v = pyval_from_json(j);
    return v.kind == PyVal::Kind::Float ? PyNum::real(v.f) : PyNum::integer(v.i);
}

json pins_chain_json(const Loaded& loaded) {
    PinSpace ps;
    AccessTracker tr;
    LoadReport rep;
    std::set<std::string> objects;
    load_pin_objects(*loaded.config, tr, ps, rep, objects);
    json state = json::object();
    for (const std::string& n : ps.chip_names()) {
        json a = json::object(), r = json::object();
        for (const auto& kv : ps.get_pin_resolver(n).aliases()) a[kv.first] = kv.second;
        for (const auto& kv : ps.get_pin_resolver(n).reserved()) r[kv.first] = kv.second;
        state[n] = {{"aliases", a}, {"reserved", r}};
    }
    json tracker = json::array();
    for (const auto& it : tr.items()) tracker.push_back(json::array({it.first.first, it.first.second, pyval_to_json(it.second)}));
    const Diag* first = rep.klipper_first();
    return {{"chips", ps.chip_names()}, {"objects", json(objects)}, {"state", state}, {"error", first ? json(first->klipper_text) : json(nullptr)},
            {"tracker", tracker}};
}

json tracker_json(const AccessTracker& tr) {
    json t = json::array();
    for (const auto& it : tr.items()) t.push_back(json::array({it.first.first, it.first.second, pyval_to_json(it.second)}));
    return t;
}

json specs_json(const std::vector<ph::gc::MacroSpec>& macros, const std::vector<ph::gc::DelayedSpec>& delayed) {
    json ms = json::array(), ds = json::array();
    for (const ph::gc::MacroSpec& m : macros) {
        json vars = json::array();
        for (const auto& v : m.variables) vars.push_back(json::array({v.first, v.second}));
        ms.push_back({{"section", m.section},
                      {"gcode", m.gcode},
                      {"variables", vars},
                      {"rename_existing", m.rename_existing ? json(*m.rename_existing) : json(nullptr)},
                      {"description", m.description}});
    }
    for (const ph::gc::DelayedSpec& d : delayed)
        ds.push_back({{"section", d.section}, {"gcode", d.gcode}, {"initial_duration", json(static_cast<double>(d.initial_duration))}});
    return {{"macros", ms}, {"delayed", ds}};
}

json snapshot_json(const ConfigSnapshot& snap) {
    json cfg = json::object();
    const ConfigStore& st = *snap.store;
    std::vector<std::string_view> names;
    for (const SectionRec& s : st.sections()) {
        names.clear();
        st.options(st.name_of(s), names);
        json opts = json::object();
        for (std::string_view o : names) {
            auto v = st.get_raw(st.name_of(s), o);
            opts[std::string(o)] = v ? std::string(*v) : std::string();
        }
        cfg[std::string(st.name_of(s))] = opts;
    }
    json settings = json::array();
    for (const SettingEntry& e : snap.settings) settings.push_back(json::array({e.section, e.option, pyval_to_json(e.value)}));
    json warnings = json::array();
    for (const DeprecationLog::Warning& w : snap.warnings)
        warnings.push_back({{"type", w.type}, {"message", w.message}, {"section", w.section}, {"option", w.option},
                            {"value", w.value ? json(*w.value) : json(nullptr)}});
    return {{"config", cfg}, {"settings", settings}, {"warnings", warnings}};
}

}  // namespace cfgt
