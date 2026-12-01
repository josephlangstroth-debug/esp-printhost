// SPDX-License-Identifier: GPL-3.0-only
// cfg_diff: replays oracle result files against ph_cfg and prints the class counts (PC tool, not in ctest).
//   cfg_diff reader <jsonl>...                    case files of the reader oracle (host/test/cfg/vectors/reader)
//   cfg_diff chains <golden-dir> <chains-dir>     real chains: golden/<name>.json against the chain directory <chains-dir>/<name>
// Last line: class counts: exact=<n> host-refused=<n> inexact=<n> mismatch=<n>; exit status 1 on any mismatch.
#include "alloc_count.h"
#include "compare.h"
#include "result_json.h"

#include "ph/cfg/dir_backend.h"
#include "ph/cfg/loader.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using nlohmann::json;
namespace fs = std::filesystem;

namespace {

struct Counts {
    int exact = 0, host_refused = 0, inexact = 0, mismatch = 0, deferred = 0;
    void add(cfgt::Verdict v) {
        switch (v) {
            case cfgt::Verdict::Exact: ++exact; break;
            case cfgt::Verdict::HostRefused: ++host_refused; break;
            case cfgt::Verdict::Inexact: ++inexact; break;
            case cfgt::Verdict::Mismatch: ++mismatch; break;
        }
    }
    void print() const {
        if (deferred) std::printf("deferred to Task 9 (autosave block): %d chain(s), compared on ok, files and error only, not counted below\n", deferred);
        std::printf("class counts: exact=%d host-refused=%d inexact=%d mismatch=%d\n", exact, host_refused, inexact, mismatch);
    }
};

const std::vector<std::string> kFields = {"files", "sections", "defaults", "raw_config"};

int cmd_reader(int argc, char** argv) {
    Counts n;
    int total = 0;
    for (int i = 0; i < argc; ++i) {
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
            json r = cfgt::run_reader_case(c);
            cfgt::Mismatch m = cfgt::compare_result(c["expect"], r, kFields);
            n.add(m.verdict);
            if (m.verdict == cfgt::Verdict::Mismatch) std::printf("%s: MISMATCH %s\n", c["id"].get<std::string>().c_str(), m.what.c_str());
            if (m.verdict == cfgt::Verdict::HostRefused) std::printf("%s: host-refused %s\n", c["id"].get<std::string>().c_str(), m.what.c_str());
        }
    }
    std::printf("%d cases\n", total);
    n.print();
    return n.mismatch ? 1 : 0;
}

int cmd_chains(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: cfg_diff chains <golden-dir> <chains-dir>\n");
        return 2;
    }
    const fs::path golden = argv[0], chains = argv[1];
    std::vector<std::string> names;
    for (const auto& e : fs::directory_iterator(golden))
        if (e.path().extension() == ".json") names.push_back(e.path().stem().string());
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
        ph::cfg::DirBackend disk(dir.string());
        ph::cfg::Vfs vfs;
        vfs.mount("/v", &disk);
        ac_reset_peak();
        const size_t base = ac_live();
        ph::cfg::Loaded l = ph::cfg::load_main_config(vfs, main);
        const size_t peak = ac_peak() - base;
        json r = cfgt::result_json(*l.config, l.report);
        std::vector<std::string> fields = kFields;
        const bool deferred = !expected["autosave"]["sections"].empty();
        if (deferred) fields = {"files"};
        cfgt::Mismatch m = cfgt::compare_result(expected, r, fields);
        if (deferred && m.verdict == cfgt::Verdict::Exact) {
            ++n.deferred;
        } else {
            n.add(m.verdict);
        }
        if (m.verdict == cfgt::Verdict::Mismatch) {
            std::printf("%s: MISMATCH %s\n", name.c_str(), m.what.c_str());
        } else if (r["ok"].get<bool>()) {
            size_t options = 0;
            for (const auto& s : r["sections"]) options += s["options"].size();
            std::printf("%s: ok files=%zu sections=%zu options=%zu peak_heap=%zu%s\n", name.c_str(), r["files"].size(), r["sections"].size(), options, peak,
                        deferred ? " (autosave block: sections, defaults and raw_config deferred to Task 9)" : "");
        } else {
            std::printf("%s: error %s (%s) files=%zu\n", name.c_str(), r["error"]["class"].get<std::string>().c_str(), m.verdict == cfgt::Verdict::Inexact ? "inexact" : "text equal", r["files"].size());
        }
    }
    n.print();
    return n.mismatch ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc >= 2 && std::string(argv[1]) == "reader") return cmd_reader(argc - 2, argv + 2);
    if (argc >= 2 && std::string(argv[1]) == "chains") return cmd_chains(argc - 2, argv + 2);
    std::printf("usage: cfg_diff reader <jsonl>... | cfg_diff chains <golden-dir> <chains-dir>\n");
    return 2;
}
