// SPDX-License-Identifier: GPL-3.0-only
// The probe seam, core side (contract 4.14, D5, D27; hom). PC only: StartArgs::probe_model is never set in the ESP image; make_probe_model is defined in
// host/src/kc/run/probe_model.cpp (ph_kc_runpc).
#pragma once
#include <cstdint>
#include <memory>
namespace ph::kc {
struct SurfaceSpec {                                         // 5.4: the scenario key probe_surface
    enum class Family { Flat, Plane, Bowl, Noise };
    Family family = Family::Flat;
    double a = 0., b = 0., c = 0., cx = 0., cy = 0., amp = 0.;
    uint64_t seed = 0;
};
class ProbeModel {                                           // PC only: StartArgs::probe_model is never set in the ESP image
public:
    virtual ~ProbeModel() = default;
    virtual double z(double x, double y) const = 0;          // the toolhead z at which the probe triggers at the nozzle position (x, y)
};
std::unique_ptr<ProbeModel> make_probe_model(const SurfaceSpec& s);   // defined in src/kc/run/probe_model.cpp (ph_kc_runpc)
}  // namespace ph::kc
