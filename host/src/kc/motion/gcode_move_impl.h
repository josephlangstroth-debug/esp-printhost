// SPDX-License-Identifier: GPL-3.0-only
// GCodeMoveImpl (contract 4.17, N.7): extras/gcode_move.py:9-276. The constructor, set_move_transform, handle_ready and reset_last_position run in the config
// phase and are real; every event handler and command body is a private member registered by the constructor (Changes 37, 130); since GM.10 none is a
// shell. apply_home_rails_end is the body of handle_home_rails_end after the Homing object, public for tests. Private to host/src/kc/motion;
// tests reach it through this header, so every accessor a test names is public here.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include "ph/gcode_rt/command.h"
#include <ph/kc/events.h>
#include <ph/kc/module.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/gcode_move.h>

namespace ph::kc {

class GCodeMoveImpl : public GCodeMove {
public:
    // seven event handlers, then the sixteen commands (gcode_move.py:9-38), then the state of gcode_move.py:39-51
    explicit GCodeMoveImpl(Printer& printer);
    const char* class_label() const override { return kLabel; }
    bool has_get_status() const override { return true; }
    StatusVal get_status(double eventtime) override;   // gcode_move.py:97-108
    // klippy:ready (gcode_move.py:52-58): is_printer_ready first; with no transform the position comes from the toolhead (a missing toolhead is a ConfigError)
    void handle_ready();
    MoveTransform* set_move_transform(MoveTransform* transform, bool force = false) override;   // gcode_move.py:78-88
    void reset_last_position() override;                                                         // gcode_move.py:109-111: does nothing while not ready
    std::vector<double> last_position() const { return last_position_; }
    MoveTransform* move_transform() const { return move_transform_; }
    // homing:home_rails_end after the Homing object (gcode_move.py:74-77): reset_last_position, then each homed axis takes its homing position as its base
    void apply_home_rails_end(const std::vector<int>& axes);

private:
    // the dictionary of gcode_move.py:212-220 (SAVE_GCODE_STATE); filled by plan 3
    struct SavedState {
        bool absolute_coord;
        bool absolute_extrude;
        std::vector<double> base_position;
        std::vector<double> last_position;
        std::vector<double> homing_position;
        double speed;
        double speed_factor;
        double extrude_factor;
    };

    // the event handlers (gcode_move.py:59-77); klippy:ready is handle_ready, the three reset_last_position events call reset_last_position
    void handle_shutdown();                              // :59-69
    void handle_activate_extruder();                     // :70-73
    void handle_home_rails_end(const EventArgs& args);   // :74-77: object = the Homing*, object2 = the rails vector (contract 4.10, Changes 106)

    // the command bodies (gcode_move.py:113-274); G0 shares cmd_G1
    void cmd_G1(ph::gc::GCodeCommand& gcmd);                    // :113-144
    void cmd_G20(ph::gc::GCodeCommand& gcmd);                   // :145-147
    void cmd_G21(ph::gc::GCodeCommand& gcmd);                   // :148-150
    void cmd_M82(ph::gc::GCodeCommand& gcmd);                   // :151-153
    void cmd_M83(ph::gc::GCodeCommand& gcmd);                   // :154-156
    void cmd_G90(ph::gc::GCodeCommand& gcmd);                   // :157-159
    void cmd_G91(ph::gc::GCodeCommand& gcmd);                   // :160-162
    void cmd_G92(ph::gc::GCodeCommand& gcmd);                   // :163-172
    void cmd_M114(ph::gc::GCodeCommand& gcmd);                  // :173-176
    void cmd_M220(ph::gc::GCodeCommand& gcmd);                  // :177-181
    void cmd_M221(ph::gc::GCodeCommand& gcmd);                  // :182-188
    void cmd_SET_GCODE_OFFSET(ph::gc::GCodeCommand& gcmd);      // :189-208
    void cmd_SAVE_GCODE_STATE(ph::gc::GCodeCommand& gcmd);      // :209-220
    void cmd_RESTORE_GCODE_STATE(ph::gc::GCodeCommand& gcmd);   // :221-242
    void cmd_GET_POSITION(ph::gc::GCodeCommand& gcmd);          // :243-274

    std::vector<double> get_gcode_position() const;   // gcode_move.py:89-92
    double get_gcode_speed() const;                   // :93-94
    double get_gcode_speed_override() const;          // :95-96

    Printer& printer_;
    bool is_printer_ready_ = false;
    bool absolute_coord_ = true;
    bool absolute_extrude_ = true;
    std::vector<double> base_position_{0., 0., 0., 0.};
    std::vector<double> last_position_{0., 0., 0., 0.};
    std::vector<double> homing_position_{0., 0., 0., 0.};
    double speed_ = 25.;
    double speed_factor_ = 1. / 60.;   // K/extras/gcode_move.py:46: one correctly rounded division, no libm
    double extrude_factor_ = 1.;
    std::map<std::string, SavedState> saved_states_;
    MoveTransform* move_transform_ = nullptr;
    MoveTransform* position_source_ = nullptr;   // Python's position_with_transform: null is the lambda that gives [0., 0., 0., 0.]
};

// The values GET_POSITION prints (K/extras/gcode_move.py:249-265), in its order: the stepper names with get_mcu_position and get_commanded_position, the
// kinematic position calc_position gives, the toolhead position, then last_position, base_position and homing_position (Changes 37).
struct PositionReport {
    std::vector<std::string> names;
    std::vector<int64_t> mcu_pos;
    std::vector<double> commanded, kin_xyz, toolhead_pos, gcode_pos, base_pos, homing_pos;
};

// The text of K/extras/gcode_move.py:251-273: seven lines joined by "\n" (no trailing newline); each line pairs its labels with its values as zip does (it
// stops at the shorter), the integers as "%d" and the reals as "%.6f"; the homing line takes the letters XYZ only.
std::string format_get_position(const PositionReport& report);

// the table row's load_config (K/extras/gcode_move.py:275-276)
ModulePtr gcode_move_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
