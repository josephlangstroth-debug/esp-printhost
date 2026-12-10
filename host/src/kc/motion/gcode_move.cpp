// SPDX-License-Identifier: GPL-3.0-only
// GCodeMoveImpl (contract 4.17, N.7): extras/gcode_move.py:9-276. See gcode_move_impl.h.
#include "gcode_move_impl.h"
#include "ph/gcode_rt/step.h"
#include <ph/gcode_rt/py_num.h>
#include <ph/kc/errors.h>
#include <ph/kc/events.h>
#include <ph/kc/gcode_args.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_motion.h>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ph::kc {

namespace {

constexpr const char* kSetGcodeOffsetHelp = "Set a virtual offset to g-code positions";          // K/extras/gcode_move.py:189
constexpr const char* kSaveGcodeStateHelp = "Save G-Code coordinate state";                      // :209
constexpr const char* kRestoreGcodeStateHelp = "Restore a previously saved G-Code state";        // :221
constexpr const char* kGetPositionHelp = "Return information on the current location of the toolhead";   // :243-244

// "%.<precision>f" % v (two passes of snprintf: the length, then the text)
std::string fixed(double v, int precision) {
    const int n = std::snprintf(nullptr, 0, "%.*f", precision, v);
    std::string s(static_cast<size_t>(n) + 1, '\0');
    std::snprintf(&s[0], s.size(), "%.*f", precision, v);
    s.resize(static_cast<size_t>(n));
    return s;
}

}  // namespace

