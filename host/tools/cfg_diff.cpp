// SPDX-License-Identifier: GPL-3.0-only
// cfg_diff: replays oracle result files against ph_cfg and prints the class counts (PC tool, not in ctest).
//   cfg_diff reader [--pack] <jsonl>...           case files of the reader oracle (host/test/cfg/vectors/reader); --pack serves every case from an RPK1 image
//   cfg_diff chains [--pack <rpk>] <golden-dir> <chains-dir>
//                                                 real chains: golden/<name>.json against the chain directory <chains-dir>/<name>; with --pack the
//                                                 RatOS/ copy of each chain is shadowed by the image mounted at /v/RatOS (gate G5)
//   cfg_diff kinds <golden-dir>                     section kinds of every chain that the policy table has no row for
//   cfg_diff pins-chains <golden-dir> <chains-dir>  the same chains through load_pin_objects against golden/<name>.pins.json
//   cfg_diff macros <macros_raw json> <mount dir> <main> [<tracker json>]
//                                                 macro_specs of the chain at <mount dir> (mounted at /v, main file <main>, e.g. /printer.cfg) against the
//                                                 expected macros_raw file; with the tracker file (oracle_specs.py --chain output) also every touched getter
//   cfg_diff fuzz <kind> <file>... [--seeds-dir D] [--chains-dir D]
//                                                 fuzz case lines (gen_fuzz.py): reader, getter, glob, pins, save; each line carries the SHA-256 of the oracle result
//   cfg_diff explain <kind> <file> <id>             the host's full result for one fuzz line, to diff against gen_fuzz.py --explain
//   cfg_diff measure <chains-dir> <name>            gate G8: peak heap (allocation counter), the most text open at once and bytes per second of 20 loads
//   cfg_diff fuzzcrash <seconds> <seed>             random mutations of the synthetic seeds through the loader and its readers, no oracle
//   cfg_diff selftest                               the judging of the host-refused class on made-up counts (gate C1)
//   cfg_diff gate <test/cfg dir>                    every comparison of tasks 8-17 over the files found below the directory, printed as the gate table (G1-G6, G8)
// Last line: class counts: exact=<n> host-refused=<n> inexact=<n> mismatch=<n>; exit status 1 on any mismatch.
#include "alloc_count.h"
#include "compare.h"
#include "fuzz_apply.h"
#include "pack_writer.h"
#include "replay.h"
#include "result_json.h"
#include "sha256.h"

#include "ph/cfg/autosave.h"
#include "ph/cfg/dir_backend.h"
#include "ph/cfg/loader.h"
#include "ph/cfg/modules.h"
#include "ph/cfg/pack.h"
#include "ph/cfg/pins.h"
#include "ph/cfg/save.h"
#include "ph/cfg/policy.h"
#include "ph/cfg/specs.h"
#include "ph/cfg/wrapper.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <unistd.h>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

// The test kit's CHECK (pyval_from_json) counts into these; cfg_tests defines them in its own main.cpp.
int g_fail = 0, g_pass = 0;

using nlohmann::json;
namespace fs = std::filesystem;

