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
// Last line: class counts: exact=<n> host-refused=<n> inexact=<n> mismatch=<n>; exit status 1 on any mismatch.
#include "alloc_count.h"
#include "compare.h"
#include "pack_writer.h"
#include "result_json.h"
#include "sha256.h"

#include "ph/cfg/dir_backend.h"
#include "ph/cfg/loader.h"
#include "ph/cfg/modules.h"
#include "ph/cfg/pack.h"
#include "ph/cfg/policy.h"
#include "ph/cfg/specs.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

// The test kit's CHECK (pyval_from_json) counts into these; cfg_tests defines them in its own main.cpp.
int g_fail = 0, g_pass = 0;

using nlohmann::json;
namespace fs = std::filesystem;

namespace {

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

const std::vector<std::string> kFields = {"files", "sections", "defaults", "raw_config", "autosave", "warnings"};

int cmd_reader(int argc, char** argv) {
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
            if (m.verdict == cfgt::Verdict::HostRefused) std::printf("%s: host-refused %s\n", c["id"].get<std::string>().c_str(), m.what.c_str());
        }
    }
    std::printf("%d cases%s\n", total, via_pack ? " via pack" : "");
    n.print();
    return n.mismatch ? 1 : 0;
}

int cmd_chains(int argc, char** argv) {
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
    for (const std::string& name : names) {
        std::ifstream gf(golden / (name + ".json"), std::ios::binary);
        json expected = json::parse(gf);
        fs::path dir = name == "oracle-root" ? chains / ".." / "oracle-root" : chains / name;
        const std::string main = name == "oracle-root" ? "/v/RatOS.cfg" : "/v/printer.cfg";
        if (via_pack && name == "oracle-root") {
            // The oracle root holds the tree at its top, not under RatOS/; there is nothing for a mount at /v/RatOS to shadow.
            std::printf("%s: skipped via pack (its tree is at the root of the chain, not below RatOS/)\n", name.c_str());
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
        if (m.verdict == cfgt::Verdict::Mismatch) {
            std::printf("%s: MISMATCH %s\n", name.c_str(), m.what.c_str());
        } else if (r["ok"].get<bool>()) {
            size_t options = 0;
            for (const auto& s : r["sections"]) options += s["options"].size();
            std::printf("%s: ok files=%zu sections=%zu options=%zu peak_heap=%zu%s\n", name.c_str(), r["files"].size(), r["sections"].size(), options, peak, via_pack ? " via pack" : "");
        } else {
            std::printf("%s: error %s (%s) files=%zu\n", name.c_str(), r["error"]["class"].get<std::string>().c_str(), m.verdict == cfgt::Verdict::Inexact ? "inexact" : "text equal", r["files"].size());
            if (via_pack) std::printf("%s: via pack\n", name.c_str());
        }
    }
    n.print();
    return n.mismatch ? 1 : 0;
}

// The section kinds of every chain (Task 12, gate G6): the first word of each section name of golden/<name>.json, listed when the policy
// table has no row for it. Exit 1 when any chain has such a kind.
int cmd_kinds(int argc, char** argv) {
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
        std::printf("%s: kinds=%zu unlisted=[%s]\n", name.c_str(), kinds.size(), list.c_str());
        if (!unlisted.empty()) bad++;
    }
    std::printf("kinds: %zu chains, with unlisted kinds=%d\n", names.size(), bad);
    return bad ? 1 : 0;
}

// The pin objects of every chain (Task 11): chips, objects, aliases and reserved pins, the first error and every getter the real
// mcu.py/board_pins.py sequence touched, against golden/<name>.pins.json. After an expected error only the prefix up to it is compared:
// Klipper stops there, the host runs the later modules too.
int cmd_pins_chains(int argc, char** argv) {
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
        if (expected["error"].is_null())
            std::printf("%s: pins ok chips=%zu aliases=%zu reserved=%zu\n", name.c_str(), r["chips"].size(), aliases, reserved);
        else
            std::printf("%s: pins error equal (%s)\n", name.c_str(), expected["error"].get<std::string>().c_str());
    }
    std::printf("pins-chains: %zu chains, mismatch=%d\n", names.size(), bad);
    return bad ? 1 : 0;
}

// macro_specs over one chain against the real GCodeMacro and DelayedGcode (Task 15, gate G4).
int cmd_macros(int argc, char** argv) {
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
    for (const ph::cfg::Diag& d : report.diags)
        if (d.sev == ph::cfg::Sev::Error) mismatch("error in section '" + d.section + "': " + d.klipper_text);
    const json got = cfgt::specs_json(macros, delayed);
    for (const char* kind : {"macros", "delayed"}) {
        const json& e = expected[kind];
        const json& g = got[kind];
        if (e.size() != g.size()) {
            mismatch(std::string(kind) + " count: expected " + std::to_string(e.size()) + " got " + std::to_string(g.size()));
            continue;
        }
        for (size_t i = 0; i < e.size(); ++i) {
            for (auto it = e[i].begin(); it != e[i].end(); ++it) {
                const std::string field = it.key();
                bool same = g[i].contains(field);
                if (same && field == "initial_duration") same = it.value().get<double>() == g[i][field].get<double>();
                else if (same) same = it.value() == g[i][field];
                if (!same) mismatch(std::string(kind) + "[" + std::to_string(i) + "] " + e[i]["section"].get<std::string>() + " field " + field);
            }
        }
    }
    std::printf("macros: %zu delayed: %zu mismatches: %d\n", macros.size(), delayed.size(), bad);
    if (argc == 4) {
        std::ifstream tf(argv[3], std::ios::binary);
        if (!tf) {
            std::printf("cannot open %s\n", argv[3]);
            return 2;
        }
        const json t = json::parse(tf);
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
        std::printf("tracker: %zu touched of %zu options, mismatches: %d\n", have.size(), options, tbad);
        bad += tbad;
    }
    return bad ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc >= 2 && std::string(argv[1]) == "reader") return cmd_reader(argc - 2, argv + 2);
    if (argc >= 2 && std::string(argv[1]) == "chains") return cmd_chains(argc - 2, argv + 2);
    if (argc >= 2 && std::string(argv[1]) == "kinds") return cmd_kinds(argc - 2, argv + 2);
    if (argc >= 2 && std::string(argv[1]) == "pins-chains") return cmd_pins_chains(argc - 2, argv + 2);
    if (argc >= 2 && std::string(argv[1]) == "macros") return cmd_macros(argc - 2, argv + 2);
    std::printf("usage: cfg_diff reader [--pack] <jsonl>... | cfg_diff chains [--pack <rpk>] <golden-dir> <chains-dir> | cfg_diff pins-chains <golden-dir> <chains-dir> | cfg_diff kinds <golden-dir> | cfg_diff macros <macros_raw json> <mount dir> <main> [<tracker json>]\n");
    return 2;
}
