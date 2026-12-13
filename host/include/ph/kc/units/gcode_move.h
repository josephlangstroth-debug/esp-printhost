// SPDX-License-Identifier: GPL-3.0-only
// units/gcode_move.h (owner N): registry name "gcode_move", kLabel "GCodeMove"; contract 4.17.
#pragma once
#include <vector>
#include <ph/kc/module.h>
namespace ph::kc {
class MoveTransform {                    // gcode_move's move_transform protocol
public:
    virtual ~MoveTransform() = default;
    virtual std::vector<double> get_position() = 0;
    virtual void move(const std::vector<double>& newpos, double speed) = 0;
};
class GCodeMove : public Module {
public:
    static constexpr const char* kLabel = "GCodeMove";
    // gcode_move.py:78-88: returns the previous transform; ConfigError("G-Code move transform already specified") when one exists and !force
    virtual MoveTransform* set_move_transform(MoveTransform* transform, bool force = false) = 0;
    virtual void reset_last_position() = 0;
};
}  // namespace ph::kc
