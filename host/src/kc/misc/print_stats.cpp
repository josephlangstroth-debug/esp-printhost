// SPDX-License-Identifier: GPL-3.0-only
// [print_stats] (K/extras/print_stats.py:8-17; F2c 3.8): the constructor loads gcode_move and registers SET_PRINT_STATS_INFO; it reads no option.
#include "virtual_sdcard.h"
#include "shell.h"
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_misc.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/gcode_move.h>
#include <memory>

namespace ph::kc {
namespace {

class PrintStats : public Module {
public:
    PrintStats(Printer& printer, Config& config) {
        gcode_move_ = printer.load_as<GCodeMove>(config, "gcode_move", lbl::PrintStatsInit);
        // reset() sets the counters and the state "standby": nothing of that is observable before plan 4
        printer.gcode().register_command("SET_PRINT_STATS_INFO", lbl::PrintStatsCmdSETPRINTSTATSINFO, shell_handler(lbl::PrintStatsCmdSETPRINTSTATSINFO, 4), false,
                                         "Pass slicer info like layer act and total to klipper");
    }
    const char* class_label() const override { return "PrintStats"; }
    bool has_get_status() const override { return true; }
private:
    std::shared_ptr<GCodeMove> gcode_move_;
};

}  // namespace

ModulePtr make_print_stats(Printer& printer, Config& config) { return std::make_shared<PrintStats>(printer, config); }

}  // namespace ph::kc
