// SPDX-License-Identifier: GPL-3.0-only
// [ratos] (R/ratos.py:103-178, 226-244; F2c 3.2, 6.6): the constructor in the order of the Python (two rounds of the four option reads around the 18 command
// registrations and the two handlers) and _connect (the lookups and the override hook) are real; the 18 command bodies and _handle_shutdown are shells.
#include "shell.h"
#include "virtual_sdcard.h"
#include <ph/kc/config.h>
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_misc.h>
#include <ph/kc/printer.h>
#include <memory>
#include <string>

namespace ph::kc {
namespace {

// one row per register_command call of register_commands (R/ratos.py:226-244), in that order: the command, the label of its handler, the desc_ text
struct CommandRow { const char* name; const char* owner; const char* desc; };

const CommandRow kCommands[] = {
    {"HELLO_RATOS", lbl::RatOSCmdHELLORATOS, "RatOS mainsail welcome message"},
    {"CACHE_IS_GRAPH_FILES", lbl::RatOSCmdCACHEISGRAPHFILES, "Caches the current is graph files"},
    {"SHOW_IS_GRAPH_FILES", lbl::RatOSCmdSHOWISGRAPHFILES, "Shows the last generated IS graph in the console"},
    {"CONSOLE_ECHO", lbl::RatOSCmdCONSOLEECHO, "Multiline console output"},
    {"RATOS" "_LOG", lbl::RatOSCmdRATOSLOG, "G-code logging command "},
    {"PROCESS_GCODE_FILE", lbl::RatOSCmdPROCESSGCODEFILE, "G-code post-processor for IDEX and RMMU"},
    {"ALLOW_UNKNOWN_GCODE_GENERATOR", lbl::RatOSCmdALLOWUNKNOWNGCODEGENERATOR, "Temporarily allow gcode from generators that cannot be identified by the postprocessor"},
    {"BYPASS_GCODE_PROCESSING", lbl::RatOSCmdBYPASSGCODEPROCESSING, "Disables postprocessor for the next print."},
    {"_SYNC_GCODE_POSITION", lbl::RatOSCmdSYNCGCODEPOSITION, "Syncs the toolhead position to the printer position, used internally to correct positioning errors caused by sweeping in resonance tests."},
    {"_CHECK_BED_MESH_PROFILE_EXISTS", lbl::RatOSCmdCHECKBEDMESHPROFILEEXISTS, "Sets status last_check_bed_mesh_profile_exists_result to True if [bed_mesh] is configured and the specified profile exists, otherwise False."},
    {"_RAISE_ERROR", lbl::RatOSCmdRAISEERROR, "Raises an error when the macro is executed, unlike {action_raise_error()} which is executed when the macro is evaluated (rendered)"},
    {"_TRY", lbl::RatOSCmdTRY, "Implements the try/except/finally pattern"},
    {"_DEBUG_ECHO_STACK_TRACE", lbl::RatOSCmdDEBUGECHOSTACKTRACE, "Logs a gcode command stack trace when debug is enabled. Add comments to template macros formatted exactly {';$some-short-text-without-whitespace'} to enhance callsite identification."},
    {"_MOVE_TO_SAFE_Z_HOME", lbl::RatOSCmdMOVETOSAFEZHOME, "Move to safe home position with optional Z_HOP (pass Z_HOP=True as parameter)"},
    {"_BEACON_CHECK_DIRECTIONAL_REPEATABILITY", lbl::RatOSCmdBEACONCHECKDIRECTIONALREPEATABILITY, "For diagnostics: perform a series of probe points to check the repeatability of the Beacon probe."},
    {"_CAMERA_SNAPSHOT", lbl::RatOSCmdCAMERASNAPSHOT, "For development use only. Take a snapshot from crowsnest snapshot URL and save it to the snapshots subdirectory of the Klipper config directory. Optionally specify SUBDIR to save in a subdirectory of snapshots. Optionally specify URL (default is 'localhost:8080/snapshot')."},
    {"BEACON_PROBE_CLEAN", lbl::RatOSCmdBEACONPROBECLEAN, "Perform a series of beacon contact probes to displace filament from the nozzle tip."},
    {"SET_ZERO_REFERENCE_POSITION", lbl::RatOSCmdSETZEROREFERENCEPOSITION, "Sets the zero reference position for the currently loaded bed mesh."},
};

class RatOS : public Module {
public:
    RatOS(Printer& printer, Config& config) : printer_(printer), config_(config) {
        printer.lookup_object("gcode");
        load_settings();
        register_commands();
        printer.register_event_handler("klippy:connect", lbl::RatOSConnect, [this](const EventArgs&) { connect(); });
        printer.register_event_handler("klippy:shutdown", lbl::RatOSHandleShutdown, shell_event(lbl::RatOSHandleShutdown, 4));
        load_settings();
    }
    const char* class_label() const override { return "RatOS"; }
    bool has_get_status() const override { return true; }

private:
    // R/ratos.py:217-221: the values are not kept (nothing inside the cut reads them); the reads are what the tracker records
    void load_settings() {
        config_.getboolean("enable_gcode_transform", PyVal::boolean(false));
        config_.getboolean("bypass_post_processing", PyVal::boolean(false));
        config_.getboolean("allow_unknown_gcode_generator", PyVal::boolean(false));
        config_.getboolean("allow_unsupported_slicer_versions", PyVal::boolean(false));
    }

