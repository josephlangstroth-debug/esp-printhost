// SPDX-License-Identifier: GPL-3.0-only
// units/force_move.h (owner N): registry name "force_move", kLabel "ForceMove"; contract 4.17.
#pragma once
#include <string>
#include <ph/kc/module.h>
#include <ph/kc/units/stepper.h>
namespace ph::kc {
class ForceMove : public Module {
public:
    static constexpr const char* kLabel = "ForceMove";
    virtual McuStepper& lookup_stepper(const std::string& name) = 0;                 // ConfigError("Unknown stepper <n>") (force_move.py:56)
};
}  // namespace ph::kc