namespace {

// `cfg_diff gate` calls the commands below with this set: the per-item lines are not printed, mismatches always are.
bool g_quiet = false;
#define OUT(...) \
    do { \
        if (!g_quiet) std::printf(__VA_ARGS__); \
    } while (0)

struct Counts {
    int exact = 0, host_refused = 0, inexact = 0, mismatch = 0;
    void add(cfgt::Verdict v) {
        switch (v) {
            case cfgt::Verdict::Exact: ++exact; break;
            case cfgt::Verdict::HostRefused: ++host_refused; break;
            case cfgt::Verdict::Inexact: ++inexact; break;
            case cfgt::Verdict::Mismatch: ++mismatch; break;
        }
    }
    void print() const {
        std::printf("class counts: exact=%d host-refused=%d inexact=%d mismatch=%d\n", exact, host_refused, inexact, mismatch);
    }
};

// The host-only error codes of the cases the host refused (Verdict::HostRefused): the `what` of such a verdict is the JSON array of the codes
// (possibly cut off at a few hundred bytes, so the codes are read as text, not parsed). A case counts once for each distinct code it carries.
struct Refusals {
    std::map<std::string, size_t> by_code;
    void add(const std::string& what) {
        std::set<std::string> seen;
        for (size_t p = what.find("\"ph-"); p != std::string::npos; p = what.find("\"ph-", p + 1)) {
            const size_t q = what.find('"', p + 1);
            if (q == std::string::npos) break;
            seen.insert(what.substr(p + 1, q - p - 1));
        }
        if (seen.empty()) seen.insert("<no code>");
        for (const std::string& c : seen) ++by_code[c];
    }
    std::string list() const {
        std::string t;
        for (const auto& kv : by_code) t += (t.empty() ? "" : ",") + kv.first + "=" + std::to_string(kv.second);
        return t.empty() ? "none" : t;
    }
    // codes outside kRefusalAllowList, "" when every code is allowed
    std::string outside_allow_list() const;
    void merge(const Refusals& o) {
        for (const auto& kv : o.by_code) by_code[kv.first] += kv.second;
    }
};

// The host-only refusals that may occur on valid-for-Klipper input: a name or path the host cannot carry (non-ASCII section or option
// names, a NUL in a path) and the documented limits of ph::cfg::Limits. Any other code (or none) fails the gate.
const char* const kRefusalAllowList[] = {"ph-nonascii-name", "ph-nul-in-path", "ph-limit-depth", "ph-limit-file", "ph-limit-files",
                                         "ph-limit-glob",    "ph-limit-line",   "ph-limit-options", "ph-limit-sections", "ph-limit-text"};

std::string Refusals::outside_allow_list() const {
    std::string t;
    for (const auto& kv : by_code) {
        bool ok = false;
        for (const char* a : kRefusalAllowList) ok = ok || kv.first == a;
        if (!ok) t += (t.empty() ? "" : ",") + kv.first;
    }
    return t;
}

const std::vector<std::string> kFields = {"files", "sections", "defaults", "raw_config", "autosave", "warnings"};

int cmd_reader(int argc, char** argv, Counts* counts_out = nullptr, int* total_out = nullptr, Refusals* refs_out = nullptr) {
    Counts n;
    int total = 0;
    bool via_pack = false;
    for (int i = 0; i < argc; ++i) {
        if (std::string(argv[i]) == "--pack") {
            via_pack = true;
            continue;
        }
        std::ifstream f(argv[i], std::ios::binary);
        if (!f) {
            std::printf("cannot open %s\n", argv[i]);
            return 2;
        }
        std::string line;
        while (std::getline(f, line)) {
            if (line.empty() || line[0] == '#') continue;
            json c = json::parse(line);
            ++total;
            json r = cfgt::run_reader_case(c, via_pack);
            cfgt::Mismatch m = cfgt::compare_result(c["expect"], r, kFields);
            n.add(m.verdict);
            if (m.verdict == cfgt::Verdict::Mismatch) std::printf("%s: MISMATCH %s\n", c["id"].get<std::string>().c_str(), m.what.c_str());
            if (m.verdict == cfgt::Verdict::HostRefused) {
                OUT("%s: host-refused %s\n", c["id"].get<std::string>().c_str(), m.what.c_str());
                if (refs_out) refs_out->add(m.what);
            }
        }
    }
    OUT("%d cases%s\n", total, via_pack ? " via pack" : "");
    if (counts_out) *counts_out = n;
    if (total_out) *total_out = total;
    if (!g_quiet) n.print();
    return n.mismatch ? 1 : 0;
}

int cmd_chains(int argc, char** argv, Counts* counts_out = nullptr, size_t* chains_out = nullptr, Refusals* refs_out = nullptr) {
    std::string image, pack_path;
    bool via_pack = false;
    if (argc >= 2 && std::string(argv[0]) == "--pack") {
        std::ifstream pf(argv[1], std::ios::binary);
        if (!pf) {
            std::printf("cannot open %s\n", argv[1]);
            return 2;
        }
        image.assign(std::istreambuf_iterator<char>(pf), std::istreambuf_iterator<char>());
        pack_path = argv[1];
        via_pack = true;
        argc -= 2;
        argv += 2;
    }
    if (argc < 2) {
        std::printf("usage: cfg_diff chains [--pack <rpk>] <golden-dir> <chains-dir>\n");
        return 2;
    }
    ph::cfg::PackBackend pack;
    if (via_pack) {
        ph::cfg::PackInfo info;
        const int rc = ph::cfg::PackBackend::open(cfgt::mem_reader(image), static_cast<uint32_t>(image.size()), pack, &info);
        if (rc != 0) {
            std::printf("pack %s does not open: %d\n", pack_path.c_str(), rc);
            return 2;
        }
        // The update-time check (open() leaves it out): SHA-256 over [index_off, end of data).
        const bool sha_ok = cfgt::sha256(std::string_view(image).substr(128)) == std::string(reinterpret_cast<const char*>(info.sha256), 32);
        std::printf("pack: seq=%u files=%u bytes=%zu sha256 %s\n", info.seq, info.file_count, image.size(), sha_ok ? "verified" : "DIFFERS");
        if (!sha_ok) return 1;
    }
    const fs::path golden = argv[0], chains = argv[1];
    std::vector<std::string> names;
    for (const auto& e : fs::directory_iterator(golden))
        if (e.path().extension() == ".json" && e.path().stem().extension() != ".pins") names.push_back(e.path().stem().string());
    std::sort(names.begin(), names.end());
    if (names.empty()) {
        std::printf("no golden files in %s\n", golden.c_str());
        return 2;
    }
    Counts n;
    size_t compared = 0;
    for (const std::string& name : names) {
        std::ifstream gf(golden / (name + ".json"), std::ios::binary);
        json expected = json::parse(gf);
        fs::path dir = name == "oracle-root" ? chains / ".." / "oracle-root" : chains / name;
        const std::string main = name == "oracle-root" ? "/v/RatOS.cfg" : "/v/printer.cfg";
        if (via_pack && name == "oracle-root") {
            // The oracle root holds the tree at its top, not under RatOS/; there is nothing for a mount at /v/RatOS to shadow.
            OUT("%s: skipped via pack (its tree is at the root of the chain, not below RatOS/)\n", name.c_str());
            continue;
        }
        ph::cfg::DirBackend disk(dir.string());
        ph::cfg::Vfs vfs;
        vfs.mount("/v", &disk);
        if (via_pack) vfs.mount("/v/RatOS", &pack);
        ac_reset_peak();
        const size_t base = ac_live();
        ph::cfg::Loaded l = ph::cfg::load_main_config(vfs, main);
        const size_t peak = ac_peak() - base;
        json r = cfgt::result_json(l);
        cfgt::Mismatch m = cfgt::compare_result(expected, r, kFields);
        n.add(m.verdict);
        ++compared;
        if (m.verdict == cfgt::Verdict::HostRefused) {
            std::printf("%s: host-refused %s\n", name.c_str(), m.what.c_str());  // never expected on a real chain: always printed
            if (refs_out) refs_out->add(m.what);
        }
        if (m.verdict == cfgt::Verdict::Mismatch) {
            std::printf("%s: MISMATCH %s\n", name.c_str(), m.what.c_str());
        } else if (g_quiet) {
        } else if (r["ok"].get<bool>()) {
            size_t options = 0;
            for (const auto& s : r["sections"]) options += s["options"].size();
            std::printf("%s: ok files=%zu sections=%zu options=%zu peak_heap=%zu%s\n", name.c_str(), r["files"].size(), r["sections"].size(), options, peak, via_pack ? " via pack" : "");
        } else {
            std::printf("%s: error %s (%s) files=%zu\n", name.c_str(), r["error"]["class"].get<std::string>().c_str(), m.verdict == cfgt::Verdict::Inexact ? "inexact" : "text equal", r["files"].size());
            if (via_pack) std::printf("%s: via pack\n", name.c_str());
        }
    }
    if (counts_out) *counts_out = n;
    if (chains_out) *chains_out = compared;
    if (!g_quiet) n.print();
    return n.mismatch ? 1 : 0;
}

// The section kinds of every chain (Task 12, gate G6): the first word of each section name of golden/<name>.json, listed when the policy
// table has no row for it. Exit 1 when any chain has such a kind.
int cmd_kinds(int argc, char** argv, size_t* chains_out = nullptr, std::string* unlisted_out = nullptr) {
    if (argc < 1) {
        std::printf("usage: cfg_diff kinds <golden-dir>\n");
        return 2;
    }
    const fs::path golden = argv[0];
    std::vector<std::string> names;
    for (const auto& e : fs::directory_iterator(golden))
        if (e.path().extension() == ".json" && e.path().stem().extension() != ".pins") names.push_back(e.path().stem().string());
    std::sort(names.begin(), names.end());
    if (names.empty()) {
        std::printf("no golden files in %s\n", golden.c_str());
        return 2;
    }
    int bad = 0;
    for (const std::string& name : names) {
        std::ifstream gf(golden / (name + ".json"), std::ios::binary);
        json g = json::parse(gf);
        std::vector<std::string> kinds, unlisted;
        for (const auto& s : g["sections"]) {
            const std::string kind = ph::cfg::py_first_word(s["name"].get<std::string>());
            if (std::find(kinds.begin(), kinds.end(), kind) != kinds.end()) continue;
            kinds.push_back(kind);
            if (!ph::cfg::find_kind(kind)) unlisted.push_back(kind);
        }
        std::string list;
        for (const std::string& u : unlisted) list += (list.empty() ? "" : ",") + u;
        OUT("%s: kinds=%zu unlisted=[%s]\n", name.c_str(), kinds.size(), list.c_str());
        if (!unlisted.empty()) {
            bad++;
            if (unlisted_out) *unlisted_out += (unlisted_out->empty() ? "" : "; ") + name + ":" + list;
        }
    }
    if (chains_out) *chains_out = names.size();
    OUT("kinds: %zu chains, with unlisted kinds=%d\n", names.size(), bad);
    return bad ? 1 : 0;
}

// The pin objects of every chain (Task 11): chips, objects, aliases and reserved pins, the first error and every getter the real
// mcu.py/board_pins.py sequence touched, against golden/<name>.pins.json. After an expected error only the prefix up to it is compared:
// Klipper stops there, the host runs the later modules too.
int cmd_pins_chains(int argc, char** argv, size_t* chains_out = nullptr,
                    std::map<std::string, std::set<std::pair<std::string, std::string>>>* touched_out = nullptr) {
    if (argc < 2) {
        std::printf("usage: cfg_diff pins-chains <golden-dir> <chains-dir>\n");
        return 2;
    }
    const fs::path golden = argv[0], chains = argv[1];
    std::vector<std::string> names;
    for (const auto& e : fs::directory_iterator(golden)) {
        const std::string fn = e.path().filename().string();
        if (fn.size() > 10 && fn.compare(fn.size() - 10, 10, ".pins.json") == 0) names.push_back(fn.substr(0, fn.size() - 10));
    }
    std::sort(names.begin(), names.end());
    if (names.empty()) {
        std::printf("no .pins.json files in %s\n", golden.c_str());
        return 2;
    }
    int bad = 0;
    for (const std::string& name : names) {
        std::ifstream gf(golden / (name + ".pins.json"), std::ios::binary);
        json expected = json::parse(gf);
        fs::path dir = name == "oracle-root" ? chains / ".." / "oracle-root" : chains / name;
        const std::string main = name == "oracle-root" ? "/v/RatOS.cfg" : "/v/printer.cfg";
        ph::cfg::DirBackend disk(dir.string());
        ph::cfg::Vfs vfs;
        vfs.mount("/v", &disk);
        ph::cfg::Loaded l = ph::cfg::load_main_config(vfs, main);
        if (!l.report.loaded()) {
            std::printf("%s: MISMATCH the chain does not load\n", name.c_str());
            ++bad;
            continue;
        }
        json r = cfgt::pins_chain_json(l);
        std::string why;
        auto is_prefix = [](const json& a, const json& b) {
            if (a.size() > b.size()) return false;
            for (size_t i = 0; i < a.size(); ++i)
                if (a[i] != b[i]) return false;
            return true;
        };
        if (expected["error"].is_null()) {
            for (const char* f : {"chips", "objects", "state", "error", "tracker"}) {
                json want = expected[f];
                if (std::string(f) == "objects") std::sort(want.begin(), want.end());
                if (want != r[f]) {
                    why = std::string(f) + " differs: expected " + want.dump().substr(0, 200) + " got " + r[f].dump().substr(0, 200);
                    break;
                }
            }
        } else if (expected["error"] != r["error"]) {
            why = "error differs: expected " + expected["error"].dump() + " got " + r["error"].dump();
        } else if (!is_prefix(expected["chips"], r["chips"]) || !is_prefix(expected["tracker"], r["tracker"])) {
            why = "chips or tracker before the error differ";
        }
        if (!why.empty()) {
            std::printf("%s: MISMATCH %s\n", name.c_str(), why.c_str());
            ++bad;
            continue;
        }
        size_t aliases = 0, reserved = 0;
        for (const auto& kv : r["state"].items()) {
            aliases += kv.value()["aliases"].size();
            reserved += kv.value()["reserved"].size();
        }
        if (touched_out)
            for (const json& t : r["tracker"]) (*touched_out)[name].insert({t[0].get<std::string>(), t[1].get<std::string>()});
        if (expected["error"].is_null())
            OUT("%s: pins ok chips=%zu aliases=%zu reserved=%zu\n", name.c_str(), r["chips"].size(), aliases, reserved);
        else
            OUT("%s: pins error equal (%s)\n", name.c_str(), expected["error"].get<std::string>().c_str());
    }
    if (chains_out) *chains_out = names.size();
    OUT("pins-chains: %zu chains, mismatch=%d\n", names.size(), bad);
    return bad ? 1 : 0;
}

// macro_specs over one chain against the real GCodeMacro and DelayedGcode (Task 15, gate G4).
int cmd_macros(int argc, char** argv, size_t* nmacros = nullptr, size_t* ndelayed = nullptr,
               std::set<std::pair<std::string, std::string>>* touched_out = nullptr) {
    if (argc != 3 && argc != 4) {
        std::printf("usage: cfg_diff macros <macros_raw json> <mount dir> <main> [<tracker json>]\n");
        return 2;
    }
    std::ifstream ef(argv[0], std::ios::binary);
    if (!ef) {
        std::printf("cannot open %s\n", argv[0]);
        return 2;
    }
    const json expected = json::parse(ef);
    ph::cfg::DirBackend disk(argv[1]);
    ph::cfg::Vfs vfs;
    vfs.mount("/v", &disk);
    ph::cfg::Loaded l = ph::cfg::load_main_config(vfs, std::string("/v") + argv[2]);
    if (!l.report.loaded()) {
        std::printf("macros: the chain does not load\n");
        return 1;
    }
    ph::cfg::AccessTracker tracker;
    std::vector<ph::gc::MacroSpec> macros;
    std::vector<ph::gc::DelayedSpec> delayed;
    ph::cfg::LoadReport report;
    ph::cfg::macro_specs(l, tracker, macros, delayed, report);
    int bad = 0;
    auto mismatch = [&](const std::string& what) {
        if (++bad <= 10) std::printf("MISMATCH %s\n", what.c_str());
    };
    std::vector<std::string> host_errors;  // the Klipper-class error texts of the host's macro_specs, in order
    for (const ph::cfg::Diag& d : report.diags)
        if (d.sev == ph::cfg::Sev::Error) host_errors.push_back(d.klipper_text);
    const json got = cfgt::specs_json(macros, delayed);
    // `expect` holds {"macros": [...], "delayed": [...]}: the macros_raw golden (a hand extraction) and, below, the specs of the real
    // GCodeMacro and DelayedGcode classes from the tracker file. Every field of the expected entries must equal the host's.
    auto compare_specs = [&](const json& expect, const std::string& what) {
        for (const char* kind : {"macros", "delayed"}) {
            const json& e = expect[kind];
            const json& g = got[kind];
            if (e.size() != g.size()) {
                mismatch(what + " " + kind + " count: expected " + std::to_string(e.size()) + " got " + std::to_string(g.size()));
                continue;
            }
            for (size_t i = 0; i < e.size(); ++i) {
                for (auto it = e[i].begin(); it != e[i].end(); ++it) {
                    const std::string field = it.key();
                    bool same = g[i].contains(field);
                    if (same && field == "initial_duration") same = it.value().get<double>() == g[i][field].get<double>();
                    else if (same) same = it.value() == g[i][field];
                    if (!same) mismatch(what + " " + kind + "[" + std::to_string(i) + "] " + e[i]["section"].get<std::string>() + " field " + field);
                }
            }
        }
    };
    compare_specs(expected, "macros_raw");
    if (argc == 3) {
        for (const std::string& t : host_errors) mismatch("error: " + t);
    }
    OUT("macros: %zu delayed: %zu mismatches: %d\n", macros.size(), delayed.size(), bad);
    if (nmacros) *nmacros = macros.size();
    if (ndelayed) *ndelayed = delayed.size();
    if (argc == 4) {
        std::ifstream tf(argv[3], std::ios::binary);
        if (!tf) {
            std::printf("cannot open %s\n", argv[3]);
            return 2;
        }
        const json t = json::parse(tf);
        // the real classes' specs and errors (oracle_specs.py --chain), not only the tracker
        compare_specs(t["specs"], "real classes");
        if (json(host_errors) != t["errors"]) mismatch("errors: the real classes report " + t["errors"].dump() + ", the host " + json(host_errors).dump());
        const json want = t["tracker"], have = cfgt::tracker_json(tracker);
        int tbad = 0;
        if (want.size() != have.size()) {
            std::printf("MISMATCH tracker length: expected %zu got %zu\n", want.size(), have.size());
            ++tbad;
        }
        for (size_t i = 0; i < want.size() && i < have.size(); ++i)
            if (want[i] != have[i] && ++tbad <= 10) std::printf("MISMATCH tracker[%zu]: expected %s got %s\n", i, want[i].dump().c_str(), have[i].dump().c_str());
        size_t options = 0;
        for (const ph::cfg::SectionRec& s : l.config->sections()) {
            const std::string w = ph::cfg::py_first_word(std::string(l.config->name_of(s)));
            if (w == "gcode_macro" || w == "delayed_gcode") options += s.opts.size();
        }
        OUT("tracker: %zu touched of %zu options, mismatches: %d\n", have.size(), options, tbad);
        if (touched_out)
            for (const json& t : have) touched_out->insert({t[0].get<std::string>(), t[1].get<std::string>()});
        bad += tbad;
    }
    return bad ? 1 : 0;
}


// ---------------------------------------------------------------------------------------------------------------------------------
// Task 18: fuzz replay, limits measurement, crash fuzz and the gate table.

std::string cfg_dir_default() { return CFGT_CFG_DIR; }

std::string lower_ascii(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return s;
}

std::string hex_to_bytes(const std::string& h) {
    std::string r;
    auto v = [](char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; };
    for (size_t i = 0; i + 1 < h.size(); i += 2) r += static_cast<char>(v(h[i]) * 16 + v(h[i + 1]));
    return r;
}

cfgt::FuzzEnv default_env(const std::string& cfg = cfg_dir_default()) { return cfgt::FuzzEnv{cfg + "/fuzz-seeds", cfg + "/ref/chains"}; }

const char* kind_of_file(const std::string& name) {
    for (const char* k : {"reader", "getter", "glob", "pins", "save"})
        if (name.compare(0, std::string(k).size(), k) == 0) return k;
    return nullptr;
}

// Replays one fuzz file; returns the number of lines. `catalogue` (reader files) counts the Klipper error texts of the design catalogue.
size_t fuzz_file(const std::string& kind, const std::string& path, const cfgt::FuzzEnv& env, Counts& n, std::map<std::string, size_t>* catalogue, int& printed,
                 Refusals* refs = nullptr) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        std::printf("cannot open %s\n", path.c_str());
        ++n.mismatch;
        return 0;
    }
    static const char* kCatalogue[] = {"Unable to open config file", "Include file '", "Recursive include of config file", "Source contains parsing errors",
                                       "File contains no section headers"};
    std::string text;
    size_t lines = 0;
    while (std::getline(f, text)) {
        if (text.empty()) continue;
        const json line = json::parse(text);
        ++lines;
        const cfgt::FuzzResult r = cfgt::fuzz_check(kind, line, env);
        n.add(r.verdict);
        if (r.verdict == cfgt::Verdict::HostRefused && refs) refs->add(r.what);
        if (r.verdict == cfgt::Verdict::Mismatch && printed < 20) {
            ++printed;
            std::printf("%s: MISMATCH %s\n", line["id"].get<std::string>().c_str(), r.what.c_str());
        }
        if (catalogue && !line["ok"].get<bool>()) {
            const std::string err = line["err"].get<std::string>();
            for (const char* k : kCatalogue)
                if (err.find(k) != std::string::npos) ++(*catalogue)[k];
        }
    }
    return lines;
}

