// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <map>
#include <string>
#include <vector>
#include <ph/kc/hostenv.h>
#include <ph/kc/module.h>
namespace ph::kc {
struct RunOptions {
    std::string scenario_id;                                  // meta.json "scenario"
    std::map<std::string, std::string> dictionary_json;       // MCU name -> the dictionary file BYTES: "" main, "rpi" secondary (kc_run_main reads the files; they become StartArgs::dictionary_json); a key that no MCU section of the config has ("" needs [mcu], a name needs [mcu <name>]) makes run_config_phase return 2
    std::string out_dir;                                      // the channel files are written here
    double max_virtual_s = 600.0;                             // VirtualPoller::set_limit(max_virtual_s) (T0.13, declared in poller.h): a wait that would pass it throws std::runtime_error("virtual time limit"), which run_config_phase maps to exit 5 (a config phase does not pause, so it never reaches the limit)
};
struct RunReport {
    bool loaded = false, startable = false, ready = false;
    std::string state;                                        // the Printer's state text at the end
    std::vector<std::string> diags;                           // the load report's diagnostics, one line each
    size_t n_m = 0, n_m2 = 0, n_e = 0, n_k = 0, n_cfg = 0, n_obj = 0;
};
// load_main_config over env.vfs() at "/home/pi/printer_data/config/printer.cfg"; Overrides from `table` (every Implemented or Stub row is waived, reason
// "ported in ph_kc: <unit>"); classify; !loaded() -> return 3 (diagnostics in report, nothing created); VirtualClock(0.0), an empty Feed(0.0, {}, kNever), VirtualPoller(clock, &feed, -1)
// (no descriptor is registered in a config phase, so the feed never reports), set_limit(max_virtual_s), Reactor, Printer, run() (a std::runtime_error from the poller's limit: return 5);
// then the channel files of contract 5 into opt.out_dir (m.jsonl from the first sink, m2.jsonl from the second; each is encoded with the dictionary of its MCU under the key rule of
// McuModel::name(): "" for the main MCU). startable = report.startable() && every present kind has a table row that is not Out (D33).
// Returns 0 ready + startable, 1 not startable (channels still written), 2 usage (a dictionary that does not load, or a dictionary key naming no MCU section of a config that loaded: one line in
// report.diags; also an unwritable output file), 3 load failed, 4 state left ready, 5 limit.
int run_config_phase(const RunOptions& opt, HostEnv& env, const FactoryTable& table, RunReport& report);
}
