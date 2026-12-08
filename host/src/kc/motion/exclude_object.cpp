// SPDX-License-Identifier: GPL-3.0-only
// ExcludeObject (contract 6.2, N.12): K/extras/exclude_object.py:11-60, 301-302. See exclude_object_impl.h.
#include "exclude_object_impl.h"
#include "motion_shell.h"
#include <ph/kc/events.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/units/gcode_move.h>
#include <memory>
#include <string>

namespace ph::kc {

namespace {

constexpr const char* kStartHelp = "Marks the beginning the current object as labeled";   // K/extras/exclude_object.py:195-196 (two literals joined)
constexpr const char* kEndHelp = "Marks the end the current object";                      // :204
constexpr const char* kExcludeHelp = "Cancel moves inside a specified objects";           // :218
constexpr const char* kDefineHelp = "Provides a summary of an object";                    // :245

}  // namespace

// K/extras/exclude_object.py:12-36
ExcludeObject::ExcludeObject(Config& config) : printer_(config.get_printer()) {
    GCodeDispatch& gcode = printer_.gcode();
    printer_.load_as<GCodeMove>(config, "gcode_move", lbl::ExcludeObjectInit);
    printer_.register_event_handler("klippy:connect", lbl::ExcludeObjectHandleConnect, [this](const EventArgs&) { handle_connect(); });
    printer_.register_event_handler("virtual_sdcard:reset_file", lbl::ExcludeObjectResetFile, motion_shell_event(lbl::ExcludeObjectResetFile, 3));
    gcode.register_command("EXCLUDE_OBJECT_START", lbl::ExcludeObjectCmdEXCLUDEOBJECTSTART, motion_shell_handler(lbl::ExcludeObjectCmdEXCLUDEOBJECTSTART, 3),
                           false, std::string(kStartHelp));
    gcode.register_command("EXCLUDE_OBJECT_END", lbl::ExcludeObjectCmdEXCLUDEOBJECTEND, motion_shell_handler(lbl::ExcludeObjectCmdEXCLUDEOBJECTEND, 3), false,
                           std::string(kEndHelp));
    gcode.register_command("EXCLUDE_OBJECT", lbl::ExcludeObjectCmdEXCLUDEOBJECT, motion_shell_handler(lbl::ExcludeObjectCmdEXCLUDEOBJECT, 3), false,
                           std::string(kExcludeHelp));
    gcode.register_command("EXCLUDE_OBJECT_DEFINE", lbl::ExcludeObjectCmdEXCLUDEOBJECTDEFINE,
                           motion_shell_handler(lbl::ExcludeObjectCmdEXCLUDEOBJECTDEFINE, 3), false, std::string(kDefineHelp));
}

// K/extras/exclude_object.py:59-60
void ExcludeObject::handle_connect() { toolhead_ = printer_.lookup_object("toolhead"); }

// K/extras/exclude_object.py:301-302
ModulePtr exclude_object_load_config(Printer&, Config& config) { return std::make_shared<ExcludeObject>(config); }

}  // namespace ph::kc
