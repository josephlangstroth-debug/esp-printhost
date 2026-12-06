// SPDX-License-Identifier: GPL-3.0-only
// run_config_phase (contract 4.14): the skeleton's minimal body so that ph_kc_runpc and kc_run link; the core track writes the real one.
#include <ph/kc/run.h>

namespace ph::kc {

int run_config_phase(const RunOptions&, HostEnv&, const FactoryTable&, RunReport&) { return 2; }

}  // namespace ph::kc
