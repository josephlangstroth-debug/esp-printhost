// SPDX-License-Identifier: GPL-3.0-only
// full_factory_table() (contract 4.3): the five per-track functions, in the order core, mcu, motion, io, misc, once. Frozen at the base merge.
#include <ph/kc/module.h>

namespace ph::kc {

const FactoryTable& full_factory_table() {
    static const FactoryTable table = [] {
        FactoryTable t;
        register_core_factories(t);
        register_mcu_factories(t);
        register_motion_factories(t);
        register_io_factories(t);
        register_misc_factories(t);
        return t;
    }();
    return table;
}

}  // namespace ph::kc
