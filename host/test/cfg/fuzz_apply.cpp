// SPDX-License-Identifier: GPL-3.0-only
#include "fuzz_apply.h"

#include "replay.h"
#include "result_json.h"
#include "sha256.h"
#include "testkit.h"

#include "ph/cfg/dir_backend.h"
#include "ph/cfg/loader.h"
#include "ph/cfg/save.h"
#include "ph/cfg/vfs.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>

namespace cfgt {

using namespace ph::cfg;
using nlohmann::json;

namespace {

std::string edit_value(const json& e) { return e.contains("hex") ? hex_decode(e["hex"].get<std::string>()) : e["text"].get<std::string>(); }

}  // namespace

std::string apply_edits(std::string t, const json& edits) {
    for (const json& e : edits) {
        const std::string op = e["op"].get<std::string>();
        const size_t n = t.size();
        if (op == "swap") {
            std::vector<std::string> lines;
            size_t p = 0;
            for (;;) {
                size_t nl = t.find('\n', p);
                if (nl == std::string::npos) {
                    lines.push_back(t.substr(p));
                    break;
                }
                lines.push_back(t.substr(p, nl - p));
                p = nl + 1;
            }
            std::swap(lines[e["i"].get<size_t>() % lines.size()], lines[e["j"].get<size_t>() % lines.size()]);
            t.clear();
            for (size_t i = 0; i < lines.size(); ++i) t += (i ? "\n" : "") + lines[i];
            continue;
        }
        const size_t pos = std::min(e["pos"].get<size_t>(), n);
        if (op == "ins") {
            t.insert(pos, edit_value(e));
        } else if (op == "trunc") {
            t.resize(pos);
        } else {
            const size_t len = std::min(e["len"].get<size_t>(), n - pos);
            if (op == "del") {
                t.erase(pos, len);
            } else if (op == "dup") {
                t.insert(std::min(e["at"].get<size_t>(), n), t.substr(pos, len));
            } else if (op == "rep") {
                t.replace(pos, len, edit_value(e));
            }
        }
    }
    return t;
}

std::string canon_json(const json& j) { return j.dump(-1, ' ', true, json::error_handler_t::replace); }

std::string canon_sha(const json& j) { return sha256_hex(canon_json(j)); }

namespace {

std::string slurp(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

FuzzResult bad(const std::string& what) { return FuzzResult{Verdict::Mismatch, what}; }
FuzzResult good() { return FuzzResult{}; }

std::string brief(const json& j, size_t n = 300) {
    std::string s = canon_json(j);
    return s.size() > n ? s.substr(0, n) + "..." : s;
}

// ---------------------------------------------------------------- reader
struct SeedSet {
    std::map<std::string, std::string> files;  // "/v/..." -> bytes
    std::vector<std::string> dirs;
};

const SeedSet& synthetic_seed(const FuzzEnv& env, const std::string& name) {
    static std::map<std::string, SeedSet> cache;
    auto it = cache.find(name);
    if (it != cache.end()) return it->second;
    SeedSet s;
    std::ifstream sf(env.seeds_dir + "/support.json", std::ios::binary);
    const json sup = json::parse(sf);
    for (auto kv = sup.begin(); kv != sup.end(); ++kv) {
        const std::string key = kv.key();
        if (key.back() == '/') s.dirs.push_back(key);
        else s.files[key] = kv.value().is_object() ? hex_decode(kv.value()["hex"].get<std::string>()) : kv.value().get<std::string>();
    }
    s.files["/v/printer.cfg"] = slurp(env.seeds_dir + "/" + name + ".cfg");
    return cache.emplace(name, std::move(s)).first->second;
}

// The chain directory with one file replaced: stat, list and read answer from the inner source except for the target.
class OverrideSource : public FileSource {
 public:
    OverrideSource(FileSource& inner, std::string path, std::string data) : in_(inner), path_(std::move(path)), data_(std::move(data)) {}
    NodeKind stat(std::string_view p) const override { return p == path_ ? NodeKind::File : in_.stat(p); }
    bool list(std::string_view d, std::vector<std::string>& n) const override { return in_.list(d, n); }
    int read(std::string_view p, std::string& out, size_t max) override {
        if (p != path_) return in_.read(p, out, max);
        out.clear();
        if (data_.size() > max) return kFsTooBig;
        out = data_;
        return kFsOk;
    }

 private:
    FileSource& in_;
    std::string path_, data_;
};

json oracle_shape(const json& r) {  // the fields the oracle hashes (ok=true results only)
    json o;
    for (const char* f : {"ok", "error", "files", "sections", "defaults", "autosave", "warnings", "raw_config"}) o[f] = r[f];
    return o;
}

json summary(const json& r) {
    size_t options = 0;
    for (const json& s : r["sections"]) options += s["options"].size();
    return {{"sections", r["sections"].size()}, {"options", options}, {"files", r["files"].size()}};
}

json host_reader(const json& line, const FuzzEnv& env) {
    json r;
    const std::string seeds = line["seed"].get<std::string>();
    const std::string target = line["target"].get<std::string>();
    if (seeds.compare(0, 6, "chain:") == 0) {
        const std::string name = seeds.substr(6);
        const bool root = name == "oracle-root";
        DirBackend disk(root ? env.chains_dir + "/../oracle-root" : env.chains_dir + "/" + name);
        std::string data;
        if (disk.read("/" + target, data, size_t(1) << 24) != kFsOk) return {{"error", {{"klipper", false}, {"text", "chain target " + target + " is not readable"}}}};
        OverrideSource over(disk, "/" + target, apply_edits(data, line["edits"]));
        Vfs vfs;
        vfs.mount("/v", &over);
        r = result_json(load_main_config(vfs, root ? "/v/RatOS.cfg" : "/v/printer.cfg"));
    } else {
        const SeedSet& seed = synthetic_seed(env, seeds);
        MemBackend mem;
        for (const std::string& d : seed.dirs) mem.mkdir(d.substr(2, d.size() - 3));
        for (const auto& kv : seed.files) mem.put(kv.first.substr(2), kv.first == "/v/" + target ? apply_edits(kv.second, line["edits"]) : kv.second);
        Vfs vfs;
        vfs.mount("/v", &mem);
        r = result_json(load_main_config(vfs, "/v/printer.cfg"));
    }
    return r;
}

FuzzResult check_reader(const json& line, const FuzzEnv& env) {
    const json r = host_reader(line, env);
    if (!r.contains("host")) return bad(r["error"]["text"].get<std::string>());
    const json& err = r["error"];
    const bool klipper_err = !err.is_null() && err["klipper"].get<bool>();
    const bool host_issues = !r["host"].empty();
    auto sums = [&] { return "sum klipper " + brief(line["sum"]) + " host " + brief(summary(r)); };
    if (line["ok"].get<bool>()) {
        if (klipper_err) return bad("Klipper loads it, the host reports " + brief(err) + "; " + sums());
        if (host_issues) return FuzzResult{Verdict::HostRefused, brief(r["host"])};
        if (canon_sha(oracle_shape(r)) == line["sha256"].get<std::string>()) return good();
        return bad("hash differs on an ok case; " + sums());
    }
    if (!klipper_err) {
        if (host_issues) return FuzzResult{Verdict::HostRefused, brief(r["host"])};
        return bad("Klipper fails with " + line.value("err", std::string()) + ", the host loads it; " + sums());
    }
    if (r["host_first"].get<bool>())  // a host refusal came first (a limit, a NUL in a path): a Klipper error at that point may be what it replaced
        return FuzzResult{Verdict::HostRefused, brief(r["host"])};
    if (err["class"].get<std::string>() != line["cls"].get<std::string>())
        return bad("error class: Klipper " + line["cls"].get<std::string>() + ", host " + err["class"].get<std::string>() + "; " + sums());
    if (host_issues && !line["inexact"].get<bool>() && !err["inexact"].get<bool>() && err["text"] != json(line["err"]))
        return bad("error text with a later host refusal: Klipper " + brief(line["err"]) + " host " + brief(err["text"]));
    const size_t nfiles = line["sum"]["files"].get<size_t>();
    json prefix = json::array();
    for (size_t i = 0; i < nfiles && i < r["files"].size(); ++i) prefix.push_back(r["files"][i]);
    if (prefix.size() != nfiles || canon_sha(prefix) != line["fsha"].get<std::string>()) return bad("files read before the error differ; " + sums());
    if (line["inexact"].get<bool>() || err["inexact"].get<bool>()) return FuzzResult{Verdict::Inexact, ""};  // a non-ASCII repr on either side
    if (err["text"] != json(line["err"])) return bad("error text: Klipper " + brief(line["err"]) + " host " + brief(err["text"]));
    return good();
}

// ---------------------------------------------------------------- other kinds
FuzzResult hash_check(const json& got, const json& line) {
    if (canon_sha(got) == line["sha256"].get<std::string>()) return good();
    return bad("hash differs; host result " + brief(got, 600));
}

json save_projection(const json& got) {
    const json& r = got["reload"];
    json rl = {{"ok", r["ok"]}, {"sections", r["sections"]}, {"defaults", r["defaults"]}};
    if (!r["ok"].get<bool>()) rl["error"] = {{"class", r["error"]["class"]}, {"text", r["error"]["text"]}};
    json out;
    for (const char* f : {"ok", "error", "set_results", "pending", "files", "restart"}) out[f] = got[f];
    out["reload"] = rl;
    return out;
}

// A real chain: the ops through AutoSave, then plan() against the chain on disk. Result {ok, error, set_results, text}: the new main
// file, or the unchanged one when the plan fails or is a no-op.
json chain_save(const json& line, const FuzzEnv& env) {
    const std::string name = line["chain"].get<std::string>();
    const bool root = name == "oracle-root";
    DirBackend disk(root ? env.chains_dir + "/../oracle-root" : env.chains_dir + "/" + name);
    Vfs vfs;
    vfs.mount("/v", &disk);
    const std::string main = "/v/" + line["main"].get<std::string>();
    Loaded l = load_main_config(vfs, main);
    AutoSave as(*l.autosave);
    json set_results = json::array();
    for (const json& op : line["ops"]) {
        if (op["op"] == "set") {
            set_results.push_back(as.set(op["section"].get<std::string>(), op["option"].get<std::string>(), pyval_from_json(op["value"]).to_str()) == 0 ? 0 : -1);
        } else {
            as.remove_section(op["section"].get<std::string>());
            set_results.push_back(0);
        }
    }
    SavePlan p = as.plan(main, vfs, FixedClock("-20260101_120000"), Limits{});
    json r = {{"ok", p.ok || p.noop}, {"error", nullptr}, {"set_results", set_results}};
    if (!p.ok && !p.noop) r["error"] = p.error.klipper_text.empty() ? p.error.text : p.error.klipper_text;
    std::string text;
    if (p.ok) {
        text = p.new_text;
    } else {
        disk.read("/" + line["main"].get<std::string>(), text, size_t(1) << 24);
    }
    r["text"] = text;
    return r;
}

}  // namespace

json fuzz_host_result(const std::string& kind, const json& line, const FuzzEnv& env) {
    if (kind == "reader") return host_reader(line, env);
    if (kind == "getter") return run_wrapper_case(line);
    if (kind == "glob") return json(run_glob_case(line));
    if (kind == "pins") return run_pins_case(line);
    if (kind == "save") return line.contains("chain") ? chain_save(line, env) : run_save_case(line);
    return nullptr;
}

FuzzResult fuzz_check(const std::string& kind, const json& line, const FuzzEnv& env) {
    if (kind == "reader") return check_reader(line, env);
    if (kind == "getter") {
        json got = run_wrapper_case(line);
        if (got.contains("load_failed")) return bad("the host does not load the configuration");
        return hash_check(got, line);
    }
    if (kind == "glob") return hash_check(json(run_glob_case(line)), line);
    if (kind == "pins") return hash_check(run_pins_case(line), line);
    if (kind == "save") {
        if (line.contains("chain")) return hash_check(chain_save(line, env), line);
        return hash_check(save_projection(run_save_case(line)), line);
    }
    return bad("unknown fuzz kind " + kind);
}

}  // namespace cfgt
