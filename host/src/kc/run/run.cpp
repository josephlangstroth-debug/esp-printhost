// SPDX-License-Identifier: GPL-3.0-only
// run_config_phase (contract 4.14 and Changes entry 12): PC only. Load and classify the configuration, run the start sequence of a Printer over a virtual
// clock until the config_end row, then write the channel files of contract 5 into the output directory. The front half (dictionary checks, load,
// classify) is run_front of run_common.h, shared with run_scenario.
#include <ph/kc/run.h>

#include <cstdio>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "run_common.h"
#include "ph/cfg/loader.h"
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
    std::shared_ptr<const ph::cfg::Loaded> loaded_ptr;
    if (int front = run_front(opt.dictionary_json, env, table, report, loaded_ptr); front != 0) return front;
    const bool startable = report.startable;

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
