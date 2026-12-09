// SPDX-License-Identifier: GPL-3.0-only
// run_scenario (contract 4.6, D17, D22; run; PC only): the run mode of kc_run. A NotPortedError stub of T0.7; run writes it. See run.h.
#include <ph/kc/run.h>
#include <ph/kc/errors.h>

namespace ph::kc {

int run_scenario(const RunOptions&, HostEnv&, const FactoryTable&, RunReport&) { throw NotPortedError("run_scenario", 3); }

}  // namespace ph::kc