GCodeMoveImpl::GCodeMoveImpl(Printer& printer) : printer_(printer) {
    printer.register_event_handler("klippy:ready", lbl::GCodeMoveHandleReady, [this](const EventArgs&) { handle_ready(); });
    printer.register_event_handler("klippy:shutdown", lbl::GCodeMoveHandleShutdown, [this](const EventArgs&) { handle_shutdown(); });
    printer.register_event_handler("toolhead:set_position", lbl::GCodeMoveResetLastPosition, [this](const EventArgs&) { reset_last_position(); });
    printer.register_event_handler("toolhead:manual_move", lbl::GCodeMoveResetLastPosition, [this](const EventArgs&) { reset_last_position(); });
    printer.register_event_handler("gcode:command_error", lbl::GCodeMoveResetLastPosition, [this](const EventArgs&) { reset_last_position(); });
    printer.register_event_handler("extruder:activate_extruder", lbl::GCodeMoveHandleActivateExtruder, [this](const EventArgs&) { handle_activate_extruder(); });
    printer.register_event_handler("homing:home_rails_end", lbl::GCodeMoveHandleHomeRailsEnd, [this](const EventArgs& a) { handle_home_rails_end(a); });
    // register g-code commands. K/extras/gcode_move.py:26-34: the loop of the commands that take the cmd_<name>_help text when the class has one. The table is
    // local because a pointer to a private member cannot be formed at namespace scope (Changes 130).
    struct LoopCommand {
        const char* name;
        const char* owner;
        const char* help;   // null: the Python passes no desc
        void (GCodeMoveImpl::*fn)(ph::gc::GCodeCommand&);
    };
    const LoopCommand kLoopCommands[] = {
        {"G1", lbl::GCodeMoveCmdG1, nullptr, &GCodeMoveImpl::cmd_G1},
        {"G20", lbl::GCodeMoveCmdG20, nullptr, &GCodeMoveImpl::cmd_G20},
        {"G21", lbl::GCodeMoveCmdG21, nullptr, &GCodeMoveImpl::cmd_G21},
        {"M82", lbl::GCodeMoveCmdM82, nullptr, &GCodeMoveImpl::cmd_M82},
        {"M83", lbl::GCodeMoveCmdM83, nullptr, &GCodeMoveImpl::cmd_M83},
        {"G90", lbl::GCodeMoveCmdG90, nullptr, &GCodeMoveImpl::cmd_G90},
        {"G91", lbl::GCodeMoveCmdG91, nullptr, &GCodeMoveImpl::cmd_G91},
        {"G92", lbl::GCodeMoveCmdG92, nullptr, &GCodeMoveImpl::cmd_G92},
        {"M220", lbl::GCodeMoveCmdM220, nullptr, &GCodeMoveImpl::cmd_M220},
        {"M221", lbl::GCodeMoveCmdM221, nullptr, &GCodeMoveImpl::cmd_M221},
        {"SET_GCODE_OFFSET", lbl::GCodeMoveCmdSETGCODEOFFSET, kSetGcodeOffsetHelp, &GCodeMoveImpl::cmd_SET_GCODE_OFFSET},
        {"SAVE_GCODE_STATE", lbl::GCodeMoveCmdSAVEGCODESTATE, kSaveGcodeStateHelp, &GCodeMoveImpl::cmd_SAVE_GCODE_STATE},
        {"RESTORE_GCODE_STATE", lbl::GCodeMoveCmdRESTOREGCODESTATE, kRestoreGcodeStateHelp, &GCodeMoveImpl::cmd_RESTORE_GCODE_STATE},
    };
    // the bound method: the member runs, the handler returns Step::done() (D21)
    const auto bind = [this](void (GCodeMoveImpl::*fn)(ph::gc::GCodeCommand&)) -> ph::gc::Handler {
        return [this, fn](ph::gc::GCodeCommand& g) { (this->*fn)(g); return ph::gc::Step::done(); };
    };
    GCodeDispatch& gcode = printer.gcode();
    for (const LoopCommand& c : kLoopCommands) {
        std::optional<std::string> desc;
        if (c.help) desc = std::string(c.help);
        gcode.register_command(c.name, c.owner, bind(c.fn), false, desc);
    }
    gcode.register_command("G0", lbl::GCodeMoveCmdG1, bind(&GCodeMoveImpl::cmd_G1));
    gcode.register_command("M114", lbl::GCodeMoveCmdM114, bind(&GCodeMoveImpl::cmd_M114), true);
    gcode.register_command("GET_POSITION", lbl::GCodeMoveCmdGETPOSITION, bind(&GCodeMoveImpl::cmd_GET_POSITION), true, std::string(kGetPositionHelp));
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

// K/extras/gcode_move.py:59-69
void GCodeMoveImpl::handle_shutdown() { throw NotPortedError(lbl::GCodeMoveHandleShutdown, 3); }

// K/extras/gcode_move.py:70-73
void GCodeMoveImpl::handle_activate_extruder() { throw NotPortedError(lbl::GCodeMoveHandleActivateExtruder, 3); }

// K/extras/gcode_move.py:74-77
void GCodeMoveImpl::handle_home_rails_end(const EventArgs&) { throw NotPortedError(lbl::GCodeMoveHandleHomeRailsEnd, 3); }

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

// K/extras/gcode_move.py:113-144. Each present parameter is converted as the Python converts it (py_float), in the order X, Y, Z, E, F, and applied at
// once, so a failed conversion (or an invalid speed) leaves the values before it changed; the move goes to the outermost transform (or the toolhead), the
// one object Python binds as move_with_transform and position_with_transform together.
void GCodeMoveImpl::cmd_G1(ph::gc::GCodeCommand& gcmd) {
    const ph::gc::ParamMap& params = gcmd.params();
    const auto parse = [&gcmd](const std::string& text) {
        double v = 0.;
        if (!ph::gc::py_float(text, v)) throw ph::gc::CommandError("Unable to parse move '" + gcmd.commandline() + "'");
        return v;
    };
    const char* const axes[] = {"X", "Y", "Z"};
    for (size_t pos = 0; pos < 3; pos++) {
        const std::string* text = params.find(axes[pos]);
        if (text == nullptr) continue;
        const double v = parse(*text);
        if (!absolute_coord_) {
            // value relative to position of last move
            last_position_.at(pos) += v;
        } else {
            // value relative to base coordinate position
            last_position_.at(pos) = v + base_position_.at(pos);
        }
    }
    if (const std::string* text = params.find("E")) {
        const double v = parse(*text) * extrude_factor_;
        if (!absolute_coord_ || !absolute_extrude_) {
            // value relative to position of last move
            last_position_.at(3) += v;
        } else {
            // value relative to base coordinate position
            last_position_.at(3) = v + base_position_.at(3);
        }
    }
    if (const std::string* text = params.find("F")) {
        const double gcode_speed = parse(*text);
        // a command error, raised past the ValueError handler of the Python (a real NaN compares false and is stored)
        if (gcode_speed <= 0.) throw ph::gc::CommandError("Invalid speed in '" + gcmd.commandline() + "'");
        speed_ = gcode_speed * speed_factor_;
    }
    if (position_source_ == nullptr) throw KcError("GCodeMove.cmd_G1: no move transform and no toolhead (move_with_transform is None)");
    position_source_->move(last_position_, speed_);
}

// K/extras/gcode_move.py:145-147
void GCodeMoveImpl::cmd_G20(ph::gc::GCodeCommand&) { throw ph::gc::CommandError("Machine does not support G20 (inches) command"); }

// K/extras/gcode_move.py:148-150: set units to millimeters, nothing to do
void GCodeMoveImpl::cmd_G21(ph::gc::GCodeCommand&) {}

// K/extras/gcode_move.py:151-153
void GCodeMoveImpl::cmd_M82(ph::gc::GCodeCommand&) { absolute_extrude_ = true; }

// K/extras/gcode_move.py:154-156
void GCodeMoveImpl::cmd_M83(ph::gc::GCodeCommand&) { absolute_extrude_ = false; }

// K/extras/gcode_move.py:157-159
void GCodeMoveImpl::cmd_G90(ph::gc::GCodeCommand&) { absolute_coord_ = true; }

// K/extras/gcode_move.py:160-162
void GCodeMoveImpl::cmd_G91(ph::gc::GCodeCommand&) { absolute_coord_ = false; }

// K/extras/gcode_move.py:163-172: the four offsets are read first (a parse error changes nothing), then each present one sets its axis's base
void GCodeMoveImpl::cmd_G92(ph::gc::GCodeCommand& gcmd) {
    // Set position
    const char* const axes[] = {"X", "Y", "Z", "E"};
    std::optional<double> offsets[4];
    for (size_t i = 0; i < 4; i++) offsets[i] = get_float_opt(gcmd, axes[i]);
    bool all_absent = true;
    for (size_t i = 0; i < 4; i++) {
        if (!offsets[i]) continue;
        all_absent = false;
        double offset = *offsets[i];
        if (i == 3) offset *= extrude_factor_;
        base_position_.at(i) = last_position_.at(i) - offset;
    }
    if (all_absent) base_position_ = last_position_;
}

// K/extras/gcode_move.py:173-176: Get Current Position
void GCodeMoveImpl::cmd_M114(ph::gc::GCodeCommand& gcmd) {
    const std::vector<double> p = get_gcode_position();
    gcmd.respond_raw("X:" + fixed(p.at(0), 3) + " Y:" + fixed(p.at(1), 3) + " Z:" + fixed(p.at(2), 3) + " E:" + fixed(p.at(3), 3));
}

// K/extras/gcode_move.py:177-181: the speed is rescaled through the OLD factor (get_gcode_speed) before the new one is stored
void GCodeMoveImpl::cmd_M220(ph::gc::GCodeCommand& gcmd) {
    // Set speed factor override percentage
    const double value = gcmd.get_float_or("S", 100., {}, {}, 0.) / (60. * 100.);
    speed_ = get_gcode_speed() * value;
    speed_factor_ = value;
}

// K/extras/gcode_move.py:182-188: the E base is moved so that the gcode E position stays, then the new factor is stored
void GCodeMoveImpl::cmd_M221(ph::gc::GCodeCommand& gcmd) {
    // Set extrude factor override percentage
    const double new_extrude_factor = gcmd.get_float_or("S", 100., {}, {}, 0.) / 100.;
    const double last_e_pos = last_position_.at(3);
    const double e_value = (last_e_pos - base_position_.at(3)) / extrude_factor_;
    base_position_.at(3) = last_e_pos - e_value * new_extrude_factor;
    extrude_factor_ = new_extrude_factor;
}

// K/extras/gcode_move.py:189-208: each axis is applied as soon as it is read, so an error in a later axis (or in MOVE or MOVE_SPEED) leaves the earlier ones
// applied; MOVE_SPEED is read after the offsets, and the move goes to the same object as G1's
void GCodeMoveImpl::cmd_SET_GCODE_OFFSET(ph::gc::GCodeCommand& gcmd) {
    const char* const axes[] = {"X", "Y", "Z", "E"};
    double move_delta[4] = {0., 0., 0., 0.};
    for (size_t pos = 0; pos < 4; pos++) {
        std::optional<double> offset = get_float_opt(gcmd, axes[pos]);
        if (!offset) {
            offset = get_float_opt(gcmd, std::string(axes[pos]) + "_ADJUST");
            if (!offset) continue;
            *offset += homing_position_.at(pos);
        }
        const double delta = *offset - homing_position_.at(pos);
        move_delta[pos] = delta;
        base_position_.at(pos) += delta;
        homing_position_.at(pos) = *offset;
    }
    // Move the toolhead the given offset if requested
    if (gcmd.get_int_or("MOVE", 0)) {
        const double speed = gcmd.get_float_or("MOVE_SPEED", speed_, {}, {}, 0.);
        for (size_t pos = 0; pos < 4; pos++) last_position_.at(pos) += move_delta[pos];
        if (position_source_ == nullptr) throw KcError("GCodeMove.cmd_SET_GCODE_OFFSET: no move transform and no toolhead (move_with_transform is None)");
        position_source_->move(last_position_, speed);
    }
}

// K/extras/gcode_move.py:209-220: the name keeps its case; an existing name is replaced
void GCodeMoveImpl::cmd_SAVE_GCODE_STATE(ph::gc::GCodeCommand& gcmd) {
    const std::string state_name = gcmd.get_opt("NAME").value_or("default");
    saved_states_[state_name] = SavedState{absolute_coord_, absolute_extrude_, base_position_, last_position_, homing_position_, speed_, speed_factor_, extrude_factor_};
}

// K/extras/gcode_move.py:221-242: last_position is restored only with MOVE (its XYZ; E keeps its value and base_position[3] absorbs the difference)
void GCodeMoveImpl::cmd_RESTORE_GCODE_STATE(ph::gc::GCodeCommand& gcmd) {
    const std::string state_name = gcmd.get_opt("NAME").value_or("default");
    const auto it = saved_states_.find(state_name);
    if (it == saved_states_.end()) throw ph::gc::CommandError("Unknown g-code state: " + state_name);
    const SavedState& state = it->second;
    // Restore state
    absolute_coord_ = state.absolute_coord;
    absolute_extrude_ = state.absolute_extrude;
    base_position_ = state.base_position;
    homing_position_ = state.homing_position;
    speed_ = state.speed;
    speed_factor_ = state.speed_factor;
    extrude_factor_ = state.extrude_factor;
    // Restore the relative E position
    const double e_diff = last_position_.at(3) - state.last_position.at(3);
    base_position_.at(3) += e_diff;
    // Move the toolhead back if requested
    if (gcmd.get_int_or("MOVE", 0)) {
        const double speed = gcmd.get_float_or("MOVE_SPEED", speed_, {}, {}, 0.);
        for (size_t pos = 0; pos < 3; pos++) last_position_.at(pos) = state.last_position.at(pos);
        if (position_source_ == nullptr) throw KcError("GCodeMove.cmd_RESTORE_GCODE_STATE: no move transform and no toolhead (move_with_transform is None)");
        position_source_->move(last_position_, speed);
    }
}

// K/extras/gcode_move.py:243-274
void GCodeMoveImpl::cmd_GET_POSITION(ph::gc::GCodeCommand&) { throw NotPortedError(lbl::GCodeMoveCmdGETPOSITION, 3); }

// K/extras/gcode_move.py:275-276
ModulePtr gcode_move_load_config(Printer& printer, Config&) { return std::make_shared<GCodeMoveImpl>(printer); }

}  // namespace ph::kc
