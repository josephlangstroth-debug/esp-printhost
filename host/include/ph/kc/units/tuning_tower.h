// SPDX-License-Identifier: GPL-3.0-only
// units/tuning_tower.h (new in plan 3, owner sta): registry name "tuning_tower", kLabel "TuningTower" (contract 4.11). A new class of plan 3: its function is
// pure; the plan 2 unit of host/src/kc/misc/tuning_tower.cpp derives from it and answers false until plan 4.
#pragma once
#include <ph/kc/module.h>
namespace ph::kc {
class TuningTower : public Module { public: static constexpr const char* kLabel = "TuningTower"; virtual bool is_active() const = 0; };   // tuning_tower.py:102-103; false until plan 4
}  // namespace ph::kc