// cfg_diff fuzz <kind> <file>... [--seeds-dir D] [--chains-dir D]
int cmd_fuzz(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: cfg_diff fuzz <kind> <file>... [--seeds-dir D] [--chains-dir D]\n");
        return 2;
    }
    const std::string kind = argv[0];
    cfgt::FuzzEnv env = default_env();
    std::vector<std::string> files;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--seeds-dir" && i + 1 < argc) env.seeds_dir = argv[++i];
        else if (a == "--chains-dir" && i + 1 < argc) env.chains_dir = argv[++i];
        else files.push_back(a);
    }
    Counts n;
    int printed = 0;
    size_t total = 0;
    Refusals refs;
    for (const std::string& p : files) total += fuzz_file(kind, p, env, n, nullptr, printed, &refs);
    std::printf("fuzz %s: %zu cases\n", kind.c_str(), total);
    n.print();
    std::printf("host-refused by code: %s\n", refs.list().c_str());
    return n.mismatch ? 1 : 0;
}

// cfg_diff explain <kind> <file> <id> [--seeds-dir D] [--chains-dir D]: the host's full result for one fuzz line (diff it against
// gen_fuzz.py --explain <file> <id>).
int cmd_explain(int argc, char** argv) {
    if (argc < 3) {
        std::printf("usage: cfg_diff explain <kind> <file> <id> [--seeds-dir D] [--chains-dir D]\n");
        return 2;
    }
    cfgt::FuzzEnv env = default_env();
    for (int i = 3; i + 1 < argc; i += 2) {
        if (std::string(argv[i]) == "--seeds-dir") env.seeds_dir = argv[i + 1];
        else if (std::string(argv[i]) == "--chains-dir") env.chains_dir = argv[i + 1];
    }
    std::ifstream f(argv[1], std::ios::binary);
    std::string text;
    while (std::getline(f, text)) {
        if (text.empty()) continue;
        const json line = json::parse(text);
        if (line["id"] != argv[2]) continue;
        std::printf("%s\n", cfgt::fuzz_host_result(argv[0], line, env).dump(1, ' ', true, json::error_handler_t::replace).c_str());
        return 0;
    }
    std::printf("id %s not found in %s\n", argv[2], argv[1]);
    return 2;
}

