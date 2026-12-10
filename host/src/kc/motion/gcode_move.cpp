// SPDX-License-Identifier: GPL-3.0-only
// GCodeMoveImpl (contract 4.17, N.7): extras/gcode_move.py:9-111, 275-276. See gcode_move_impl.h.
#include "gcode_move_impl.h"
#include "motion_shell.h"
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ph::kc {

namespace {

// K/extras/gcode_move.py:26-34: the loop of the commands that take the cmd_<name>_help text when the class has one
struct LoopCommand {
    const char* name;
    const char* owner;
    const char* help;   // null: the Python passes no desc
};

constexpr const char* kSetGcodeOffsetHelp = "Set a virtual offset to g-code positions";          // K/extras/gcode_move.py:189
constexpr const char* kSaveGcodeStateHelp = "Save G-Code coordinate state";                      // :209
constexpr const char* kRestoreGcodeStateHelp = "Restore a previously saved G-Code state";        // :221
constexpr const char* kGetPositionHelp = "Return information on the current location of the toolhead";   // :243-244

const LoopCommand kLoopCommands[] = {
    {"G1", lbl::GCodeMoveCmdG1, nullptr},
    {"G20", lbl::GCodeMoveCmdG20, nullptr},
    {"G21", lbl::GCodeMoveCmdG21, nullptr},
    {"M82", lbl::GCodeMoveCmdM82, nullptr},
    {"M83", lbl::GCodeMoveCmdM83, nullptr},
    {"G90", lbl::GCodeMoveCmdG90, nullptr},
    {"G91", lbl::GCodeMoveCmdG91, nullptr},
    {"G92", lbl::GCodeMoveCmdG92, nullptr},
    {"M220", lbl::GCodeMoveCmdM220, nullptr},
    {"M221", lbl::GCodeMoveCmdM221, nullptr},
    {"SET_GCODE_OFFSET", lbl::GCodeMoveCmdSETGCODEOFFSET, kSetGcodeOffsetHelp},
    {"SAVE_GCODE_STATE", lbl::GCodeMoveCmdSAVEGCODESTATE, kSaveGcodeStateHelp},
    {"RESTORE_GCODE_STATE", lbl::GCodeMoveCmdRESTOREGCODESTATE, kRestoreGcodeStateHelp},
};

}  // namespace

GCodeMoveImpl::GCodeMoveImpl(Printer& printer) : printer_(printer) {
    printer.register_event_handler("klippy:ready", lbl::GCodeMoveHandleReady, [this](const EventArgs&) { handle_ready(); });
    printer.register_event_handler("klippy:shutdown", lbl::GCodeMoveHandleShutdown, motion_shell_event(lbl::GCodeMoveHandleShutdown, 3));
    printer.register_event_handler("toolhead:set_position", lbl::GCodeMoveResetLastPosition, motion_shell_event(lbl::GCodeMoveResetLastPosition, 3));
    printer.register_event_handler("toolhead:manual_move", lbl::GCodeMoveResetLastPosition, motion_shell_event(lbl::GCodeMoveResetLastPosition, 3));
    printer.register_event_handler("gcode:command_error", lbl::GCodeMoveResetLastPosition, motion_shell_event(lbl::GCodeMoveResetLastPosition, 3));
    printer.register_event_handler("extruder:activate_extruder", lbl::GCodeMoveHandleActivateExtruder,
                                   motion_shell_event(lbl::GCodeMoveHandleActivateExtruder, 3));
    printer.register_event_handler("homing:home_rails_end", lbl::GCodeMoveHandleHomeRailsEnd, motion_shell_event(lbl::GCodeMoveHandleHomeRailsEnd, 3));
    // register g-code commands
    GCodeDispatch& gcode = printer.gcode();
    for (const LoopCommand& c : kLoopCommands) {
        std::optional<std::string> desc;
        if (c.help) desc = std::string(c.help);
        gcode.register_command(c.name, c.owner, motion_shell_handler(c.owner, 3), false, desc);
    }
    gcode.register_command("G0", lbl::GCodeMoveCmdG1, motion_shell_handler(lbl::GCodeMoveCmdG1, 3));
    gcode.register_command("M114", lbl::GCodeMoveCmdM114, motion_shell_handler(lbl::GCodeMoveCmdM114, 3), true);
    gcode.register_command("GET_POSITION", lbl::GCodeMoveCmdGETPOSITION, motion_shell_handler(lbl::GCodeMoveCmdGETPOSITION, 3), true,
                           std::string(kGetPositionHelp));
}

// K/extras/gcode_move.py:52-58
void GCodeMoveImpl::handle_ready() {
    is_printer_ready_ = true;
    if (move_transform_ == nullptr) {
        ModulePtr toolhead = printer_.lookup_object("toolhead");
        position_source_ = dynamic_cast<MoveTransform*>(toolhead.get());
        if (position_source_ == nullptr) throw KcError("GCodeMove._handle_ready: the toolhead object is not a move transform");
    }
    reset_last_position();
}

// K/extras/gcode_move.py:78-88
MoveTransform* GCodeMoveImpl::set_move_transform(MoveTransform* transform, bool force) {
    if (move_transform_ != nullptr && !force) throw ConfigError("G-Code move transform already specified");
    MoveTransform* old_transform = move_transform_;
    if (old_transform == nullptr) old_transform = dynamic_cast<MoveTransform*>(printer_.lookup_object("toolhead", nullptr).get());
    move_transform_ = transform;
    position_source_ = transform;
    return old_transform;
}

// K/extras/gcode_move.py:89-92: last_position - base_position per axis (zip), then the e axis divided by extrude_factor
std::vector<double> GCodeMoveImpl::get_gcode_position() const {
    std::vector<double> p;
    for (size_t i = 0; i < last_position_.size() && i < base_position_.size(); i++) p.push_back(last_position_[i] - base_position_[i]);
    p.at(3) /= extrude_factor_;
    return p;
}

// K/extras/gcode_move.py:93-94
double GCodeMoveImpl::get_gcode_speed() const { return speed_ / speed_factor_; }

// K/extras/gcode_move.py:95-96
double GCodeMoveImpl::get_gcode_speed_override() const { return speed_factor_ * 60.; }

// K/extras/gcode_move.py:97-108: the gcode position first, then the dict in Klipper's key order
StatusVal GCodeMoveImpl::get_status(double) {
    const std::vector<double> move_position = get_gcode_position();
    const auto coord = [](const std::vector<double>& v) { return StatusVal::coord(v.at(0), v.at(1), v.at(2), v.at(3)); };
    StatusVal d = StatusVal::dict();
    d.set("speed_factor", StatusVal::real(get_gcode_speed_override()));
    d.set("speed", StatusVal::real(get_gcode_speed()));
    d.set("extrude_factor", StatusVal::real(extrude_factor_));
    d.set("absolute_coordinates", StatusVal::boolean(absolute_coord_));
    d.set("absolute_extrude", StatusVal::boolean(absolute_extrude_));
    d.set("homing_origin", coord(homing_position_));
    d.set("position", coord(last_position_));
    d.set("gcode_position", coord(move_position));
    return d;
}

// K/extras/gcode_move.py:109-111
void GCodeMoveImpl::reset_last_position() {
    if (is_printer_ready_) last_position_ = position_source_ ? position_source_->get_position() : std::vector<double>{0., 0., 0., 0.};
}

// K/extras/gcode_move.py:275-276
ModulePtr gcode_move_load_config(Printer& printer, Config&) { return std::make_shared<GCodeMoveImpl>(printer); }

}  // namespace ph::kc