    void register_commands() {
        GCodeDispatch& gcode = printer_.gcode();
        for (const CommandRow& c : kCommands) gcode.register_command(c.name, c.owner, shell_handler(c.owner, 4), false, std::string(c.desc));
    }

    // R/ratos.py:160-178
    void connect() {
        v_sd_ = printer_.lookup_object("virtual_sdcard", nullptr);
        // the Python reads the attribute of whatever it got: None has none
        if (!v_sd_) throw KcError("'NoneType' object has no attribute 'sdcard_dirname'");
        if (std::string(v_sd_->class_label()) != VirtualSd::kLabel) throw KcError("RatOS._connect: 'virtual_sdcard' is not a VirtualSD");
        sdcard_dirname_ = static_cast<VirtualSd&>(*v_sd_).sdcard_dirname();
        gm_ratos_ = printer_.lookup_object("gcode_macro " "RatOS");
        gm_calculate_printable_area_ = printer_.lookup_object("gcode_macro CALCULATE_PRINTABLE_AREA");
        toolhead_ = printer_.lookup_object("toolhead");
        display_status_ = printer_.lookup_object("display_status");
        if (config_.has_section("dual_carriage")) dual_carriage_ = printer_.lookup_object("dual_carriage", nullptr);
        if (config_.has_section("rmmu_hub")) rmmu_hub_ = printer_.lookup_object("rmmu_hub", nullptr);
        if (config_.has_section("bed_mesh")) bed_mesh_ = printer_.lookup_object("bed_mesh");
        if (config_.has_section("beacon")) beacon_ = printer_.lookup_object("beacon");
        register_command_overrides();
    }

    // R/ratos.py:246-249: the two overrides of the resonance commands. No section of the owner chain or of the bare configs has [resonance_tester]; with one the
    // override registration (and its labels) belongs to plan 4.
    void register_command_overrides() {
        if (config_.has_section("resonance_tester")) throw NotPortedError("RatOS.register_command_overrides", 4);
    }

    Printer& printer_;
    Config config_;
    ModulePtr v_sd_, gm_ratos_, gm_calculate_printable_area_, toolhead_, display_status_, dual_carriage_, rmmu_hub_, bed_mesh_, beacon_;   // set by connect
    std::string sdcard_dirname_;
};

}  // namespace

ModulePtr make_ratos(Printer& printer, Config& config) { return std::make_shared<RatOS>(printer, config); }

}  // namespace ph::kc