// cfg_diff measure <chains-dir> <name>: gate G8 for one chain.
struct Measure {
    size_t peak_heap = 0, max_open_text = 0, files = 0, live_after = 0, arena_bytes = 0, sections = 0, plan_peak = 0, top_bytes = 0;
    bool plan_ok = false;
    double bytes_per_sec = 0;
    bool loaded = false;
};

void measure_plan(ph::cfg::Vfs& vfs, const std::string& main, Measure& m);

Measure measure_chain(const fs::path& chains, const std::string& name) {
    Measure m;
    const bool root = name == "oracle-root";
    fs::path dir = root ? chains / ".." / "oracle-root" : chains / name;
    const std::string main = root ? "/v/RatOS.cfg" : "/v/printer.cfg";
    ph::cfg::DirBackend disk(dir.string());
    ph::cfg::Vfs vfs;
    vfs.mount("/v", &disk);
    size_t bytes = 0;
    {
        ph::cfg::Loaded l = ph::cfg::load_main_config(vfs, main);
        m.loaded = l.report.loaded();
        m.files = l.config->files().size();
        for (const std::string& f : l.config->files()) {
            std::string data;
            if (disk.read(f.compare(0, 2, "/v") == 0 ? f.substr(2) : f, data, size_t(1) << 24) == ph::cfg::kFsOk) bytes += data.size();
        }
    }
    const int rounds = 20;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < rounds; ++i) {
        ac_reset_peak();
        const size_t base = ac_live();
        ph::cfg::Loaded l = ph::cfg::load_main_config(vfs, main);
        m.live_after = ac_live() - base;
        m.arena_bytes = l.config->arena_bytes();
        m.sections = l.config->sections().size();
        m.peak_heap = std::max(m.peak_heap, ac_peak() - base);
        m.max_open_text = std::max(m.max_open_text, l.stats.peak_open_text_bytes);
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    m.bytes_per_sec = secs > 0 ? double(bytes) * rounds / secs : 0;
    measure_plan(vfs, main, m);
    return m;
}

// B2: the peak heap of SavePlan::plan (SAVE_CONFIG up to the write) over the loaded tree: one autosave option set, the plan built and kept.
void measure_plan(ph::cfg::Vfs& vfs, const std::string& main, Measure& m) {
    ph::cfg::Loaded l = ph::cfg::load_main_config(vfs, main);
    ph::cfg::AutoSave as(*l.autosave);
    as.set("synth_probe", "value", "0.05");  // an invented section and value, no clash with any included option: only so that the plan is not a noop
    const ph::cfg::FixedClock clock("-20260101_120000");
    for (int i = 0; i < 3; ++i) {
        ac_reset_peak();
        const size_t base = ac_live();
        ph::cfg::SavePlan p = as.plan(main, vfs, clock, ph::cfg::Limits{});
        m.plan_ok = p.ok;
        m.plan_peak = std::max(m.plan_peak, ac_peak() - base);
    }
}

// B2: an INVENTED large top file (never RatOS text): [printer] plus synthetic gcode_macro sections of ~1.6 KB each up to `target` bytes,
// then an autosave block. Written to a temp directory and loaded through DirBackend like a real SD-card file.
std::string synthetic_top_file(size_t target) {
    std::string t = "[printer]\nkinematics: cartesian\n";
    for (int n = 0; t.size() < target; ++n) {
        t += "[gcode_macro SYNTH_" + std::to_string(n) + "]\ndescription: invented macro " + std::to_string(n) + "\ngcode:\n";
        for (int k = 0; k < 36; ++k) t += "    G1 X" + std::to_string(n % 200) + " Y" + std::to_string(k) + " F6000 ; synthetic move " + std::to_string(k) + "\n";
        t += "    M117 done {params.N|default(" + std::to_string(n) + ")}\n";
    }
    t += std::string(ph::cfg::kAutosaveHeader.substr(1));  // the header starts with the newline that ends the last line
    t += "#*# [extruder]\n#*# pressure_advance = 0.05\n";
    return t;
}

