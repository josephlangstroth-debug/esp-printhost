// SPDX-License-Identifier: GPL-3.0-only
// [virtual_sdcard] (K/extras/virtual_sdcard.py:17-48; F2c 3.8): the constructor in the order of the Python; handle_shutdown and every command body are shells.
#include "virtual_sdcard.h"
#include "pathutil.h"
#include "shell.h"
#include <ph/kc/config.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/hostenv.h>
#include <ph/kc/labels_misc.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/gcode_macro.h>
#include <memory>
#include <optional>
#include <string>

namespace ph::kc {
namespace {

// virtual_sdcard.py:10-14
const char* const kDefaultErrorGcode =
    "\n"
    "{% if 'heaters' in printer %}\n"
    "   TURN_OFF_HEATERS\n"
    "{% endif %}\n";

}  // namespace

VirtualSd::VirtualSd(Printer& printer, Config& config) {
    printer.register_event_handler("klippy:shutdown", lbl::VirtualSDHandleShutdown, shell_event(lbl::VirtualSDHandleShutdown, 4));
    // sdcard state
    const std::string sd = as_str(config.get("path"));
    sdcard_dirname_ = py_normpath(printer.env().expanduser(sd));
    // print stat tracking: PrintStats loads gcode_move
    printer.load_object(config, "print_stats", Printer::OnMissing::Raise, lbl::VirtualSDInit);
    // error handling
    std::shared_ptr<PrinterGCodeMacro> gcode_macro = printer.load_as<PrinterGCodeMacro>(config, "gcode_macro", lbl::VirtualSDInit);
    gcode_macro->load_template(config, "on_error_gcode", std::string(kDefaultErrorGcode));
    // register commands
    GCodeDispatch& gcode = printer.gcode();
    struct Row { const char* cmd; const char* owner; };
    for (const Row& r : {Row{"M20", lbl::VirtualSDCmdM20}, Row{"M21", lbl::VirtualSDCmdM21}, Row{"M23", lbl::VirtualSDCmdM23}, Row{"M24", lbl::VirtualSDCmdM24},
                         Row{"M25", lbl::VirtualSDCmdM25}, Row{"M26", lbl::VirtualSDCmdM26}, Row{"M27", lbl::VirtualSDCmdM27}})
        gcode.register_command(r.cmd, r.owner, shell_handler(r.owner, 4));
    for (const char* cmd : {"M28", "M29", "M30"})
        gcode.register_command(cmd, lbl::VirtualSDCmdError, shell_handler(lbl::VirtualSDCmdError, 4));
    gcode.register_command("SDCARD_RESET_FILE", lbl::VirtualSDCmdSDCARDRESETFILE, shell_handler(lbl::VirtualSDCmdSDCARDRESETFILE, 4), false,
                           "Clears a loaded SD File. Stops the print if necessary");
    gcode.register_command("SDCARD_PRINT_FILE", lbl::VirtualSDCmdSDCARDPRINTFILE, shell_handler(lbl::VirtualSDCmdSDCARDPRINTFILE, 4), false,
                           "Loads a SD file and starts the print.  May include files in subdirectories.");
}

void VirtualSd::work_handler(double) { throw NotPortedError("VirtualSD.work_handler", 4); }

ModulePtr make_virtual_sdcard(Printer& printer, Config& config) { return std::make_shared<VirtualSd>(printer, config); }

}  // namespace ph::kc
