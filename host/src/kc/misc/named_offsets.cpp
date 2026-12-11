// SPDX-License-Identifier: GPL-3.0-only
// [named_offsets] (R/named_offsets.py:41-140, 253-380; F2c 3.3): the class is declared in named_offsets_impl.h. The constructor reads no option, registers the
// connect and motor-off handlers and the three offset commands; _handle_connect takes over SAVE_GCODE_STATE, RESTORE_GCODE_STATE and GET_POSITION, looks up
// ratos and puts the object into the gcode_move transform chain. The transform, the offset state, the clamp, the motor-off reset and the status are real (B.21);
// every command body, the takeovers, a MOVE and the macro echo are plan 4 shells.
#include "named_offsets_impl.h"
#include "shell.h"
#include "ph/gcode_rt/command.h"
#include "ph/gcode_rt/py_num.h"
#include <ph/kc/errors.h>
#include <ph/kc/gcode_object.h>
#include <ph/kc/labels_misc.h>
#include <ph/kc/pynum.h>

namespace ph::kc {
namespace {

// OFFSETS (R/named_offsets.py:47-65): the names in class order with their reset events
struct OffsetConfig {
    const char* name;
    std::vector<std::string> reset_events;
};
const std::vector<OffsetConfig>& offset_configs() {
    static const std::vector<OffsetConfig> table = {
        {"toolhead_alignment", {"motor_off"}},
        {"idex_mode", {"motor_off"}},
        {"true_zero_correction", {"motor_off"}},
        {"hotend_thermal_expansion", {"motor_off", "end_print"}},
        {"user_probe_z_offset", {}},
    };
    return table;
}
constexpr const char* kResetAllEvent = "reset_all";                 // RESET_ALL_EVENT (:67)
constexpr const char* kCombinedOffsetKey = "combined_offset";       // COMBINED_OFFSET_KEY (:69)
constexpr std::array<double, 4> kZeroOffset{0.0, 0.0, 0.0, 0.0};    // ZERO_OFFSET (:71)

bool is_offset_name(const std::string& name) {
    for (const OffsetConfig& oc : offset_configs())
        if (name == oc.name) return true;
    return false;
}

// RESET_EVENTS (:68): the events of the table plus motor_off, end_print and reset_all, which is exactly those three
bool is_reset_event(const std::string& event) { return event == "motor_off" || event == "end_print" || event == kResetAllEvent; }

// _offset_is_zero (:379-380): isclose(v, 0.0, abs_tol=1e-9) with the default rel_tol, for all four
bool offset_is_zero(const std::array<double, 4>& offset) {
    for (double v : offset)
        if (!pynum::py_isclose(v, 0.0, 1e-09, 1e-09)) return false;
    return true;
}

// str() of a 4-tuple of reals: "(x, y, z, e)" with the repr of each real
std::string tuple_repr(const std::array<double, 4>& t) {
    return "(" + ph::gc::py_float_repr(t[0]) + ", " + ph::gc::py_float_repr(t[1]) + ", " + ph::gc::py_float_repr(t[2]) + ", " + ph::gc::py_float_repr(t[3]) + ")";
}

// name.strip().lower() (:296-297): the names are ASCII, so only ASCII letters are lowered
std::string offset_name_key(const std::string& name) {
    std::string out(ph::gc::py_strip(name));
    for (char& ch : out)
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    return out;
}

}  // namespace

NamedOffsetManager::NamedOffsetManager(Printer& printer, Config& config) : printer_(printer), name_(config.get_name()) {
    printer.register_event_handler("klippy:connect", lbl::NamedOffsetManagerHandleConnect, [this](const EventArgs&) { handle_connect(); });
    printer.register_event_handler("stepper_enable:motor_off", lbl::NamedOffsetManagerHandleMotorOff, [this](const EventArgs&) { handle_motor_off(); });
    GCodeDispatch& gcode = printer.gcode();
    gcode.register_command("GET_NAMED_OFFSETS", lbl::NamedOffsetManagerCmdGETNAMEDOFFSETS, shell_handler(lbl::NamedOffsetManagerCmdGETNAMEDOFFSETS, 4), false,
                           "Report information about named offsets");
    gcode.register_command("SET_NAMED_OFFSET", lbl::NamedOffsetManagerCmdSETNAMEDOFFSET, shell_handler(lbl::NamedOffsetManagerCmdSETNAMEDOFFSET, 4), false,
                           "Set a named offset.");
    gcode.register_command("RESET_NAMED_OFFSET", lbl::NamedOffsetManagerCmdRESETNAMEDOFFSET, shell_handler(lbl::NamedOffsetManagerCmdRESETNAMEDOFFSET, 4),
                           false,
                           "Reset a named offset, or one or more offsets by signalling an event. This is equivalent to setting all components of the offset to zero.");
}

// gcode_move transform compliance (R/named_offsets.py:347-353): the next transform's position without the combined offset
std::vector<double> NamedOffsetManager::get_position() {
    if (!next_transform_) throw KcError("NamedOffsetManager.get_position: no next transform");
    const std::array<double, 4> offset = combined_offset_;
    std::vector<double> pos = next_transform_->get_position();
    for (size_t i = 0; i < 4 && i < pos.size(); i++) pos[i] -= offset[i];
    return pos;
}

// R/named_offsets.py:355-361: the combined offset added, then the next transform's move
void NamedOffsetManager::move(const std::vector<double>& newpos, double speed) {
    if (!next_transform_) throw KcError("NamedOffsetManager.move: no next transform");
    const std::array<double, 4> offset = combined_offset_;
    std::vector<double> pos = newpos;
    for (size_t i = 0; i < 4 && i < pos.size(); i++) pos[i] += offset[i];
    next_transform_->move(pos, speed);
}

// R/named_offsets.py:122-123
void NamedOffsetManager::bind(std::shared_ptr<GCodeMove> gm) {
    gcode_move_ = std::move(gm);
    next_transform_ = gcode_move_->set_move_transform(this, true);
}

// R/named_offsets.py:292-319 with x, y, z and e given (no *_adjust)
void NamedOffsetManager::set_offset(const std::string& name_in, const std::array<double, 4>& offset, bool move) {
    const std::string name = offset_name_key(name_in);
    if (!is_offset_name(name)) throw CommandError("Offset name '" + name + "' is not recognized.");
    auto it = offsets_.begin();
    while (it != offsets_.end() && it->first != name) ++it;
    if (offset_is_zero(offset)) {
        debug_echo("set", name + " -> zero");
        if (it != offsets_.end()) offsets_.erase(it);
    } else {
        debug_echo("set", name + " -> " + tuple_repr(offset));
        if (it != offsets_.end()) it->second = offset;   // a dict keeps the key's place
        else offsets_.emplace_back(name, offset);
    }
    offset_changed(move, std::nullopt);
}

// R/named_offsets.py:321-328
void NamedOffsetManager::reset(const std::string& name, bool move) {
    if (!is_offset_name(name)) throw CommandError("Offset name '" + name + "' is not recognized.");
    for (auto it = offsets_.begin(); it != offsets_.end(); ++it) {
        if (it->first != name) continue;
        debug_echo("reset", name + " -> zero");
        offsets_.erase(it);
        offset_changed(move, std::nullopt);
        return;
    }
}

// R/named_offsets.py:330-342: the table in class order; reset_all removes every entry
void NamedOffsetManager::reset_on_event(const std::string& event, bool move) {
    if (!is_reset_event(event)) throw CommandError("Event '" + event + "' is not recognized.");
    bool changed = false;
    for (const OffsetConfig& oc : offset_configs()) {
        bool listed = event == kResetAllEvent;
        for (const std::string& e : oc.reset_events) listed = listed || e == event;
        if (!listed) continue;
        for (auto it = offsets_.begin(); it != offsets_.end(); ++it) {
            if (it->first != oc.name) continue;
            debug_echo("reset_on_event", event + ": " + oc.name + " -> zero");
            offsets_.erase(it);
            changed = true;
            break;
        }
    }
    if (changed) offset_changed(move, std::nullopt);
}

// R/named_offsets.py:253-289
void NamedOffsetManager::offset_changed(bool move, std::optional<double> move_speed) {
    (void)move_speed;   // only the MOVE branch, a plan 4 shell, reads it
    const std::array<double, 4> previous_offset = combined_offset_;
    std::array<double, 4> new_combined_offset{0.0, 0.0, 0.0, 0.0};
    for (const auto& entry : offsets_)
        for (size_t i = 0; i < 4; i++) new_combined_offset[i] += entry.second[i];
    combined_offset_ = new_combined_offset;
    if (offset_is_zero(combined_offset_)) combined_offset_ = kZeroOffset;   // clamp to exact zero
    update_status();
    std::array<double, 4> offset_delta{0.0, 0.0, 0.0, 0.0};
    for (size_t i = 0; i < 4; i++) offset_delta[i] = combined_offset_[i] - previous_offset[i];
    if (offset_delta[0] == 0.0 && offset_delta[1] == 0.0 && offset_delta[2] == 0.0 && offset_delta[3] == 0.0) return;   // offset_delta == ZERO_OFFSET
    gcode_move_->reset_last_position();
    if (move) throw NotPortedError("NamedOffsetManager._offset_changed: MOVE", 4);
}

// R/named_offsets.py:125-126
void NamedOffsetManager::handle_motor_off() { reset_on_event("motor_off"); }

// R/named_offsets.py:366-369
void NamedOffsetManager::update_status() {
    StatusVal status = StatusVal::dict();
    for (const OffsetConfig& oc : offset_configs()) {
        std::array<double, 4> o = kZeroOffset;
        for (const auto& entry : offsets_)
            if (entry.first == oc.name) o = entry.second;
        status.set(oc.name, StatusVal::coord(o[0], o[1], o[2], o[3]));
    }
    status.set(kCombinedOffsetKey, StatusVal::coord(combined_offset_[0], combined_offset_[1], combined_offset_[2], combined_offset_[3]));
    status_ = std::move(status);
}

// R/named_offsets.py:371-374
StatusVal NamedOffsetManager::get_status(double) {
    if (!status_) update_status();
    return *status_;
}

// R/named_offsets.py:112-113: ratos.debug_echo runs a macro script
void NamedOffsetManager::debug_echo(const std::string&, const std::string&) { throw NotPortedError("NamedOffsetManager._debug_echo", 4); }

// R/named_offsets.py:115-123
void NamedOffsetManager::handle_connect() {
    original_save_gcode_state_ = override_command("SAVE_GCODE_STATE", lbl::NamedOffsetManagerCmdSAVEGCODESTATE, false);
    original_restore_gcode_state_ = override_command("RESTORE_GCODE_STATE", lbl::NamedOffsetManagerCmdRESTOREGCODESTATE, false);
    original_get_position_ = override_command("GET_POSITION", lbl::NamedOffsetManagerCmdGETPOSITION, true);
    ratos_ = printer_.lookup_object("ratos");
    bind(printer_.lookup_as<GCodeMove>("gcode_move"));
}

// R/named_offsets.py:128-140. The base test is registry().find while the registry is not ready (connect runs before ready): the base table holds the
// commands registered with when_not_ready, as base_gcode_handlers does.
std::optional<ph::gc::Entry> NamedOffsetManager::override_command(const std::string& cmd, const char* owner, bool when_not_ready) {
    GCodeDispatch& gcode = printer_.gcode();
    const bool is_base = gcode.registry().find(cmd) != nullptr;
    if (is_base != when_not_ready)
        throw ConfigError(cmd + " is " + (is_base ? "" : "not ") + "a base (aka 'when-not-ready') gcode handler, this is not expected. " + name_ + " cannot be enabled.");
    std::optional<ph::gc::Entry> original = gcode.take_command(cmd);
    if (!original) throw ConfigError(cmd + " command is not registered, " + name_ + " cannot be enabled.");
    gcode.register_command(cmd, owner, shell_handler(owner, 4), when_not_ready, original->help);
    return original;
}

ModulePtr make_named_offsets(Printer& printer, Config& config) { return std::make_shared<NamedOffsetManager>(printer, config); }

}  // namespace ph::kc