Measure measure_big(size_t target) {
    Measure m;
    namespace fsys = std::filesystem;
    const fsys::path dir = fsys::temp_directory_path() / ("cfg_big_" + std::to_string(::getpid()));
    fsys::create_directories(dir);
    const std::string text = synthetic_top_file(target);
    {
        std::ofstream(dir / "printer.cfg", std::ios::binary) << text;
    }
    m.top_bytes = text.size();
    ph::cfg::DirBackend disk(dir.string());
    ph::cfg::Vfs vfs;
    vfs.mount("/v", &disk);
    for (int i = 0; i < 3; ++i) {
        ac_reset_peak();
        const size_t base = ac_live();
        ph::cfg::Loaded l = ph::cfg::load_main_config(vfs, "/v/printer.cfg");
        m.loaded = l.report.loaded();
        m.files = l.config->files().size();
        m.arena_bytes = l.config->arena_bytes();
        m.sections = l.config->sections().size();
        m.live_after = ac_live() - base;
        m.peak_heap = std::max(m.peak_heap, ac_peak() - base);
        m.max_open_text = std::max(m.max_open_text, l.stats.peak_open_text_bytes);
    }
    measure_plan(vfs, "/v/printer.cfg", m);
    std::error_code ec;
    fsys::remove_all(dir, ec);
    return m;
}

// Budget for the invented top file of S bytes (documented in docs/dev/config-loader-as-built.md, "Post-merge fixes B"):
//   load peak   <= kBigLoadFactor * S + kBigSlack   (the text once, up to 2x capacity after the read's doubling growth, + the store arena; no 3rd/4th copy of the file)
//   open text   <= S                                (the walker holds the top file once)
//   plan peak   <= kBigPlanFactor * S + kBigSlack   (plan: the read text (cap up to 2x), the merged new text, the block-split copy the walker takes over, then the
//                                                    store; the intermediate copies are released as soon as they are dead)
// Measured on the invented 206,199-byte file: load 396,132 (1.9 x S), plan 751,766 (3.6 x S); before the fix 1,014,368 (4.9 x S) and 1,679,901 (8.1 x S).
constexpr double kBigLoadFactor = 2.5, kBigPlanFactor = 4.0;
constexpr size_t kBigSlack = 65536, kBigTarget = 200 * 1024;

bool big_within_budget(const Measure& m, std::string* line) {
    const double S = double(m.top_bytes);
    const bool load_ok = m.loaded && double(m.peak_heap) <= kBigLoadFactor * S + kBigSlack && m.max_open_text <= m.top_bytes;
    const bool plan_ok = m.plan_ok && double(m.plan_peak) <= kBigPlanFactor * S + kBigSlack;
    if (line) {
        char buf[300];
        std::snprintf(buf, sizeof buf, "synthetic top file %zu bytes: peak_heap=%zu (<= %.0f) max_open_text=%zu (<= %zu) plan_peak=%zu (<= %.0f) arena=%zu", m.top_bytes, m.peak_heap,
                      kBigLoadFactor * S + kBigSlack, m.max_open_text, m.top_bytes, m.plan_peak, kBigPlanFactor * S + kBigSlack, m.arena_bytes);
        *line = buf;
    }
    return load_ok && plan_ok;
}

constexpr size_t kPeakHeapBudget = 460800, kOpenTextBudget = 133120;

int cmd_measure(int argc, char** argv) {
    if (argc != 2) {
        std::printf("usage: cfg_diff measure <chains-dir> <name>\n");
        return 2;
    }
    if (std::string(argv[1]) == "big") {  // cfg_diff measure <any dir> big: the invented 200 KB top file
        const Measure b = measure_big(kBigTarget);
        std::string line;
        const bool ok = big_within_budget(b, &line);
        std::printf("measure big: %s\n", line.c_str());
        return ok ? 0 : 1;
    }
    const Measure m = measure_chain(argv[0], argv[1]);
    std::printf("measure %s: peak_heap=%zu max_open_text=%zu bytes_per_sec=%.0f files=%zu\n", argv[1], m.peak_heap, m.max_open_text, m.bytes_per_sec, m.files);
    std::printf("  steady: live_after_load=%zu arena_bytes=%zu sections=%zu\n", m.live_after, m.arena_bytes, m.sections);
    std::printf("  SavePlan::plan peak_heap=%zu (%s)\n", m.plan_peak, m.plan_ok ? "ok" : "NOT ok");
    return !m.loaded || m.peak_heap > kPeakHeapBudget || m.max_open_text > kOpenTextBudget || !m.plan_ok || m.plan_peak > kPeakHeapBudget ? 1 : 0;
}

// cfg_diff fuzzcrash <seconds> <seed>: random mutations of the synthetic seeds through the loader and everything that reads its result,
// with no oracle. The point is a crash, an assertion or (in a sanitizer build) a report; it prints the case count.
int cmd_fuzzcrash(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: cfg_diff fuzzcrash <seconds> <seed>\n");
        return 2;
    }
    const double seconds = std::atof(argv[0]);
    std::mt19937_64 rng(std::strtoull(argv[1], nullptr, 10));
    const std::string cfg = cfg_dir_default();
    std::vector<json> pool;  // the construct texts of the committed reader slice
    {
        std::ifstream f(cfg + "/vectors/fuzz-slice/reader.jsonl", std::ios::binary);
        std::string l;
        while (std::getline(f, l))
            if (!l.empty()) {
                const json line = json::parse(l);  // a named object: a range-for over json::parse(l)["edits"] would iterate a destroyed temporary
                for (const json& e : line["edits"])
                    if (e.contains("text") || e.contains("hex")) pool.push_back(e.contains("text") ? json{{"text", e["text"]}} : json{{"hex", e["hex"]}});
            }
    }
    if (pool.empty()) pool.push_back(json{{"text", "[a]\nx: 1\n"}});
    std::map<std::string, std::string> files;
    std::vector<std::string> dirs;
    {
        std::ifstream sf(cfg + "/fuzz-seeds/support.json", std::ios::binary);
        const json sup = json::parse(sf);
        for (auto kv = sup.begin(); kv != sup.end(); ++kv) {
            if (kv.key().back() == '/') dirs.push_back(kv.key());
            else files[kv.key()] = kv.value().is_object() ? hex_to_bytes(kv.value()["hex"].get<std::string>()) : kv.value().get<std::string>();
        }
    }
    auto slurp = [](const std::string& p) {
        std::ifstream f(p, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    };
    const std::string mains[2] = {slurp(cfg + "/fuzz-seeds/small.cfg"), slurp(cfg + "/fuzz-seeds/blocks.cfg")};
    auto pick = [&](size_t k) { return size_t(rng() % k); };
    const auto t0 = std::chrono::steady_clock::now();
    size_t cases = 0, loaded = 0, planned = 0;
    while (std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() < seconds) {
        std::string main = mains[pick(2)];
        json edits = json::array();
        for (size_t k = 0, ne = 1 + pick(4); k < ne; ++k) {
            const size_t pos = pick(main.size() + 1);
            const size_t which = pick(10);
            json e;
            if (which < 4) e = {{"op", "ins"}, {"pos", pos}};
            else if (which < 6) e = {{"op", "rep"}, {"pos", pos}, {"len", pick(40)}};
            else if (which < 7) e = {{"op", "del"}, {"pos", pos}, {"len", 1 + pick(60)}};
            else if (which < 8) e = {{"op", "dup"}, {"pos", pos}, {"len", 1 + pick(80)}, {"at", pick(main.size() + 1)}};
            else if (which < 9) e = {{"op", "swap"}, {"i", pick(400)}, {"j", pick(400)}};
            else e = {{"op", "trunc"}, {"pos", pos}};
            if (e["op"] == "ins" || e["op"] == "rep") {
                if (pick(10) == 0) {  // the byte layer
                    std::string raw;
                    for (size_t b = 0, nb = 1 + pick(4); b < nb; ++b) raw += static_cast<char>(rng() & 0xFF);
                    static const char* hexd = "0123456789abcdef";
                    std::string hx;
                    for (unsigned char c : raw) hx += {hexd[c >> 4], hexd[c & 15]};
                    e["hex"] = hx;
                } else {
                    const json& c = pool[pick(pool.size())];
                    e.update(c);
                }
            }
            main = cfgt::apply_edits(main, json::array({e}));
            edits.push_back(e);
        }
        ph::cfg::MemBackend mem;
        for (const std::string& d : dirs) mem.mkdir(d.substr(2, d.size() - 3));
        for (const auto& kv : files) mem.put(kv.first.substr(2), kv.second);
        mem.put("/printer.cfg", main);
        ph::cfg::Vfs vfs;
        vfs.mount("/v", &mem, &mem);
        ph::cfg::Loaded l = ph::cfg::load_main_config(vfs, "/v/printer.cfg");
        ++cases;
        if (!l.report.loaded()) continue;
        ++loaded;
        // everything that reads a loaded configuration
        ph::cfg::AccessTracker tr;
        ph::cfg::DeprecationLog dep;
        for (const ph::cfg::SectionRec& s : l.config->sections()) {
            const std::string sec(l.config->name_of(s));
            ph::cfg::ConfigWrapper w(*l.config, tr, sec, &dep);
            for (const ph::cfg::OptionRec& o : s.opts) {
                const std::string name(l.config->name_of(o));
                try { w.get(name, ph::cfg::Dflt(), true); } catch (const ph::cfg::ConfigError&) {}
                try { w.getint(name, ph::cfg::Dflt(), std::nullopt, std::nullopt, true); } catch (const ph::cfg::ConfigError&) {}
                try { w.getfloat(name, ph::cfg::Dflt(), std::nullopt, std::nullopt, std::nullopt, std::nullopt, true); } catch (const ph::cfg::ConfigError&) {}
                try { w.getboolean(name, ph::cfg::Dflt(), true); } catch (const ph::cfg::ConfigError&) {}
                try { w.getlists(name, ph::cfg::Dflt(), {",", "\n"}, std::nullopt, ph::cfg::ElemKind::Float, true); } catch (const ph::cfg::ConfigError&) {}
            }
        }
        ph::cfg::AutoSave as(*l.autosave);
        as.set("fuzz section", "Fuzz_Opt", "1.5");
        as.set("delta", "first", "multi\nline");
        as.remove_section("alpha");
        ph::cfg::SavePlan p = as.plan("/v/printer.cfg", vfs, ph::cfg::FixedClock("-fuzz"), ph::cfg::Limits{});
        if (p.ok && as.apply(p, vfs) == 0) ++planned;
        ph::cfg::PinSpace pins;
        pins.register_chip("mcu", ph::cfg::ChipKind::Virtual);
        ph::cfg::LoadReport rep;
        std::set<std::string> objects;
        ph::cfg::AccessTracker tr2;
        ph::cfg::load_pin_objects(*l.config, tr2, pins, rep, objects);
    }
    std::printf("fuzzcrash: %zu cases, 0 crashes (%zu loaded, %zu saved)\n", cases, loaded, planned);
    return 0;
}

