// SPDX-License-Identifier: GPL-3.0-only
// hom H.1 (contract 4.1, 4.2, 4.3): the two status bodies of the A-set, QueryEndstops::get_status (K/extras/query_endstops.py:22-23) and
// ManualProbe::get_status (K/extras/manual_probe.py:53-61), on the bare config. Unit prefixes p4hom_query_endstops_, p4hom_manual_probe_, p4hom_status_.
#include "../kctest.h"
#include "hom_testenv.h"
#include "../../../src/kc/motion/manual_probe_impl.h"
#include "../../../src/kc/motion/query_endstops_impl.h"
#include <ph/kc/module.h>
#include <ph/kc/status.h>
#include <cstddef>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4hom_query_endstops_status_empty_dict) {   // query_endstops.py:22-23; F3 4: last_query is {} until the first query
  HmRig r(kHmBare); auto qe = r.load<QueryEndstops>("query_endstops"); StatusVal s = qe->get_status(0.0);
  KC_CHECK_EQ(s.entries().size(), (size_t)1); KC_CHECK_EQ(s.entries()[0].first, std::string("last_query"));
  CHECK(s.find("last_query")->kind() == StatusVal::Kind::Dict); KC_CHECK_EQ(s.find("last_query")->entries().size(), (size_t)0);
}

KC_TEST(p4hom_manual_probe_status_keys_and_kinds) {   // manual_probe.py:54-61 reset_status; contract 4.2: a constant Dict
  HmRig r(kHmBare); auto mp = r.load<ManualProbe>("manual_probe"); StatusVal s = mp->get_status(0.0); std::vector<std::string> k; for (const auto& e : s.entries()) k.push_back(e.first);
  KC_CHECK_EQ(k, (std::vector<std::string>{"is_active", "z_position", "z_position_lower", "z_position_upper"}));
  CHECK(s.find("is_active")->kind() == StatusVal::Kind::Bool && !s.find("is_active")->as_bool());
  for (const char* n : {"z_position", "z_position_lower", "z_position_upper"}) CHECK(s.find(n)->kind() == StatusVal::Kind::None);
}

KC_TEST(p4hom_status_bodies_are_not_shells) {   // the S writer calls get_status on every object with has_get_status (contract 4.3)
  HmRig r(kHmBare); for (const char* n : {"query_endstops", "manual_probe"}) { ModulePtr m = r.f.printer->lookup_object(n); CHECK(m->has_get_status()); m->get_status(0.0); }
}
