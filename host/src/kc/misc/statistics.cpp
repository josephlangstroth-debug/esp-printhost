// SPDX-License-Identifier: GPL-3.0-only
// statistics.load_config with PrinterSysStats and PrinterStats (K/extras/statistics.py:9-74; F2c 3.13).
#include "error_mcu.h"
#include "shell.h"
#include <ph/kc/clock.h>
#include <ph/kc/hostenv.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/labels_misc.h>
#include <ph/kc/printer.h>
#include <ph/kc/reactor.h>
#include <memory>
#include <string>

namespace ph::kc {
namespace {

class PrinterSysStats : public Module {
public:
    explicit PrinterSysStats(Printer& printer) {
        std::string buf;
        // the Python opens /proc/meminfo and keeps the handle in mem_file; a failure leaves it None (statistics.py:15-18)
        mem_file_open_ = printer.env().read_proc_meminfo(buf);
        // _disconnect closes the handle once and sets it to None; a second call does nothing (statistics.py:20-23, F7 3.11 e: no visible effect)
        printer.register_event_handler("klippy:disconnect", lbl::PrinterSysStatsDisconnect, [this](const EventArgs&) { mem_file_open_ = false; });
    }
    const char* class_label() const override { return "PrinterSysStats"; }
    bool has_get_status() const override { return true; }
    // statistics.py:47-50: last_load_avg 0., last_process_time 0., last_mem_avail 0 (an int); file mode never runs stats(), so the three never change (7.3)
    StatusVal get_status(double) override {
        StatusVal d = StatusVal::dict();
        d.set("sysload", StatusVal::real(0.0));
        d.set("cputime", StatusVal::real(0.0));
        d.set("memavail", StatusVal::integer(0));
        return d;
    }
private:
    bool mem_file_open_ = false;
};

class PrinterStats : public Module {
public:
    explicit PrinterStats(Printer& printer) {
        stats_timer_ = printer.register_timer(lbl::PrinterStatsGenerateStats, shell_timer("PrinterStats.generate_stats", 4), kNever);
        // handle_ready only builds stats_cb and, outside debug output, arms the timer; kc is always file mode, so nothing is armed (statistics.py:62)
        printer.register_event_handler("klippy:ready", lbl::PrinterStatsHandleReady, [](const EventArgs&) {});
    }
    const char* class_label() const override { return "PrinterStats"; }
private:
    TimerPtr stats_timer_;
};

}  // namespace

ModulePtr make_statistics(Printer& printer, Config&) {
    printer.add_object("system_stats", std::make_shared<PrinterSysStats>(printer), lbl::LoadConfig);
    return std::make_shared<PrinterStats>(printer);
}

}  // namespace ph::kc
