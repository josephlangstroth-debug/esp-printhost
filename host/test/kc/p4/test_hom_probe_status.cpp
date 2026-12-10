// SPDX-License-Identifier: GPL-3.0-only
// hom H.2 (contract 4.2, D31): PrinterProbe::get_status (K/extras/probe.py:65-68, 574-575), PrinterProbe::get_offsets (:366-372, 572-573) and
// calc_probe_z_average (:17-30), on bare_probe. Unit prefixes p4hom_probe_, p4hom_calc_probe_z_average_. Lists of reals are compared through hm_hex.
#include "../kctest.h"
#include "hom_testenv.h"
#include "../../../src/kc/motion/probe_impl.h"
#include <ph/kc/module.h>
#include <ph/kc/status.h>
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

// each real as its hex text (%a: exact, -0.0 differs from 0.0), so KC_CHECK_EQ compares the lists bit for bit and prints both (kctest.h shows no list of reals)
std::vector<std::string> hm_hex(const std::vector<double>& v) {
  std::vector<std::string> out;
  for (double d : v) { char b[64]; std::snprintf(b, sizeof b, "%a", d); out.push_back(b); }
  return out;
}

}  // namespace

KC_TEST(p4hom_probe_get_status_keys_and_values) {   // probe.py:65-68; contract 4.2; F3 5.2 (S: "name":"probe","last_query":false,"last_z_result":{"f":..})
  HmRig r(hm_probe_cfg()); auto p = r.load<PrinterProbe>("probe"); StatusVal s = p->get_status(0.0); std::vector<std::string> k; for (const auto& e : s.entries()) k.push_back(e.first);
  KC_CHECK_EQ(k, (std::vector<std::string>{"name", "last_query", "last_z_result"})); KC_CHECK_EQ(s.find("name")->as_str(), std::string("probe"));
  CHECK(s.find("last_query")->kind() == StatusVal::Kind::Bool && !s.find("last_query")->as_bool());
  CHECK(s.find("last_z_result")->kind() == StatusVal::Kind::Float); KC_CHECK_BITS_EQ(s.find("last_z_result")->as_real(), 0.0);
  KC_CHECK_EQ(hm_hex(p->get_offsets()), hm_hex({-20.0, -10.0, 1.5}));   // probe.py:366-372, 573-574; contract 6.1
  p->cmd_helper().last_state = StatusVal::integer(0); p->cmd_helper().last_z_result = -5.0; StatusVal t = p->get_status(0.0);   // F3 0.10, 5.1: file mode makes last_query the Int 0
  CHECK(t.find("last_query")->kind() == StatusVal::Kind::Int); KC_CHECK_BITS_EQ(t.find("last_z_result")->as_real(), -5.0);   // -0x1.4000000000000p+2
}

KC_TEST(p4hom_probe_get_status_is_the_registry_provider) { HmRig r(hm_probe_cfg()); ModulePtr m = r.f.printer->lookup_object("probe"); CHECK(m->has_get_status()); KC_CHECK_EQ(m->get_status(0.0).entries().size(), (size_t)3); }

KC_TEST(p4hom_calc_probe_z_average_mean) {   // probe.py:17-22: sum of the column divided by the count, for the three coordinates, x and y too
  std::vector<double> a = calc_probe_z_average({{1., 2., 3.}, {3., 4., 5.}, {5., 12., 10.}}); KC_CHECK_EQ(hm_hex(a), hm_hex({3.0, 6.0, 6.0}));
}

KC_TEST(p4hom_calc_probe_z_average_median) {   // :24-30: stable sort by z; odd count: the middle element itself; even count: the mean of the two middle elements
  KC_CHECK_EQ(hm_hex(calc_probe_z_average({{0., 0., 9.}, {1., 1., 1.}, {2., 2., 4.}}, "median")), hm_hex({2.0, 2.0, 4.0}));
  KC_CHECK_EQ(hm_hex(calc_probe_z_average({{0., 0., 9.}, {1., 1., 1.}, {2., 2., 4.}, {4., 6., 2.}}, "median")), hm_hex({3.0, 4.0, 3.0}));   // sorted z 1, 2, 4, 9: the pair (4,6,2) and (2,2,4)
}
