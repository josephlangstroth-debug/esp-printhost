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
        printer.env().read_proc_meminfo(buf);   // the Python opens /proc/meminfo and keeps the handle; a failure is ignored (statistics.py:15-18)
        printer.register_event_handler("klippy:disconnect", lbl::PrinterSysStatsDisconnect, shell_event("PrinterSysStats._disconnect", 4));
    }
    const char* class_label() const override { return "PrinterSysStats"; }
    bool has_get_status() const override { return true; }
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
