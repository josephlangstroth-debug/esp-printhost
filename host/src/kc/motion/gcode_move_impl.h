// SPDX-License-Identifier: GPL-3.0-only
// GCodeMoveImpl (contract 4.17, N.7): extras/gcode_move.py:9-111. The constructor, set_move_transform, handle_ready and reset_last_position run in the config
// phase and are real; _handle_shutdown, the callers of reset_last_position that fire after the cut and the sixteen command bodies are shells (D2). Private to
// host/src/kc/motion; tests reach it through this header, so every accessor a test names is public here.
#pragma once
#include <map>
#include <string>
#include <vector>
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

// the table row's load_config (K/extras/gcode_move.py:275-276)
ModulePtr gcode_move_load_config(Printer& printer, Config& config);

}  // namespace ph::kc
