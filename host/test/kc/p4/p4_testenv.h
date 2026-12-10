// SPDX-License-Identifier: GPL-3.0-only
// Test helper of the plan 3 unit tests (contract 3.1, 9 T0.7 item 4): the config-mode fixture of p3_testenv.h copied under the same names (TestHostEnv,
// load_text, TestRoot, TestPrinter: the other tracks' fixtures start from them; p3_testenv.h belongs to kc_p3_tests and is not included here), and the
// run-mode fixture P4Run (the run track implemented it at milestone A, RU.9). Header-only, no test names. Every type sits in an anonymous
// namespace and every free function is inline: all plan 3 tests link into the one kc_p4_tests (contract 3.7).
#pragma once
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "ph/cfg/loader.h"
#include "ph/cfg/vfs.h"
#include <ph/kc/clock.h>
#include <ph/kc/config.h>
#include <ph/kc/configfile.h>
#include <ph/kc/feed.h>
#include <ph/kc/hostenv.h>
#include <ph/kc/module.h>
#include <ph/kc/poller.h>
#include <ph/kc/printer.h>
#include <ph/kc/reactor.h>
#include <ph/kc/sha256.h>
#include "../golden/skr2_dict.h"

namespace {

// The home directory "/home/pi" is a MemBackend mounted as source AND sink (Vfs::mount has no sink by default), so that write_replace into an existing
// directory below it succeeds.
struct TestHostEnv : ph::kc::HostEnv {
    TestHostEnv() { vfs_.mount("/home/pi", &backend_, &backend_); }
    // vfs_ holds a mount that points at backend_: a copy or move would leave the copy pointing into the original
    TestHostEnv(const TestHostEnv&) = delete;
    TestHostEnv(TestHostEnv&&) = delete;
    TestHostEnv& operator=(const TestHostEnv&) = delete;
    TestHostEnv& operator=(TestHostEnv&&) = delete;
    std::string home() const override { return "/home/pi"; }
    ph::cfg::Vfs& vfs() override { return vfs_; }
    bool read_proc_meminfo(std::string& out) override { out.clear(); return true; }
    bool read_host_temperature(const std::string&, std::string&) override { return false; }
    // writes a file into the tree, creating its directories; the path is below the home directory ("printer_data/config/printer.cfg")
    void put(const std::string& path_below_home, std::string text) {
        std::string p = path_below_home;
        while (!p.empty() && p[0] == '/') p.erase(0, 1);
        backend_.put("/" + p, std::move(text));
    }
private:
    ph::cfg::MemBackend backend_;
    ph::cfg::Vfs vfs_;
};

// puts /home/pi/printer_data/config/printer.cfg and runs load_main_config on it (the config chain of the tests is inline text, no .kcfg file)
inline std::shared_ptr<const ph::cfg::Loaded> load_text(TestHostEnv& env, const std::string& printer_cfg_text) {
    env.put("printer_data/config/printer.cfg", printer_cfg_text);
    return std::make_shared<const ph::cfg::Loaded>(ph::cfg::load_main_config(env.vfs(), "/home/pi/printer_data/config/printer.cfg"));
}

struct TestRoot { std::shared_ptr<ph::kc::ConfigFileObject> cf; ph::kc::Config cfg; };

// The members are in this order so that the Reactor dies before its Poller and Clock, as its own rule asks, and the Printer dies first of all.
struct TestPrinter {
    TestHostEnv env;
    ph::kc::VirtualClock clock{0.0};
    ph::kc::Feed feed{0.0, {}, ph::kc::kNever};
    ph::kc::VirtualPoller poller{clock, &feed, -1};
    ph::kc::Reactor reactor{clock, poller};
    ph::kc::Recorders rec;
    ph::kc::FactoryTable table;
    std::unique_ptr<ph::kc::Printer> printer;

    // Loads the text, registers the core rows and then the test's own rows (D24: a test never needs another track's rows), and constructs the Printer with
    // StartArgs{}, which runs the construction hooks (no classify, no start sequence: Printer::run and run_config_phase are the test's own calls).
    TestPrinter(const std::string& printer_cfg_text, const std::function<void(ph::kc::FactoryTable&)>& add_rows = {}) {
        auto loaded = load_text(env, printer_cfg_text);
        ph::kc::register_core_factories(table);
        if (add_rows) add_rows(table);
        printer = std::make_unique<ph::kc::Printer>(reactor, env, table, rec, ph::kc::StartArgs{}, loaded);
    }

    // Stands in for the read_config steps (a) to (c) of the start sequence: the configfile object over the text, registered as "configfile", and the root
    // Config. A test that calls load_object needs the root.
    TestRoot root(const std::string& printer_cfg_text) {
        auto loaded = load_text(env, printer_cfg_text);
        auto cf = std::make_shared<ph::kc::ConfigFileObject>(*printer, loaded);
        printer->registry().set("configfile", cf);
        return TestRoot{cf, cf->read_main_config()};
    }

