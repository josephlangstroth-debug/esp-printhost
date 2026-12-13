// SPDX-License-Identifier: GPL-3.0-only
// [tuning_tower] (K/extras/tuning_tower.py:10-23; F2c 4.21): the constructor loads gcode_move and registers TUNING_TOWER; the body is a shell.
// Plan 3 (contract 4.11): the unit derives from the TuningTower of units/tuning_tower.h and is never active before plan 4.
#include "shell.h"
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_misc.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/gcode_move.h>
#include <ph/kc/units/tuning_tower.h>
#include <memory>

namespace ph::kc {
namespace {

class TuningTowerObj : public TuningTower {
public:
    TuningTowerObj(Printer& printer, Config& config) {
        gcode_move_ = printer.load_as<GCodeMove>(config, "gcode_move", lbl::TuningTowerInit);
        printer.gcode().register_command("TUNING_TOWER", lbl::TuningTowerCmdTUNINGTOWER, shell_handler(lbl::TuningTowerCmdTUNINGTOWER, 4), false,
                                         "Tool to adjust a parameter at each Z height");
    }
    const char* class_label() const override { return "TuningTower"; }
    bool is_active() const override { return active_; }   // tuning_tower.py:102-103 `normal_transform is not None`
private:
    std::shared_ptr<GCodeMove> gcode_move_;
    bool active_ = false;   // set with the move transform by TUNING_TOWER, a plan 4 shell
};

}  // namespace

ModulePtr make_tuning_tower(Printer& printer, Config& config) { return std::make_shared<TuningTowerObj>(printer, config); }

}  // namespace ph::kc
