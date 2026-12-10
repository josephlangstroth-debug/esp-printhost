// SPDX-License-Identifier: GPL-3.0-only
// The front half that run_config_phase (run.cpp) and run_scenario (run_scenario.cpp) share (contract 4.6, Changes 16; PC only, private to src/kc/run):
// the output-file writer, the dictionary key rule of McuModel::name(), and run_front, which checks the dictionaries, loads and classifies the config and
// keeps the plan 2 diagnostics, before anything runs.
#pragma once
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "ph/cfg/loader.h"
#include "ph/cfg/modules.h"
#include "ph/cfg/policy.h"
#include <ph/kc/dictionary.h>
#include <ph/kc/hostenv.h>
#include <ph/kc/module.h>
#include <ph/kc/run.h>

namespace ph::kc {

struct RunFileCloser {
    void operator()(std::FILE* f) const { if (f) std::fclose(f); }
};

// Opens <dir>/<name> for writing and calls fn on it. An unopenable file, a writer that throws std::runtime_error and a write error all give false
// (with a line in report.diags).
inline bool write_file(const std::string& dir, const char* name, const std::function<void(std::FILE*)>& fn, RunReport& report) {
    std::string path = dir + "/" + name;
    std::unique_ptr<std::FILE, RunFileCloser> f(std::fopen(path.c_str(), "wb"));
    if (!f) {
        report.diags.push_back("cannot open " + path + " for writing");
        return false;
    }
    try {
        fn(f.get());
    } catch (const std::runtime_error& e) {
        report.diags.push_back(path + ": " + e.what());
        return false;
    }
    if (std::fflush(f.get()) != 0 || std::ferror(f.get())) {
        report.diags.push_back("write error on " + path);
        return false;
    }
    return true;
}

// the dictionary key of a sink: "" for the MCU named mcu (the main one), else the sink's own name (Changes entry 12)
inline std::string dictionary_key(const std::string& mcu_name) { return mcu_name == "mcu" ? std::string() : mcu_name; }

// the dictionary keys the MCU sections of a config give: [mcu] -> "", [mcu <name>] -> dictionary_key(<name>) (McuModel::name(), mcu.py:554-556: the section
// name without its "mcu " prefix)
inline std::set<std::string> mcu_dictionary_keys(const ph::cfg::ConfigStore& store) {
    std::set<std::string> keys;
    for (const ph::cfg::SectionRec& sec : store.sections()) {
        std::string_view n = store.name_of(sec);
        if (n == "mcu")
            keys.insert(std::string());
        else if (n.rfind("mcu ", 0) == 0)
            keys.insert(dictionary_key(std::string(n.substr(4))));
    }
    return keys;
}

// a dictionary key as the config names its MCU: "mcu" for the main one
inline std::string key_label(const std::string& key) { return key.empty() ? std::string("mcu") : key; }

// The dictionary checks, load_main_config and classify of run_config_phase, with its diagnostics in report.diags and report.loaded / report.startable set.
// Returns 2 for a dictionary that does not load or a key that names no MCU section of a config that loaded, 3 when the config did not load (nothing is
// created then), else 0 with the classified config in `out`.
inline int run_front(const std::map<std::string, std::string>& dicts, HostEnv& env, const FactoryTable& table, RunReport& report,
                     std::shared_ptr<const ph::cfg::Loaded>& out) {
    // a dictionary that does not load is a usage error, found before anything runs
    for (const auto& kv : dicts) {
        Dictionary probe;
        std::string err;
        if (!probe.load_json(kv.second, &err)) {
            report.diags.push_back("dictionary '" + key_label(kv.first) + "': " + err);
            return 2;
        }
    }

    ph::cfg::Loaded loaded = ph::cfg::load_main_config(env.vfs(), "/home/pi/printer_data/config/printer.cfg");

    // a dictionary key must name an MCU section of the config ("" the section [mcu], else [mcu <key>]): a usage error with one diagnostic line, never silently
    // ignored. Found before the load diagnostics are added and before anything runs; a config that did not load is exit 3's business.
    if (loaded.report.loaded()) {
        const std::set<std::string> mcu_keys = mcu_dictionary_keys(*loaded.config);
        for (const auto& kv : dicts) {
            if (mcu_keys.count(kv.first)) continue;
            report.diags.push_back("dictionary '" + key_label(kv.first) + "': the config has no [" + (kv.first.empty() ? std::string("mcu") : "mcu " + kv.first) +
                                   "] section");
            return 2;
        }
    }

    // classify (every Implemented or Stub row is waived: D33, D44)
    ph::cfg::Overrides overrides;
    for (const FactoryEntry& e : table.entries())
        if (e.status != UnitStatus::Out) overrides.waived[e.module] = std::string("ported in ph_kc: ") + e.unit;
    ph::cfg::classify(*loaded.config, overrides, loaded.report);
    for (const ph::cfg::Diag& d : loaded.report.diags) report.diags.push_back(d.text);
    report.loaded = loaded.report.loaded();
    if (!report.loaded) return 3;

    // startable: no unwaived block and every kind present has a table row that is not Out
    bool startable = loaded.report.startable();
    for (const ph::cfg::SectionRec& sec : loaded.config->sections()) {
        std::string kind = ph::cfg::py_first_word(loaded.config->name_of(sec));
        if (kind.empty()) continue;
        const FactoryEntry* row = table.find(kind);
        if (!row || row->status == UnitStatus::Out) startable = false;
    }
    report.startable = startable;
    out = std::make_shared<const ph::cfg::Loaded>(std::move(loaded));
    return 0;
}

}  // namespace ph::kc
