// SPDX-License-Identifier: GPL-3.0-only
// [display_status] (K/extras/display_status.py:10-24; F2c 3.10): the constructor registers M73, M117 and SET_DISPLAY_TEXT and reads no option; the
// three bodies are shells.
#include "shell.h"
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_misc.h>
#include <ph/kc/printer.h>
#include <memory>

namespace ph::kc {
namespace {

class DisplayStatus : public Module {
public:
    DisplayStatus(Printer& printer, Config&) {
        GCodeDispatch& gcode = printer.gcode();
        gcode.register_command("M73", lbl::DisplayStatusCmdM73, shell_handler(lbl::DisplayStatusCmdM73, 4));
        gcode.register_command("M117", lbl::DisplayStatusCmdM117, shell_handler(lbl::DisplayStatusCmdM117, 4));
        gcode.register_command("SET_DISPLAY_TEXT", lbl::DisplayStatusCmdSETDISPLAYTEXT, shell_handler(lbl::DisplayStatusCmdSETDISPLAYTEXT, 4), false,
                               "Set or clear the display message");
    }
    const char* class_label() const override { return "DisplayStatus"; }
    bool has_get_status() const override { return true; }
};

}  // namespace

ModulePtr make_display_status(Printer& printer, Config& config) { return std::make_shared<DisplayStatus>(printer, config); }

}  // namespace ph::kc
