// SPDX-License-Identifier: GPL-3.0-only
// Test helper of the plan 3 unit tests (contract 3.1, 9 T0.7 item 4): the config-mode fixture of p3_testenv.h copied under the same names (TestHostEnv,
// load_text, TestRoot, TestPrinter: the other tracks' fixtures start from them; p3_testenv.h belongs to kc_p3_tests and is not included here), and the
// declaration of P4Run, the run-mode fixture that the run track implements at milestone A. Header-only, no test names. Every type sits in an anonymous
// namespace and every free function is inline: all plan 3 tests link into the one kc_p4_tests (contract 3.7).
#pragma once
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

// The run mode in one object (contract 9 T0.7 item 4, Changes 21): the config text is inline, the program arrives as one chunk at ready_to_feed 5.0 with EOF
// 0 s later (the shape of every scenario). Until the run track implements it at milestone A every member throws; run may add members, never remove one.
struct P4Run {
    P4Run(const std::string&, const std::string&) { throw std::logic_error("p4env: P4Run needs milestone A"); }
    int run() { throw std::logic_error("p4env: P4Run needs milestone A"); }
    std::string end() const { throw std::logic_error("p4env: P4Run needs milestone A"); }
    ph::kc::Printer& printer() { throw std::logic_error("p4env: P4Run needs milestone A"); }
    std::vector<std::string> s_lines() const { throw std::logic_error("p4env: P4Run needs milestone A"); }
    std::vector<std::string> tape_lines() const { throw std::logic_error("p4env: P4Run needs milestone A"); }
    std::vector<std::string> k_rows() const { throw std::logic_error("p4env: P4Run needs milestone A"); }
};

}  // namespace
