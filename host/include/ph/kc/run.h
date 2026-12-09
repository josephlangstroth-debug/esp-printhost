// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <ph/kc/hostenv.h>
#include <ph/kc/module.h>
#include <ph/kc/probe_model.h>
namespace ph::kc {
struct RunOptions {
    std::string scenario_id;                                  // meta.json "scenario"
    std::map<std::string, std::string> dictionary_json;       // MCU name -> the dictionary file BYTES: "" main, "rpi" secondary (kc_run_main reads the files; they become StartArgs::dictionary_json); a key that no MCU section of the config has ("" needs [mcu], a name needs [mcu <name>]) makes run_config_phase return 2
    std::string out_dir;                                      // the channel files are written here
    double max_virtual_s = 600.0;                             // VirtualPoller::set_limit(max_virtual_s) (T0.13, declared in poller.h): a wait that would pass it throws std::runtime_error("virtual time limit"), which run_config_phase maps to exit 5 (a config phase does not pause, so it never reaches the limit)
    // ---- run mode (plan 3, contract 4.6) ----
    struct Chunk { double at; std::string bytes; };           // seconds after ready_to_feed; bytes of one feed chunk
    std::vector<Chunk> chunks;
    std::optional<double> eof_at;                             // nullopt = the last chunk's at (0.0 without chunks): the Feed rule
    double ready_to_feed = 0.0;
    double cost_per_command_ms = 0.0;
    std::string expect_end = "eof_restart";                   // exit 0 only when the run ends so
    std::string channels = "m,k,s,e,t,cfg,obj";               // which files run_scenario writes (m2 follows m when a second MCU exists); the checkpoint uses "m,t"
    std::optional<SurfaceSpec> probe_surface;                 // 4.14
};
struct RunReport {
    bool loaded = false, startable = false, ready = false;
    std::string state;                                        // the Printer's state text at the end
    std::vector<std::string> diags;                           // the load report's diagnostics, one line each
    size_t n_m = 0, n_m2 = 0, n_e = 0, n_k = 0, n_cfg = 0, n_obj = 0;
    // ---- run mode (plan 3, contract 4.6) ----
    std::string end;                                          // "eof_restart", "error_exit" or "limit"
    double virtual_end = 0.;
    size_t n_s = 0, n_t = 0, n_gline = 0;
};
// load_main_config over env.vfs() at "/home/pi/printer_data/config/printer.cfg"; Overrides from `table` (every Implemented or Stub row is waived, reason
// "ported in ph_kc: <unit>"); classify; !loaded() -> return 3 (diagnostics in report, nothing created); VirtualClock(0.0), an empty Feed(0.0, {}, kNever), VirtualPoller(clock, &feed, -1)
// (no descriptor is registered in a config phase, so the feed never reports), set_limit(max_virtual_s), Reactor, Printer, run() (a std::runtime_error from the poller's limit: return 5);
// then the channel files of contract 5 into opt.out_dir (m.jsonl from the first sink, m2.jsonl from the second; each is encoded with the dictionary of its MCU under the key rule of
// McuModel::name(): "" for the main MCU). startable = report.startable() && every present kind has a table row that is not Out (D33).
// Returns 0 ready + startable, 1 not startable (channels still written), 2 usage (a dictionary that does not load, or a dictionary key naming no MCU section of a config that loaded: one line in
// report.diags; also an unwritable output file), 3 load failed, 4 state left ready, 5 limit.
int run_config_phase(const RunOptions& opt, HostEnv& env, const FactoryTable& table, RunReport& report);
// load, classify and the plan 2 refusals exactly as run_config_phase (exit 2 and 3 before anything runs); then: VirtualClock clock(0.0); Feed feed(ready_to_feed, chunks as FeedChunk,
// eof) with eof = *eof_at or the last chunk's at; VirtualPoller(clock, &feed, kScenarioFeedFd) with set_limit(max_virtual_s); Reactor; Recorders with s.enable(true) only when `s` is
// in `channels` and, when `t` is in `channels`, tape.begin(scenario_id, sha256_hex(d.data(), d.size()) with `const std::string& d = dictionary_json.at("")` (sha256_hex takes a pointer and a size),
// [&]{ return clock.monotonic(); }); StartArgs{run_after_ready = true, gcode_fd = kScenarioFeedFd, read_gcode = bound to Feed::read,
// cost_per_command_ms, charge_clock = [&](double s){ clock.advance(s); }, software_version "?", probe_model from probe_surface}; Printer; printer.run(); reactor.finalize() (D22);
// the channel files; the Printer and then the Reactor are destroyed. A std::runtime_error "virtual time limit" ends the run with end "limit" (exit 5).
// Exit: 0 the run ended as expect_end says; 2 usage; 3 load failed; 4 it ended otherwise or an exception ended it (files written for the first); 5 limit.
inline constexpr int kScenarioFeedFd = 7;                     // any id >= 0 that is not kAsyncFd
int run_scenario(const RunOptions& opt, HostEnv& env, const FactoryTable& table, RunReport& report);
// the flag parser of kc_run, without nlohmann so that `kc_p4_tests` links and tests it (the main() of `kc_run_main.cpp` is the source of the executable only, and a library may not include nlohmann); defined in run_cli.cpp (ph_kc_runpc)
struct CliArgs {
    std::string mode = "config";                              // "config" or "run"
    std::string pi, out, scenario, inputs;
    std::string channels;                                     // "" = RunOptions' default list; run mode only
    std::vector<std::pair<std::string, std::string>> dicts;   // (MCU name or "", dictionary file) in the order given
    double max_virtual_s = 600.0;
    bool list_labels = false;
};
// 0 parsed; 2 usage, with the one-line message in `err`: an unknown flag, a flag without its value, `--mode` other than config|run, `--mode run` without `--scenario`, `--channels` in config mode,
// a `--channels` token outside `m m2 k s e t cfg obj`, a `--dict` given twice for one MCU, `--pi` or `--out` missing (except for `--list-labels`)
int parse_cli(const std::vector<std::string>& args, CliArgs& out, std::string& err);
}