// ---- the gate
int g_gate_fail = 0;
Counts g_vector_counts;  // the class counts of the G1 reader vectors: the pack path (G5) must reproduce them

void gate_line(const char* id, const std::string& text, bool pass, const std::string& criterion) {
    std::printf("%-24s %s   [%s]\n", id, text.c_str(), pass ? "ok" : ("FAIL: " + criterion).c_str());
    if (!pass) ++g_gate_fail;
}

std::string cnt(const Counts& c) {
    return "exact=" + std::to_string(c.exact) + " host-refused=" + std::to_string(c.host_refused) + " inexact=" + std::to_string(c.inexact) +
           " mismatch=" + std::to_string(c.mismatch);
}

// Gate C1: the bounds on the host-refused class. The comparison itself stops at the first host-only error, so these counts are the only
// thing that notices a loader that refuses what Klipper accepts. Returns "" when the class is within bounds, else what is wrong.
//   refused_exact / inexact_exact < 0: no bound; otherwise the counts must equal them.
//   ceiling_ppm >= 0: host-refused cases must be at most this many per million cases (rounded down, 0 means none).
std::string refusal_problem(const Counts& c, const Refusals& r, size_t total, long refused_exact, long inexact_exact, long ceiling_ppm) {
    std::string why;
    if (refused_exact >= 0 && c.host_refused != refused_exact) why += " host-refused=" + std::to_string(c.host_refused) + " (must be " + std::to_string(refused_exact) + ")";
    if (inexact_exact >= 0 && c.inexact != inexact_exact) why += " inexact=" + std::to_string(c.inexact) + " (must be " + std::to_string(inexact_exact) + ")";
    if (ceiling_ppm >= 0 && static_cast<unsigned long long>(c.host_refused) * 1000000ULL > static_cast<unsigned long long>(ceiling_ppm) * total)
        why += " host-refused " + std::to_string(c.host_refused) + " of " + std::to_string(total) + " is above the ceiling of " + std::to_string(ceiling_ppm) + " per million";
    const std::string out = r.outside_allow_list();
    if (!out.empty()) why += " refusal code outside the allow-list: " + out;
    return why;
}

// The ceilings of the host-refused share, per million cases, just above what the committed seeds give today: reader small+blocks 1037 of 100000
// (10370 per million), reader chain 48 of 25004 (1920 per million, all ph-nonascii-name); getter, glob, pins and save 0 (ceiling 0).
constexpr long kReaderRefusedPpm = 11000, kReaderChainRefusedPpm = 2100;

