// SPDX-License-Identifier: GPL-3.0-only
// run_scenario (contract 4.6, D17, D22, Changes 18; run; PC only): the run mode of kc_run. The front half of run_config_phase (run_front), then a Printer in
// run mode over a virtual clock and the scenario's Feed until the run ends, reactor.finalize() while the Printer still exists, and the channel files that
// `channels` lists plus meta.json. See run.h. P4Run (host/test/kc/p4/p4_testenv.h) mirrors the construction, the try, finalize and the error mapping:
// a change here needs the same change there.
#include <ph/kc/run.h>

#include <cstdint>
#include <cstdio>
#include <exception>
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
#include <ph/kc/probe_model.h>
#include <ph/kc/reactor.h>
#include <ph/kc/sha256.h>

namespace ph::kc {

namespace {

// a token of the comma-separated channel list of RunOptions::channels
bool has_channel(const std::string& list, const std::string& tok) {
    size_t at = 0;
    while (at <= list.size()) {
        size_t comma = list.find(',', at);
        if (comma == std::string::npos) comma = list.size();
        if (list.compare(at, comma - at, tok) == 0) return true;
        at = comma + 1;
    }
    return false;
}

std::string g17(double v) {
    char b[40];
    std::snprintf(b, sizeof b, "%.17g", v);
    return b;
}

// meta.json of the run mode (contract 4.6): compact separators, one line; virtual_end and ready_to_feed printed %.17g
std::string meta_text(const RunOptions& opt, const RunReport& r) {
    std::string s = "{\"scenario\":";
    chan::json_str(s, opt.scenario_id);
    s += ",\"mode\":\"core-run\",\"end\":";
    chan::json_str(s, r.end);
    s += ",\"virtual_end\":" + g17(r.virtual_end) + ",\"ready_t0\":0.0,\"ready_to_feed\":" + g17(opt.ready_to_feed) + ",\"n\":{\"m\":" + std::to_string(r.n_m) +
         ",\"m2\":" + std::to_string(r.n_m2) + ",\"e\":" + std::to_string(r.n_e) + ",\"k\":" + std::to_string(r.n_k) + ",\"s\":" + std::to_string(r.n_s) +
         ",\"t\":" + std::to_string(r.n_t) + ",\"cfg\":" + std::to_string(r.n_cfg) + ",\"obj\":" + std::to_string(r.n_obj) + ",\"gline\":" + std::to_string(r.n_gline) +
         "}}\n";
    return s;
}

}  // namespace

int run_scenario(const RunOptions& opt, HostEnv& env, const FactoryTable& table, RunReport& report) {
    // the tape header names the main dictionary's sha256: a usage error without it, found before anything runs (Changes 18)
    const bool want_t = has_channel(opt.channels, "t");
    if (want_t && opt.dictionary_json.count("") == 0) {
        report.diags.push_back("channel t needs the main dictionary");
        return 2;
    }
    std::shared_ptr<const ph::cfg::Loaded> loaded_ptr;
    if (int front = run_front(opt.dictionary_json, env, table, report, loaded_ptr); front != 0) return front;
    // a config that is not startable does not stop the run mode (Changes 18): the run ends as it ends and the exit code follows expect_end

    // the run; the declaration order lets the Printer die first, then the probe model it points at, then the Reactor before its Poller and Clock (D22)
    double eof = 0.0;                                         // the Feed rule: *eof_at, else the largest chunk time, 0.0 without chunks
    std::vector<FeedChunk> chunks;
    for (const RunOptions::Chunk& c : opt.chunks) {
        if (chunks.empty() || c.at > eof) eof = c.at;
        chunks.push_back(FeedChunk{c.at, c.bytes});
    }
    if (opt.eof_at) eof = *opt.eof_at;
    VirtualClock clock(0.0);
    Feed feed(opt.ready_to_feed, std::move(chunks), eof);
    VirtualPoller poller(clock, &feed, kScenarioFeedFd);
    poller.set_limit(opt.max_virtual_s);
    Reactor reactor(clock, poller);
    Recorders rec;
    if (has_channel(opt.channels, "s")) rec.s.enable(true);
    if (want_t) {
        const std::string& d = opt.dictionary_json.at("");
        rec.tape.begin(opt.scenario_id, sha256_hex(d.data(), d.size()), [&clock] { return clock.monotonic(); });
    }
    std::unique_ptr<ProbeModel> probe;                        // outlives the Printer, which holds a plain pointer to it
    std::unique_ptr<Printer> printer;
    bool limit = false, failed = false;
    try {
        if (opt.probe_surface) probe = make_probe_model(*opt.probe_surface);
        StartArgs sa;
        sa.debuginput = true;
        for (const auto& kv : opt.dictionary_json) sa.dictionary_json.emplace(kv.first, kv.second);
        sa.run_after_ready = true;
        sa.gcode_fd = kScenarioFeedFd;
        sa.read_gcode = [&feed](double now, uint8_t* buf, size_t cap) { return feed.read(now, buf, cap); };
        sa.cost_per_command_ms = opt.cost_per_command_ms;
        sa.charge_clock = [&clock](double s) { clock.advance(s); };
        sa.software_version = "?";
        sa.probe_model = probe.get();
        printer = std::make_unique<Printer>(reactor, env, table, rec, std::move(sa), loaded_ptr);
        printer->run();
    } catch (const std::exception& e) {
        if (std::string(e.what()) == "virtual time limit") {
            limit = true;
        } else {
            failed = true;
            report.diags.insert(report.diags.begin(), e.what());
        }
    }
    report.virtual_end = clock.monotonic();
    reactor.finalize();                                       // fibers a pause parked are unwound while the Printer and its units still exist (D22)
    report.n_s = rec.s.size();
    report.n_t = rec.tape.size();
    report.n_gline = static_cast<size_t>(rec.gline);
    if (limit) {                                              // no channel files
        report.end = "limit";
        return 5;
    }
    if (failed) return 4;                                     // report.end stays empty; no channel files
    report.end = printer->end_kind();
    report.state = printer->get_state_message().first;
    report.ready = report.state == Printer::kMessageReady;

    // the channel files that `channels` lists, then meta.json
    const std::vector<SettingLine>& settings = printer->configfile().settings();
    report.n_m = rec.mcus.size() > 0 ? rec.mcus[0].sink->records().size() : 0;
    report.n_m2 = rec.mcus.size() > 1 ? rec.mcus[1].sink->records().size() : 0;
    report.n_e = rec.events.size();
    report.n_k = rec.k.size();
    report.n_cfg = settings.size();
    report.n_obj = printer->registry().entries().size();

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
    const bool want_m = has_channel(opt.channels, "m");
    bool ok = true;
    if (want_m) ok = write_m("m.jsonl", rec.mcus.empty() ? nullptr : &rec.mcus[0]);
    if (ok && rec.mcus.size() > 1 && (want_m || has_channel(opt.channels, "m2"))) ok = write_m("m2.jsonl", &rec.mcus[1]);
    if (ok && has_channel(opt.channels, "e")) ok = write_file(opt.out_dir, "e.jsonl", [&](std::FILE* f) { rec.events.write_jsonl(f); }, report);
    if (ok && has_channel(opt.channels, "k")) ok = write_file(opt.out_dir, "k.jsonl", [&](std::FILE* f) { rec.k.write_jsonl(f); }, report);
    if (ok && has_channel(opt.channels, "s")) ok = write_file(opt.out_dir, "s.jsonl", [&](std::FILE* f) { rec.s.write_jsonl(f); }, report);
    if (ok && want_t) ok = write_file(opt.out_dir, "t.tape.jsonl", [&](std::FILE* f) { rec.tape.write_jsonl(f); }, report);
    if (ok && has_channel(opt.channels, "cfg"))
        ok = write_file(opt.out_dir, "settings.jsonl", [&](std::FILE* f) { chan::write_settings_jsonl(f, settings); }, report);
    if (ok && has_channel(opt.channels, "obj"))
        ok = write_file(opt.out_dir, "objects.jsonl", [&](std::FILE* f) { chan::write_objects_jsonl(f, printer->registry()); }, report);
    const std::string meta = meta_text(opt, report);
    ok = ok && write_file(opt.out_dir, "meta.json", [&](std::FILE* f) {
        if (std::fwrite(meta.data(), 1, meta.size(), f) != meta.size()) throw std::runtime_error("write error");
    }, report);
    if (!ok) return 2;
    return report.end == opt.expect_end ? 0 : 4;
}

}  // namespace ph::kc
