// SPDX-License-Identifier: GPL-3.0-only
// run_config_phase (contract 4.14 and Changes entry 12): PC only. Load and classify the configuration, run the start sequence of a Printer over a virtual
// clock until the config_end row, then write the channel files of contract 5 into the output directory.
#include <ph/kc/run.h>

#include <cstdio>
#include <functional>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ph/cfg/loader.h"
#include "ph/cfg/modules.h"
#include "ph/cfg/policy.h"
#include <ph/kc/chan_cfg.h>
#include <ph/kc/chan_json.h>
#include <ph/kc/chan_m.h>
#include <ph/kc/clock.h>
#include <ph/kc/dictionary.h>
#include <ph/kc/feed.h>
#include <ph/kc/poller.h>
#include <ph/kc/printer.h>
#include <ph/kc/reactor.h>

namespace ph::kc {

namespace {

struct FileCloser {
    void operator()(std::FILE* f) const { if (f) std::fclose(f); }
};
using FilePtr = std::unique_ptr<std::FILE, FileCloser>;

// Opens <dir>/<name> for writing and calls fn on it. An unopenable file, a writer that throws std::runtime_error and a write error all give false
// (with a line in report.diags).
bool write_file(const std::string& dir, const char* name, const std::function<void(std::FILE*)>& fn, RunReport& report) {
    std::string path = dir + "/" + name;
    FilePtr f(std::fopen(path.c_str(), "wb"));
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
std::string dictionary_key(const std::string& mcu_name) { return mcu_name == "mcu" ? std::string() : mcu_name; }

// the dictionary keys the MCU sections of a config give: [mcu] -> "", [mcu <name>] -> dictionary_key(<name>) (McuModel::name(), mcu.py:554-556: the section
// name without its "mcu " prefix)
std::set<std::string> mcu_dictionary_keys(const ph::cfg::ConfigStore& store) {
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
std::string key_label(const std::string& key) { return key.empty() ? std::string("mcu") : key; }

// meta.json (contract 4.14): compact separators, one line
std::string meta_text(const RunOptions& opt, bool config_done, bool startable, const RunReport& r) {
    std::string s = "{\"scenario\":";
    chan::json_str(s, opt.scenario_id);
    s += std::string(",\"mode\":\"core\",\"end\":\"") + (config_done ? "config_done" : "error_exit") + "\",\"startable\":" + (startable ? "true" : "false") +
         ",\"n\":{\"m\":" + std::to_string(r.n_m) + ",\"m2\":" + std::to_string(r.n_m2) + ",\"e\":" + std::to_string(r.n_e) + ",\"k\":" + std::to_string(r.n_k) +
         ",\"cfg\":" + std::to_string(r.n_cfg) + ",\"obj\":" + std::to_string(r.n_obj) + "}}\n";
    return s;
}

}  // namespace

int run_config_phase(const RunOptions& opt, HostEnv& env, const FactoryTable& table, RunReport& report) {
    // a dictionary that does not load is a usage error, found before anything runs
    for (const auto& kv : opt.dictionary_json) {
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
        for (const auto& kv : opt.dictionary_json) {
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
    auto loaded_ptr = std::make_shared<const ph::cfg::Loaded>(std::move(loaded));

    // the run; the declaration order lets the Printer die first and the Reactor before its Poller and Clock
    VirtualClock clock(0.0);
    Feed feed(0.0, {}, kNever);
    VirtualPoller poller(clock, &feed, -1);
    poller.set_limit(opt.max_virtual_s);
    Reactor reactor(clock, poller);
    Recorders rec;
    StartArgs sa;
    sa.debuginput = true;
    for (const auto& kv : opt.dictionary_json) sa.dictionary_json.emplace(kv.first, kv.second);
    Printer printer(reactor, env, table, rec, std::move(sa), loaded_ptr);
    int rc = 0;
    try {
        rc = printer.run();
    } catch (const std::runtime_error& e) {
        if (std::string(e.what()) != "virtual time limit") throw;
        return 5;
    }
    report.state = printer.get_state_message().first;
    report.ready = report.state == Printer::kMessageReady;

    // the channel files
    const std::vector<SettingLine>& settings = printer.configfile().settings();
    report.n_m = rec.mcus.size() > 0 ? rec.mcus[0].sink->records().size() : 0;
    report.n_m2 = rec.mcus.size() > 1 ? rec.mcus[1].sink->records().size() : 0;
    report.n_e = rec.events.size();
    report.n_k = rec.k.size();
    report.n_cfg = settings.size();
    report.n_obj = printer.registry().entries().size();

    auto write_m = [&](const char* file, const Recorders::Mcu* mcu) {
        return write_file(opt.out_dir, file, [&](std::FILE* f) {
            if (!mcu) return;                                   // no sink: the file is empty
            Dictionary dict;
            auto it = opt.dictionary_json.find(dictionary_key(mcu->name));
            std::string err;
            if (it != opt.dictionary_json.end() && !dict.load_json(it->second, &err)) throw std::runtime_error("dictionary: " + err);
            write_m_jsonl(f, *mcu->sink, dict);
        }, report);
    };
    bool ok = write_m("m.jsonl", rec.mcus.empty() ? nullptr : &rec.mcus[0]);
    if (ok && rec.mcus.size() > 1) ok = write_m("m2.jsonl", &rec.mcus[1]);
    ok = ok && write_file(opt.out_dir, "e.jsonl", [&](std::FILE* f) { rec.events.write_jsonl(f); }, report);
    ok = ok && write_file(opt.out_dir, "k.jsonl", [&](std::FILE* f) { rec.k.write_jsonl(f); }, report);
    ok = ok && write_file(opt.out_dir, "settings.jsonl", [&](std::FILE* f) { chan::write_settings_jsonl(f, settings); }, report);
    ok = ok && write_file(opt.out_dir, "objects.jsonl", [&](std::FILE* f) { chan::write_objects_jsonl(f, printer.registry()); }, report);
    std::string meta = meta_text(opt, rc == 0, startable, report);
    ok = ok && write_file(opt.out_dir, "meta.json", [&](std::FILE* f) {
        if (std::fwrite(meta.data(), 1, meta.size(), f) != meta.size()) throw std::runtime_error("write error");
    }, report);
    if (!ok) return 2;
    if (rc != 0) return 4;
    return startable ? 0 : 1;
}

}  // namespace ph::kc
