// SPDX-License-Identifier: GPL-3.0-only
// make_probe_model (contract 4.14, 5.4, D5, D27; hom; PC only): the probe surface families of the seam. Each formula is written left to right with + - * only,
// exactly as 5.4 (no fused form, no libm; ph_kc_runpc builds with -ffp-contract=off), so it equals surface.py's evaluate bit for bit. See probe_model.h.
#include <ph/kc/probe_model.h>
#include <cstdint>
#include <cstring>
#include <memory>

namespace ph::kc {

namespace {

uint64_t bits(double v) { uint64_t u; std::memcpy(&u, &v, sizeof u); return u; }   // the IEEE-754 binary64 bit pattern of v (5.4)

uint64_t splitmix64(uint64_t v) {   // 5.4, all modulo 2^64
    v += 0x9E3779B97F4A7C15ULL;
    uint64_t z = v;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

class FlatModel final : public ProbeModel {   // z = a
public:
    explicit FlatModel(const SurfaceSpec& s) : a_(s.a) {}
    double z(double, double) const override { return a_; }
private:
    double a_;
};

class PlaneModel final : public ProbeModel {   // z = (a + b * x) + c * y
public:
    explicit PlaneModel(const SurfaceSpec& s) : a_(s.a), b_(s.b), c_(s.c) {}
    double z(double x, double y) const override { return (a_ + b_ * x) + c_ * y; }
private:
    double a_, b_, c_;
};

class BowlModel final : public ProbeModel {   // dx = x - cx; dy = y - cy; z = a + b * (dx * dx + dy * dy)
public:
    explicit BowlModel(const SurfaceSpec& s) : a_(s.a), b_(s.b), cx_(s.cx), cy_(s.cy) {}
    double z(double x, double y) const override {
        const double dx = x - cx_;
        const double dy = y - cy_;
        return a_ + b_ * (dx * dx + dy * dy);
    }
private:
    double a_, b_, cx_, cy_;
};

class NoiseModel final : public ProbeModel {   // z = ((a + b * x) + c * y) + amp * u, u in [-1, 1) from an integer hash of the bits of x and y
public:
    explicit NoiseModel(const SurfaceSpec& s) : a_(s.a), b_(s.b), c_(s.c), amp_(s.amp), seed_(s.seed) {}
    double z(double x, double y) const override {
        const uint64_t h = splitmix64(splitmix64(bits(x) ^ seed_) ^ bits(y));
        const double u = static_cast<double>(h >> 11) * 0x1p-52 - 1.0;   // exact: an integer below 2^53, a power of two, a subtraction of representable values
        return ((a_ + b_ * x) + c_ * y) + amp_ * u;
    }
private:
    double a_, b_, c_, amp_;
    uint64_t seed_;
};

}  // namespace

std::unique_ptr<ProbeModel> make_probe_model(const SurfaceSpec& s) {
    switch (s.family) {
        case SurfaceSpec::Family::Flat: return std::make_unique<FlatModel>(s);
        case SurfaceSpec::Family::Plane: return std::make_unique<PlaneModel>(s);
        case SurfaceSpec::Family::Bowl: return std::make_unique<BowlModel>(s);
        case SurfaceSpec::Family::Noise: return std::make_unique<NoiseModel>(s);
    }
    return nullptr;   // not reached: every Family value is a case above
}

}  // namespace ph::kc
