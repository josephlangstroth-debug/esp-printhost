// SPDX-License-Identifier: GPL-3.0-only
// ManualProbe (contract 6.2, N.7): extras/manual_probe.py:9-62, 261-262: the constructor, reset_status and get_status. See manual_probe_impl.h.
#include "manual_probe_impl.h"
#include "motion_shell.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_core.h>
#include <ph/kc/labels_motion.h>
#include <ph/kc/units/gcode_move.h>
#include <memory>
#include <string>

namespace ph::kc {

namespace {

constexpr const char* kManualProbeHelp = "Start manual probe helper script";                   // K/extras/manual_probe.py:62
constexpr const char* kZEndstopCalibrateHelp = "Calibrate a Z endstop";                        // :75
constexpr const char* kZOffsetApplyEndstopHelp = "Adjust the z endstop_position";              // :114

// K/extras/manual_probe.py:17-32: the position_endstop of a section, read without a tracker entry; None (no such option) is false
bool has_position_endstop(Config& config, const char* section) {
    Config sconfig = config.getsection(section);
    return !is_none(sconfig.getfloat("position_endstop", Dflt(PyVal::none()), {}, {}, {}, {}, false));
}

}  // namespace

// K/extras/manual_probe.py:11-49
ManualProbe::ManualProbe(Config& config) {
    Printer& printer = config.get_printer();
    // register commands
    GCodeDispatch& gcode = printer.gcode();
    printer.load_as<GCodeMove>(config, "gcode_move", lbl::ManualProbeInit);
    gcode.register_command("MANUAL_PROBE", lbl::ManualProbeCmdMANUALPROBE, motion_shell_handler(lbl::ManualProbeCmdMANUALPROBE, 4), false,
                           std::string(kManualProbeHelp));
    // endstop value for cartesian printers with separate Z axis, then the three towers of a linear delta printer
    const bool z_position_endstop = has_position_endstop(config, "stepper_z");
    has_position_endstop(config, "stepper_a");
    has_position_endstop(config, "stepper_b");
    has_position_endstop(config, "stepper_c");
    // conditionally register appropriate commands depending on printer
    if (z_position_endstop) {
        gcode.register_command("Z_ENDSTOP_CALIBRATE", lbl::ManualProbeCmdZENDSTOPCALIBRATE, motion_shell_handler(lbl::ManualProbeCmdZENDSTOPCALIBRATE, 4), false,
                               std::string(kZEndstopCalibrateHelp));
        gcode.register_command("Z_OFFSET_APPLY_ENDSTOP", lbl::ManualProbeCmdZOFFSETAPPLYENDSTOP, motion_shell_handler(lbl::ManualProbeCmdZOFFSETAPPLYENDSTOP, 4),
                               false, std::string(kZOffsetApplyEndstopHelp));
    }
    // linear delta printers with A,B,C towers
    if (as_str(config.getsection("printer").get("kinematics")) == "delta") {
        gcode.register_command("Z_OFFSET_APPLY_ENDSTOP", lbl::ManualProbeCmdZOFFSETAPPLYDELTAENDSTOPS,
                               motion_shell_handler(lbl::ManualProbeCmdZOFFSETAPPLYDELTAENDSTOPS, 4), false, std::string(kZOffsetApplyEndstopHelp));
    }
    reset_status();
}

// K/extras/manual_probe.py:53-59
void ManualProbe::reset_status() {
    status_ = StatusVal::dict();
    status_.set("is_active", StatusVal::boolean(false));
    status_.set("z_position", StatusVal::none());
    status_.set("z_position_lower", StatusVal::none());
    status_.set("z_position_upper", StatusVal::none());
}

// K/extras/manual_probe.py:60-61
StatusVal ManualProbe::get_status(double) { return status_; }

// K/extras/manual_probe.py:261-262
ModulePtr manual_probe_load_config(Printer&, Config& config) { return std::make_shared<ManualProbe>(config); }

// K/extras/manual_probe.py:117-124 (contract 4.17, F3 0.13): register ACCEPT with a dummy handler (the Python passes the string 'dummy'), then
// register_command('ACCEPT', None); both E rows carry the owner <anon>. A name registered already raises printer.config_error (GCodeDispatch::register_command
// turns the library's "gcode command ACCEPT already registered" into ph::kc::ConfigError), which becomes the command error.
void verify_no_manual_probe(Printer& printer) {
    GCodeDispatch& gcode = printer.gcode();
    try {
        gcode.register_command("ACCEPT", lbl::Anon, [](ph::gc::GCodeCommand&) { return ph::gc::Step::done(); });
    } catch (const ConfigError&) {
        throw CommandError("Already in a manual Z probe. Use ABORT to abort it.");
    }
    gcode.take_command("ACCEPT");
}

}  // namespace ph::kc
