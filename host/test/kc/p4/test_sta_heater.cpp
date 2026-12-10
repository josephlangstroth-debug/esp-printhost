// SPDX-License-Identifier: GPL-3.0-only
// p4sta_heater_* (contract 4.11, 7.3; K/extras/heaters.py 34-36, 139-145; F7 3.1.1 row extruder): the status of a Heater and can_extrude in file mode.
#include "../kctest.h"
#include "sta_testenv.h"
#include "../../../src/kc/io/heater.h"
#include "../../../src/kc/io/heaters.h"
#include <ph/kc/status.h>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4sta_heater_status_keys_and_kinds) {   // heaters.py:139-145; REF/m01 S#0 (F7 3.1.1): temperature, target, power, three reals 0.0 (never ints)
  StaRig r(kStaExtruder); auto h = sta_heater(r, "extruder", "T0"); Heater& base = *h; StatusVal s = base.get_status(0.0);   // through the interface class
  const std::vector<std::string> want = {"temperature", "target", "power"}; KC_CHECK_EQ(s.entries().size(), want.size());
  for (size_t i = 0; i < want.size() && i < s.entries().size(); i++) { KC_CHECK_EQ(s.entries()[i].first, want[i]); CHECK(s.entries()[i].second.kind() == StatusVal::Kind::Float); KC_CHECK_BITS_EQ(s.entries()[i].second.as_real(), 0.0); } }
KC_TEST(p4sta_heater_status_rounds_only_the_temperature) {   // :144 round(smoothed_temp, 2): CPython rounds the exact binary value and ties to even
  StaRig r(kStaExtruder); auto h = sta_heater(r, "extruder", "T0"); struct C { double smoothed; double want; };
  for (C c : {C{2.675, 2.67}, C{0.125, 0.12}, C{215.126, 215.13}}) { h->set_smoothed_and_pwm(c.smoothed, 0.123456); StatusVal s = h->get_status(0.0);   // 2.675 is 2.67499999999999982...; 0.125 is an exact tie
    KC_CHECK_BITS_EQ(s.find("temperature")->as_real(), c.want); KC_CHECK_BITS_EQ(s.find("power")->as_real(), 0.123456); KC_CHECK_BITS_EQ(s.find("target")->as_real(), 0.0); } }
KC_TEST(p4sta_heater_can_extrude_true_in_file_mode) {   // :34-36 `min_extrude_temp <= 0. or is_fileoutput`; kc runs only on a file, min_extrude_temp stays 170.
  StaRig r(kStaExtruder); auto h = sta_heater(r, "extruder", "T0"); Heater& base = *h; CHECK(base.can_extrude()); KC_CHECK_BITS_EQ(h->min_extrude_temp(), 170.0); }
