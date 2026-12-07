// SPDX-License-Identifier: GPL-3.0-only
// The motion track's rows and hooks of the factory table (contract 4.3, D3). The skeleton lands the empty body; the motion track fills it.
#include "force_move_impl.h"
#include "stepper_enable_impl.h"
#include <ph/kc/module.h>

namespace ph::kc {

void register_motion_factories(FactoryTable& t) {
    t.add({"force_move", UnitStatus::Implemented, force_move_load_config, nullptr, "ForceMove"});
    t.add({"stepper_enable", UnitStatus::Implemented, stepper_enable_load_config, nullptr, "PrinterStepperEnable"});
}

}  // namespace ph::kc
