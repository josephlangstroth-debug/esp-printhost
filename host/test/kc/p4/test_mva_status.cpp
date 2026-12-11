// SPDX-License-Identifier: GPL-3.0-only
// mva MA.5 (contract 4.1, 4.2, 4.17 and Changes 28): ToolHead.get_status (K/toolhead.py:569-582) through the public helper status_with, which appends the
// toolhead's own nine keys to a given kinematics status (CartKinematics::get_status is mvk's; the full get_status is first run in MA.13). Unit prefix
// p4mva_status_.
#include "../kctest.h"
#include "mva_testenv.h"
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include <ph/kc/status.h>

using namespace ph::kc;

KC_TEST(p4mva_status_with_keys_kinds_and_values) {   // toolhead.py:569-582; the key order of REF/m01 S line 1 (F2 16, F1 5.8): homed_axes, axis_minimum, axis_maximum first (kinematics), then nine
  MvFixture f(kMvCfg, true); auto th = f.th(); MvExtruder ex; ex.name = "extruder"; th->set_extruder(ex, 0.);
  StatusVal kin = StatusVal::dict(); kin.set("homed_axes", StatusVal::str("")).set("axis_minimum", StatusVal::coord(0, 0, -5, 0)).set("axis_maximum", StatusVal::coord(180, 180, 180, 0));
  StatusVal st = th->status_with(kin, 0.0); std::vector<std::string> keys; for (const auto& e : st.entries()) keys.push_back(e.first);
  KC_CHECK_EQ(keys, (std::vector<std::string>{"homed_axes", "axis_minimum", "axis_maximum", "print_time", "stalls", "estimated_print_time", "extruder", "position", "max_velocity", "max_accel", "minimum_cruise_ratio", "square_corner_velocity"}));
  CHECK(st.find("print_time")->kind() == StatusVal::Kind::Float); CHECK(st.find("stalls")->kind() == StatusVal::Kind::Int); KC_CHECK_EQ(st.find("stalls")->as_int(), (int64_t)0);
  CHECK(st.find("estimated_print_time")->kind() == StatusVal::Kind::Float); KC_CHECK_EQ(st.find("extruder")->as_str(), std::string("extruder")); CHECK(st.find("position")->is_coord());
  KC_CHECK_BITS_EQ(st.find("max_velocity")->as_real(), 200.0); KC_CHECK_BITS_EQ(st.find("max_accel")->as_real(), 3000.0); KC_CHECK_BITS_EQ(st.find("minimum_cruise_ratio")->as_real(), 0.5); KC_CHECK_BITS_EQ(st.find("square_corner_velocity")->as_real(), 5.0); }
KC_TEST(p4mva_status_with_follows_state) {   // print_time and position are read at the call
  MvFixture f(kMvCfg, true); auto th = f.th(); MvExtruder ex; th->set_extruder(ex, 2.5); th->dwell(0.5);
  StatusVal st = th->status_with(StatusVal::dict(), 0.0); CHECK(std::fabs(st.find("print_time")->as_real() - 0.75) < 1e-9); KC_CHECK_BITS_EQ(st.find("position")->items()[3].as_real(), 2.5); }