int cmd_gate(int argc, char** argv) {
    if (argc != 1) {
        std::printf("usage: cfg_diff gate <test/cfg dir>\n");
        return 2;
    }
    const std::string D = argv[0];
    g_quiet = true;
    const std::string golden = D + "/golden/chains", chains = D + "/ref/chains";
    const cfgt::FuzzEnv env = default_env(D);

    {  // G1 reader vectors
        Counts c;
        int total = 0;
        Refusals refs;
        std::string a = D + "/vectors/reader/parser.jsonl", b = D + "/vectors/reader/include.jsonl", d = D + "/vectors/reader/autosave.jsonl";
        char* av[] = {a.data(), b.data(), d.data()};
        cmd_reader(3, av, &c, &total, &refs);
        // today's values: 2 host-refused (a non-ASCII name, a NUL in a path), 4 inexact (both fail, the Klipper text has a non-ASCII repr)
        const std::string why = refusal_problem(c, refs, static_cast<size_t>(total), 2, 4, -1);
        gate_line("G1 reader vectors", cnt(c) + " cases=" + std::to_string(total) + " refused by code: " + refs.list(), c.mismatch == 0 && total > 0 && why.empty(),
                  "mismatch must be 0, host-refused exactly 2, inexact exactly 4;" + why);
        g_vector_counts = c;
    }
    {  // G1 chains via the directory
        Counts c;
        size_t k = 0;
        Refusals refs;
        std::string g = golden, ch = chains;
        char* av[] = {g.data(), ch.data()};
        cmd_chains(2, av, &c, &k, &refs);
        const std::string why = refusal_problem(c, refs, k, 0, 0, -1);
        gate_line("G1 chains (via dir)", std::to_string(k) + " chains " + cnt(c), c.mismatch == 0 && k >= 17 && why.empty(),
                  "mismatch must be 0 and chains >= 17, host-refused and inexact must be 0;" + why);
    }
    {  // G2 reader fuzz
        Counts small, chain;
        Refusals small_refs, chain_refs;
        std::map<std::string, size_t> catalogue;
        size_t ns = 0, nc = 0;
        int printed = 0;
        std::vector<fs::path> files;
        if (fs::exists(D + "/fuzz"))
            for (const auto& e : fs::directory_iterator(D + "/fuzz"))
                if (e.path().extension() == ".jsonl") files.push_back(e.path());
        std::sort(files.begin(), files.end());
        std::map<std::string, std::vector<fs::path>> by_kind;
        for (const fs::path& p : files)
            if (const char* k = kind_of_file(p.filename().string())) by_kind[k].push_back(p);
        for (const fs::path& p : by_kind["reader"]) {
            const bool is_chain = p.filename().string().find("-chain") != std::string::npos;
            const size_t lines = fuzz_file("reader", p.string(), env, is_chain ? chain : small, &catalogue, printed, is_chain ? &chain_refs : &small_refs);
            (is_chain ? nc : ns) += lines;
        }
        Counts sum = small;
        sum.exact += chain.exact, sum.host_refused += chain.host_refused, sum.inexact += chain.inexact, sum.mismatch += chain.mismatch;
        gate_line("G2 reader fuzz", "small+blocks " + std::to_string(ns) + " chain " + std::to_string(nc) + " " + cnt(sum), sum.mismatch == 0 && ns >= 100000 && nc >= 25000,
                  "mismatch 0, n >= 100000 and 25000");
        {  // C1: the host-refused share and the codes (the comparison stops at the first host-only error, so only this bounds the class)
            const std::string w1 = refusal_problem(small, small_refs, ns, -1, -1, kReaderRefusedPpm);
            const std::string w2 = refusal_problem(chain, chain_refs, nc, -1, -1, kReaderChainRefusedPpm);
            gate_line("G2 host-refused", "small+blocks " + std::to_string(small.host_refused) + " of " + std::to_string(ns) + " by code: " + small_refs.list() + "; chain " +
                                             std::to_string(chain.host_refused) + " of " + std::to_string(nc) + " by code: " + chain_refs.list(),
                      w1.empty() && w2.empty(), "host-refused share or code out of bounds:" + w1 + w2);
        }
        static const char* kCat[] = {"Unable to open config file", "Include file '", "Recursive include of config file", "Source contains parsing errors",
                                     "File contains no section headers"};
        for (const char* k : kCat) gate_line("G2 catalogue", std::string(k) + ": " + std::to_string(catalogue[k]), catalogue[k] >= 20, "every count >= 20");
        // G3
        std::string detail;
        bool pass = true;
        const std::map<std::string, size_t> need = {{"getter", 100000}, {"glob", 50000}, {"pins", 50000}, {"save", 20000}};
        Counts all;
        Refusals refs_all;
        std::string refused_detail, refused_why;
        size_t chain_saves = 0;
        for (const char* k : {"getter", "glob", "pins", "save"}) {
            size_t n = 0;
            Counts c;
            Refusals refs;
            size_t all_lines = 0;
            for (const fs::path& p : by_kind[k]) {
                const bool is_chain = p.filename().string().find("-chain") != std::string::npos;
                const size_t lines = fuzz_file(k, p.string(), env, c, nullptr, printed, &refs);
                all_lines += lines;
                if (is_chain) chain_saves += lines;
                else n += lines;
            }
            refused_detail += std::string(k) + " " + std::to_string(c.host_refused) + " of " + std::to_string(all_lines) + " (" + refs.list() + "); ";
            refused_why += refusal_problem(c, refs, all_lines, -1, -1, 0);
            detail += std::string(k) + "=" + std::to_string(n) + " ";
            pass = pass && n >= need.at(k);
            all.exact += c.exact, all.host_refused += c.host_refused, all.inexact += c.inexact, all.mismatch += c.mismatch;
        }
        gate_line("G3 getters/glob/pins/save", detail + cnt(all), pass && all.mismatch == 0, "mismatch 0, n >= 100000 / 50000 / 50000 / 20000");
        gate_line("G3 host-refused", refused_detail + "ceiling 0 for every kind", refused_why.empty(), "a getter, glob, pins or save case was refused by the host:" + refused_why);
        gate_line("G3 save sequences", std::to_string(chain_saves) + " pending-set sequences on real chains", chain_saves >= 1000 && all.mismatch == 0, ">= 1000, mismatch 0");
    }
    {  // G3 vars
        size_t n = 0, bad = 0;
        std::ifstream f(D + "/vectors/unit/vars.jsonl", std::ios::binary);
        std::string l;
        while (std::getline(f, l)) {
            if (l.empty() || l[0] == '#') continue;
            const json c = json::parse(l);
            ++n;
            const std::string why = cfgt::vars_case_diff(c);
            if (!why.empty()) {
                ++bad;
                if (bad <= 10) std::printf("%s: MISMATCH %s\n", c["id"].get<std::string>().c_str(), why.c_str());
            }
        }
        gate_line("G3 vars", std::to_string(n) + " cases mismatch=" + std::to_string(bad), bad == 0 && n > 0, "mismatch must be 0");
    }
    std::map<std::string, std::set<std::pair<std::string, std::string>>> touched;
    {  // pins chains feed G4 touched options
        size_t k = 0;
        std::string g = golden, ch = chains;
        char* av[] = {g.data(), ch.data()};
        const int rc = cmd_pins_chains(2, av, &k, &touched);
        gate_line("G4 pin objects", std::to_string(k) + " chains, pins-chains mismatch=" + std::to_string(rc ? 1 : 0), rc == 0 && k >= 17, "mismatch must be 0");
    }
    {  // G4 macro specs and touched options
        std::string text, tdetail;
        int bad = 0;
        size_t checked = 0;
        std::vector<std::string> names;
        if (fs::exists(D + "/golden/macros"))
            for (const auto& e : fs::directory_iterator(D + "/golden/macros")) {
                const std::string fn = e.path().filename().string();
                if (fn.size() > 5 && fn.compare(fn.size() - 5, 5, ".json") == 0 && fn.find(".tracker.") == std::string::npos) names.push_back(fn.substr(0, fn.size() - 5));
            }
        std::sort(names.begin(), names.end());
        for (const std::string& name : names) {
            const bool root = name == "oracle-root";
            const std::string mj = D + "/golden/macros/" + name + ".json", tj = D + "/golden/macros/" + name + ".tracker.json";
            const std::string dir = root ? D + "/ref/oracle-root" : chains + "/" + name;
            std::string main = root ? "/RatOS.cfg" : "/printer.cfg";
            std::string a0 = mj, a1 = dir, a2 = main, a3 = tj;
            char* av[] = {a0.data(), a1.data(), a2.data(), a3.data()};
            size_t nm = 0, nd = 0;
            std::set<std::pair<std::string, std::string>> t;
            const int rc = cmd_macros(4, av, &nm, &nd, &t);
            bad += rc ? 1 : 0;
            ++checked;
            if (name == "oracle-root" || name == "baseline" || name == "owner") text += name + " " + std::to_string(nm) + "+" + std::to_string(nd) + ", ";
            for (const auto& p : t) touched[name].insert(p);
        }
        gate_line("G4 macro specs", text + std::to_string(checked) + " chains mismatches " + std::to_string(bad), bad == 0 && checked >= 17, "mismatches 0 (oracle-root 188+5, baseline 189+5)");
        for (const auto& kv : touched) {
            std::ifstream gf(golden + "/" + kv.first + ".json", std::ios::binary);
            if (!gf) continue;
            const json g = json::parse(gf);
            std::set<std::pair<std::string, std::string>> have;
            size_t total = 0;
            for (const json& s : g["sections"])
                for (const json& o : s["options"]) {
                    ++total;
                    have.insert({lower_ascii(s["name"].get<std::string>()), o[0].get<std::string>()});  // the tracker records section names lower-cased
                }
            size_t k = 0;
            for (const auto& p : kv.second) {
                if (have.count({lower_ascii(p.first), lower_ascii(p.second)})) ++k;
            }
            tdetail += kv.first + " " + std::to_string(k) + " of " + std::to_string(total) + ", ";
        }
        gate_line("G4 touched options", tdetail + "tracker mismatches " + std::to_string(bad), bad == 0, "tracker mismatches 0");
    }
    {  // G5 pack path
        Counts cr, cc;
        Refusals rr, rc_refs;
        int total = 0;
        size_t k = 0;
        const std::string rpk = D + "/../ratos/pack/ratos.rpk";
        std::string a = D + "/vectors/reader/parser.jsonl", b = D + "/vectors/reader/include.jsonl", d = D + "/vectors/reader/autosave.jsonl", p = "--pack";
        char* av[] = {p.data(), a.data(), b.data(), d.data()};
        cmd_reader(4, av, &cr, &total, &rr);
        std::string r = rpk, g = golden, ch = chains;
        char* cv[] = {p.data(), r.data(), g.data(), ch.data()};
        cmd_chains(4, cv, &cc, &k, &rc_refs);
        const bool same_class_counts = cr.exact == g_vector_counts.exact && cr.host_refused == g_vector_counts.host_refused && cr.inexact == g_vector_counts.inexact;
        const std::string why_chains = refusal_problem(cc, rc_refs, k, 0, 0, -1);
        gate_line("G5 pack path", "reader vectors (replayed=" + std::to_string(total) + " excluded=0, bytes kept) " + cnt(cr) + "; chains via PackBackend " + std::to_string(k) + " " + cnt(cc),
                  cr.mismatch == 0 && cc.mismatch == 0 && total > 0 && k >= 17 && same_class_counts && why_chains.empty() && rr.outside_allow_list().empty(),
                  "mismatch 0; the vectors must give the class counts of G1 (" + cnt(g_vector_counts) + "); chains host-refused and inexact 0;" + why_chains);
    }
    {  // G6 kinds
        size_t k = 0;
        std::string unlisted, g = golden;
        char* av[] = {g.data()};
        const int rc = cmd_kinds(1, av, &k, &unlisted);
        gate_line("G6 kinds", "unlisted=[" + unlisted + "] for " + std::to_string(k) + " chains", rc == 0 && k >= 17, "unlisted=[] for every chain");
    }
    {  // G8 measurements
        const Measure m = measure_chain(chains, "baseline");
        char buf[200];
        std::snprintf(buf, sizeof buf, "baseline peak_heap=%zu (<= %zu) max_open_text=%zu (<= %zu); bytes_per_sec=%.0f", m.peak_heap, kPeakHeapBudget, m.max_open_text, kOpenTextBudget, m.bytes_per_sec);
        gate_line("G8 limits", buf, m.loaded && m.peak_heap <= kPeakHeapBudget && m.max_open_text <= kOpenTextBudget, "peak_heap <= 460800 and max_open_text <= 133120");
        char pb[100];
        std::snprintf(pb, sizeof pb, "baseline SavePlan::plan peak_heap=%zu", m.plan_peak);
        std::string bl;
        const bool big_ok = big_within_budget(measure_big(kBigTarget), &bl);
        gate_line("G8 big top file", std::string(pb) + "; " + bl, m.plan_ok && m.plan_peak <= kPeakHeapBudget && big_ok, "baseline plan peak <= 460800; synthetic 200 KB top file within the documented budget");
    }
    std::printf("gate (cfg_diff): %s\n", g_gate_fail ? "FAIL" : "PASS");
    return g_gate_fail ? 1 : 0;
}

