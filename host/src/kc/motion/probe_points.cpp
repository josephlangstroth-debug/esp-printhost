// SPDX-License-Identifier: GPL-3.0-only
// ProbePointsHelper, the run phase (contract 4.17, hom): K/extras/probe.py:377, 433-485. NotPortedError stubs of T0.7; hom writes the bodies. See
// probe_points_impl.h.
#include "probe_points_impl.h"
#include <ph/kc/errors.h>

namespace ph::kc {

// K/extras/probe.py:377: the finalize callback (plan 2's constructor stays; msh binds it here)
void ProbePointsHelper::set_finalize_callback(FinalizeFn) { throw NotPortedError("ProbePointsHelper.set_finalize_callback", 3); }

// K/extras/probe.py:433-468
void ProbePointsHelper::start_probe(const ph::gc::GCodeCommand&) { throw NotPortedError("ProbePointsHelper.start_probe", 3); }

}  // namespace ph::kc
