// SPDX-License-Identifier: GPL-3.0-only
// hom H.4 (contract 4.14, 5.4, D5, D27): make_probe_model, the core side of the probe seam (PC only; no integration): the closed forms of the four families, the
// noise range and determinism, and every line of host/test/kc/vectors/surface.vec (surface.py --vectors) recomputed bit for bit. Unit prefix p4hom_probe_model_.
#include "../kctest.h"
#include "hom_testenv.h"
#include <ph/kc/probe_model.h>
#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

double hm_real(const std::string& s) { return std::strtod(s.c_str(), nullptr); }   // hex real text, as strtod reads it (5.4)

// one line of surface.vec as tokens: t[0] the family, then its parameters in the order of 5.4 (flat a; plane a b c; bowl a b cx cy; noise a b c amp seed,
// the seed a decimal integer), then x, y, z (Changes 15); a line of any other layout throws, so the test fails instead of reading past the tokens
SurfaceSpec hm_spec_from_tokens(const std::vector<std::string>& t) {
  SurfaceSpec s;
  std::size_t want = 0;
  if (!t.empty() && t[0] == "flat") { s.family = SurfaceSpec::Family::Flat; want = 1 + 1 + 3; }
  else if (!t.empty() && t[0] == "plane") { s.family = SurfaceSpec::Family::Plane; want = 1 + 3 + 3; }
  else if (!t.empty() && t[0] == "bowl") { s.family = SurfaceSpec::Family::Bowl; want = 1 + 4 + 3; }
  else if (!t.empty() && t[0] == "noise") { s.family = SurfaceSpec::Family::Noise; want = 1 + 5 + 3; }
  else throw std::runtime_error("surface.vec: unknown family '" + (t.empty() ? std::string() : t[0]) + "'");
  if (t.size() != want) throw std::runtime_error("surface.vec: " + t[0] + " line has " + std::to_string(t.size()) + " tokens, want " + std::to_string(want));
  switch (s.family) {
    case SurfaceSpec::Family::Flat: s.a = hm_real(t[1]); break;
    case SurfaceSpec::Family::Plane: s.a = hm_real(t[1]); s.b = hm_real(t[2]); s.c = hm_real(t[3]); break;
    case SurfaceSpec::Family::Bowl: s.a = hm_real(t[1]); s.b = hm_real(t[2]); s.cx = hm_real(t[3]); s.cy = hm_real(t[4]); break;
    case SurfaceSpec::Family::Noise:
      s.a = hm_real(t[1]); s.b = hm_real(t[2]); s.c = hm_real(t[3]); s.amp = hm_real(t[4]); s.seed = std::strtoull(t[5].c_str(), nullptr, 10); break;
  }
  return s;
}

}  // namespace

KC_TEST(p4hom_probe_model_closed_forms) {   // 5.4: flat z = a; plane (a + b * x) + c * y; bowl a + b * (dx * dx + dy * dy); noise with amp 0 is the plane
  SurfaceSpec f; f.family = SurfaceSpec::Family::Flat; f.a = -5.0; KC_CHECK_BITS_EQ(make_probe_model(f)->z(12.5, 99.0), -5.0);
  SurfaceSpec p; p.family = SurfaceSpec::Family::Plane; p.a = 1.0; p.b = 0.5; p.c = 0.25; KC_CHECK_BITS_EQ(make_probe_model(p)->z(2.0, 4.0), 3.0);   // (1 + 1) + 1
  SurfaceSpec b; b.family = SurfaceSpec::Family::Bowl; b.a = 1.0; b.b = 2.0; b.cx = 1.0; b.cy = 1.0; KC_CHECK_BITS_EQ(make_probe_model(b)->z(3.0, 2.0), 11.0);   // 1 + 2 * (4 + 1)
  SurfaceSpec n = p; n.family = SurfaceSpec::Family::Noise; n.amp = 0.0; n.seed = 12345; KC_CHECK_BITS_EQ(make_probe_model(n)->z(2.0, 4.0), 3.0);
}

KC_TEST(p4hom_probe_model_noise_range_and_determinism) {   // u = double(h >> 11) * 0x1p-52 - 1.0 lies in [-1, 1): |z - plane| <= amp, same bits on every call
  SurfaceSpec n; n.family = SurfaceSpec::Family::Noise; n.amp = 0.5; n.seed = 7; auto m1 = make_probe_model(n); auto m2 = make_probe_model(n); bool varies = false; double first = m1->z(0.0, 0.0);
  for (int i = 0; i < 40; i++) for (int j = 0; j < 25; j++) { double x = i * 5.0, y = j * 8.0, z = m1->z(x, y); CHECK(z >= -0.5 && z < 0.5); KC_CHECK_BITS_EQ(z, m2->z(x, y)); if (z != first) varies = true; }
  CHECK(varies);
}

KC_TEST(p4hom_probe_model_vectors) {   // 5.4: every line of surface.vec (surface.py --vectors, noble sandbox) is recomputed bit for bit
  std::ifstream in(kct::vector_dir() + "/surface.vec"); CHECK(in.good()); std::string line; int n = 0;
  while (std::getline(in, line)) { std::istringstream ls(line); std::vector<std::string> t; std::string w; while (ls >> w) t.push_back(w);
    SurfaceSpec s = hm_spec_from_tokens(t);   // t[0] family, then its parameters in the order of 5.4 (flat a; plane a b c; bowl a b cx cy; noise a b c amp seed with a decimal seed), then x, y, z as hex real text
    double x = std::strtod(t[t.size() - 3].c_str(), nullptr), y = std::strtod(t[t.size() - 2].c_str(), nullptr); KC_CHECK_BITS_EQ(make_probe_model(s)->z(x, y), std::strtod(t.back().c_str(), nullptr)); n++; }
  KC_CHECK_EQ(n, 200);
}