// cfg_diff selftest: the judging of the host-refused class (gate C1) on made-up counts. The negative runs over real inputs are in
// host/tools/cfg_oracle/gate_negative.sh.
int cmd_selftest() {
    int bad = 0;
    auto expect = [&](bool cond, const char* what) {
        if (!cond) {
            std::printf("selftest FAIL: %s\n", what);
            ++bad;
        }
    };
    Counts c;
    c.exact = 90, c.host_refused = 2, c.inexact = 4;
    Refusals ok_refs;
    ok_refs.add("[\"ph-nonascii-name\"]");
    ok_refs.add("[\"ph-nul-in-path\",\"ph-limit-text\"]");
    expect(ok_refs.by_code.size() == 3 && ok_refs.by_code["ph-limit-text"] == 1, "codes are read from the host array");
    expect(refusal_problem(c, ok_refs, 100, 2, 4, -1).empty(), "today's vector counts pass");
    expect(!refusal_problem(c, ok_refs, 100, 1, 4, -1).empty(), "a different host-refused count fails");
    expect(!refusal_problem(c, ok_refs, 100, 2, 3, -1).empty(), "a different inexact count fails");
    expect(!refusal_problem(c, ok_refs, 100, 0, 0, -1).empty(), "chains: any refusal or inexact fails");
    expect(refusal_problem(c, ok_refs, 1000, -1, -1, 2000).empty(), "2 of 1000 is at the ceiling of 2000 per million");
    expect(!refusal_problem(c, ok_refs, 1000, -1, -1, 1999).empty(), "2 of 1000 is above 1999 per million");
    Counts none;
    none.exact = 100;
    expect(refusal_problem(none, Refusals(), 100, -1, -1, 0).empty(), "no refusal passes a ceiling of 0");
    Counts one = none;
    one.host_refused = 1;
    Refusals spurious;
    spurious.add("[\"ph-limit-depth\"]");
    expect(!refusal_problem(one, spurious, 100000, -1, -1, 0).empty(), "one refusal fails a ceiling of 0");
    Refusals odd;
    odd.add("[\"ph-made-up\"]");
    expect(odd.outside_allow_list() == "ph-made-up", "a code outside the allow-list is named");
    expect(!refusal_problem(one, odd, 100000, -1, -1, 100000).empty(), "a code outside the allow-list fails even below the ceiling");
    Refusals cut;
    cut.add("[\"ph-limit-text\",\"ph-lim");  // a cut-off array: the code that is whole is read, the cut one is not a code
    expect(cut.by_code.size() == 1 && cut.by_code.count("ph-limit-text") == 1, "a cut-off array does not invent a code");
    std::printf("selftest: %s\n", bad ? "FAIL" : "ok");
    return bad ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc >= 2 && std::string(argv[1]) == "selftest") return cmd_selftest();
    if (argc >= 2 && std::string(argv[1]) == "reader") return cmd_reader(argc - 2, argv + 2);
    if (argc >= 2 && std::string(argv[1]) == "chains") return cmd_chains(argc - 2, argv + 2);
    if (argc >= 2 && std::string(argv[1]) == "kinds") return cmd_kinds(argc - 2, argv + 2);
    if (argc >= 2 && std::string(argv[1]) == "pins-chains") return cmd_pins_chains(argc - 2, argv + 2);
    if (argc >= 2 && std::string(argv[1]) == "macros") return cmd_macros(argc - 2, argv + 2);
    if (argc >= 2 && std::string(argv[1]) == "fuzz") return cmd_fuzz(argc - 2, argv + 2);
    if (argc >= 2 && std::string(argv[1]) == "explain") return cmd_explain(argc - 2, argv + 2);
    if (argc >= 2 && std::string(argv[1]) == "measure") return cmd_measure(argc - 2, argv + 2);
    if (argc >= 2 && std::string(argv[1]) == "fuzzcrash") return cmd_fuzzcrash(argc - 2, argv + 2);
    if (argc >= 2 && std::string(argv[1]) == "gate") return cmd_gate(argc - 2, argv + 2);
    std::printf("usage: cfg_diff reader [--pack] <jsonl>... | cfg_diff chains [--pack <rpk>] <golden-dir> <chains-dir> | cfg_diff pins-chains <golden-dir> <chains-dir> | cfg_diff kinds <golden-dir> | cfg_diff macros <macros_raw json> <mount dir> <main> [<tracker json>] | cfg_diff fuzz <kind> <file>... | cfg_diff measure <chains-dir> <name> | cfg_diff fuzzcrash <seconds> <seed> | cfg_diff gate <test/cfg dir>\n");
    return 2;
}
