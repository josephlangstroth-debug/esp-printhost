// SPDX-License-Identifier: GPL-3.0-only
// NamedOffsetManager (R/named_offsets.py:41-140, 253-380; F2c 3.3; contract 3.5, Changes 49, 50): the class of [named_offsets], private to host/src/kc/misc.
// The constructor reads no option, registers the connect and motor-off handlers and the three offset commands; _handle_connect takes over SAVE_GCODE_STATE,
// RESTORE_GCODE_STATE and GET_POSITION, looks up ratos and puts the object into the gcode_move transform chain (bind). The transform (get_position, move), the
// offset state (set_offset, reset, reset_on_event, offset_changed with its clamp), the motor-off handler and get_status are ported (B.21); the three commands,
// the takeovers, offset_changed with move and debug_echo (it runs a macro) are plan 4 shells. Tests reach the class through this header.
#pragma once
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "ph/gcode_rt/registry.h"
#include <ph/kc/config.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/status.h>
#include <ph/kc/units/gcode_move.h>

namespace ph::kc {

class NamedOffsetManager : public Module, public MoveTransform {
public:
    NamedOffsetManager(Printer& printer, Config& config);
    NamedOffsetManager(const NamedOffsetManager&) = delete;                 // the handlers hold `this`, and gcode_move holds it as a transform
    NamedOffsetManager& operator=(const NamedOffsetManager&) = delete;
    const char* class_label() const override { return "NamedOffsetManager"; }
    bool has_get_status() const override { return true; }

    // gcode_move transform compliance (R/named_offsets.py:347-361)
    std::vector<double> get_position() override;                            // the next transform's position minus the combined offset
    void move(const std::vector<double>& newpos, double speed) override;    // newpos plus the combined offset, then the next transform's move

    // the last two lines of _handle_connect (R/named_offsets.py:122-123): keep gcode_move, set_move_transform(this, force=True)
    void bind(std::shared_ptr<GCodeMove> gm);
    // the effect of set() (R/named_offsets.py:292-319) with all four components given: a zero offset pops the entry, any other is stored
    void set_offset(const std::string& name, const std::array<double, 4>& offset, bool move = false);
    void reset(const std::string& name, bool move = false);                 // :321-328
    void reset_on_event(const std::string& event, bool move = false);       // :330-342
    // :253-289: the left-to-right sum over the entries in insertion order, clamped to ZERO_OFFSET, the status rebuilt; an exact-zero delta returns before
    // reset_last_position; move is a plan 4 shell (units/gcode_move.h has neither last_position nor move_with_transform)
    void offset_changed(bool move = false, std::optional<double> move_speed = std::nullopt);
    void handle_motor_off();                                                // :125-126: reset_on_event("motor_off")
    StatusVal get_status(double eventtime) override;                        // :366-374: the five names in class order, then combined_offset, each a Coord
    // :112-113: ratos.debug_echo runs a macro script, so the default is a plan 4 shell; tests override it
    virtual void debug_echo(const std::string& prefix, const std::string& msg);

private:
    void handle_connect();                                                  // :115-123
    std::optional<ph::gc::Entry> override_command(const std::string& cmd, const char* owner, bool when_not_ready);   // :128-140
    void update_status();                                                   // :366-369

    Printer& printer_;
    std::string name_;
    std::shared_ptr<GCodeMove> gcode_move_;
    ModulePtr ratos_;
    MoveTransform* next_transform_ = nullptr;
    std::vector<std::pair<std::string, std::array<double, 4>>> offsets_;    // self.offsets: name -> (X, Y, Z, E), Python dict insertion order
    std::array<double, 4> combined_offset_{0.0, 0.0, 0.0, 0.0};             // ZERO_OFFSET until an offset is set
    std::optional<StatusVal> status_;                                       // self.status: None until the first get_status or change
    std::optional<ph::gc::Entry> original_save_gcode_state_, original_restore_gcode_state_, original_get_position_;   // the handlers the commands took over
};

}  // namespace ph::kc
