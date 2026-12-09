// SPDX-License-Identifier: GPL-3.0-only
// make_probe_model (contract 4.14, D5, D27; hom; PC only): the probe surface families of the seam (5.4). A NotPortedError stub of T0.7; hom writes them.
// See probe_model.h.
#include <ph/kc/probe_model.h>
#include <ph/kc/errors.h>
#include <memory>

namespace ph::kc {

std::unique_ptr<ProbeModel> make_probe_model(const SurfaceSpec&) { throw NotPortedError("make_probe_model", 3); }

}  // namespace ph::kc