    std::vector<std::string> e_rows() const { return rec.events.lines(); }
    std::vector<std::string> k_rows() const { return rec.k.lines(); }
};

// The run mode in one object (contract 9 T0.7 item 4, Changes 21; run, RU.9): the config text is inline, the program arrives as one chunk at ready_to_feed 5.0
// with EOF 0 s later (the shape of every scenario): VirtualClock(0.0), Feed(5.0, {{0.0, gcode}}, 0.0), VirtualPoller(clock, &feed, 7) with set_limit(60.0),
// Reactor, Recorders, StartArgs{run_after_ready, gcode_fd 7, read_gcode bound to Feed::read, charge_clock = VirtualClock::advance, the SKR 2 dictionary under
// ""}, Printer. The table is full_factory_table(), or register_core_factories plus `rows` when rows are given. Channels as RunOptions::channels: `s` enables
// the S log, `t` begins the tape ("p4run", sha256_hex of the dictionary bytes, the virtual clock); the two-argument form lists m,k,s,e,t.
// P4Run is its own harness, not a call to run_scenario: it mirrors steps 1-6 of run_scenario (contract 4.6: the clock, Feed, poller, Reactor, Recorders
// and StartArgs construction, the try, finalize and the error mapping; Changes 17, 18, 126), so a change to the one needs the same change in the other.
// run(): printer.run() inside a try; a std::exception gives 4, an empty end() and its text first in diags(); a normal return gives 0 and end() =
// end_kind(); on both paths reactor.finalize() runs before the return (D22), so a fiber that a pause parked after request_exit is unwound while the
// Printer, its dispatcher Mutex and the units still exist. The members die in reverse order after the destructor body has finalized again (idempotent):
// the Printer first, the Reactor after it, the Poller and Clock last. Other tracks use it only after HO-A; members may be added, never removed (Q13).
struct P4Run {
    P4Run(const std::string& printer_cfg_text, const std::string& gcode) : P4Run(printer_cfg_text, gcode, "m,k,s,e,t") {}
    P4Run(const std::string& printer_cfg_text, const std::string& gcode, const std::string& channels,
          std::function<void(ph::kc::FactoryTable&)> rows = {})
        : feed_(5.0, {ph::kc::FeedChunk{0.0, gcode}}, 0.0) {
        poller_.set_limit(60.0);
        const std::string dict = ph::kc::testdata::kSkr2DictJson;
        if (has_channel(channels, "s")) rec_.s.enable(true);
        if (has_channel(channels, "t")) rec_.tape.begin("p4run", ph::kc::sha256_hex(dict.data(), dict.size()), [this] { return clock_.monotonic(); });
        const ph::kc::FactoryTable* table = &ph::kc::full_factory_table();
        if (rows) {
            ph::kc::register_core_factories(own_table_);
            rows(own_table_);
            table = &own_table_;
        }
        auto loaded = load_text(env_, printer_cfg_text);
        ph::kc::StartArgs args;
        args.dictionary_json.emplace("", dict);
        args.run_after_ready = true;
        args.gcode_fd = 7;
        args.read_gcode = [this](double now, uint8_t* buf, size_t cap) { return feed_.read(now, buf, cap); };
        args.charge_clock = [this](double s) { clock_.advance(s); };
        args.software_version = "?";
        printer_ = std::make_unique<ph::kc::Printer>(reactor_, env_, *table, rec_, std::move(args), loaded);
    }
    ~P4Run() { reactor_.finalize(); }
    P4Run(const P4Run&) = delete;
    P4Run& operator=(const P4Run&) = delete;

    int run() {
        int rc = 0;
        try {
            printer_->run();
            end_ = printer_->end_kind();
        } catch (const std::exception& e) {
            end_.clear();
            diags_.insert(diags_.begin(), e.what());
            rc = 4;
        }
        virtual_end_ = clock_.monotonic();
        reactor_.finalize();
        return rc;
    }
    std::string end() const { return end_; }
    ph::kc::Printer& printer() { return *printer_; }
    std::vector<std::string> s_lines() const { return rec_.s.lines(); }
    std::vector<std::string> tape_lines() const { return rec_.tape.lines(); }
    std::vector<std::string> k_rows() const { return rec_.k.lines(); }
    double virtual_end() const { return virtual_end_; }               // the virtual clock when run() returned (RunReport::virtual_end)
    std::vector<std::string> e_rows() const { return rec_.events.lines(); }
    std::vector<std::string> diags() const { return diags_; }        // RunReport::diags: the text of the exception that ended the run first

private:
    // a token of the comma-separated channel list, as RunOptions::channels
    static bool has_channel(const std::string& list, const std::string& tok) {
        size_t at = 0;
        while (at <= list.size()) {
            size_t comma = list.find(',', at);
            if (comma == std::string::npos) comma = list.size();
            if (list.compare(at, comma - at, tok) == 0) return true;
            at = comma + 1;
        }
        return false;
    }
    TestHostEnv env_;
    ph::kc::VirtualClock clock_{0.0};
    ph::kc::Feed feed_;
    ph::kc::VirtualPoller poller_{clock_, &feed_, 7};
    ph::kc::Reactor reactor_{clock_, poller_};
    ph::kc::Recorders rec_;
    ph::kc::FactoryTable own_table_;
    std::unique_ptr<ph::kc::Printer> printer_;
    std::string end_;
    double virtual_end_ = 0.0;
    std::vector<std::string> diags_;
};

}  // namespace
