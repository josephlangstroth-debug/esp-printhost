// SPDX-License-Identifier: GPL-3.0-only
// Plan 3 U.2 (contract 4.2, 4.12): McuModel::get_status over the SKR2 dictionary (mcu.py:602, 821-823, 1001-1002); the key order and values are those of
// REF/m01/s.jsonl line 1 (F7 3.1.1, row mcu).
#include "../kctest.h"
#include "mcu_testenv.h"
#include <ph/kc/status.h>
#include <cstddef>
#include <cstdint>
#include <string>

using namespace ph::kc;

KC_TEST(p4mcu_status_empty_before_identify) {   // mcu.py:602 _get_status_info = {}
  McFixture f(kMcMain); StatusVal s = f.mcu().get_status(0.0);
  CHECK(s.kind() == StatusVal::Kind::Dict); KC_CHECK_EQ(s.entries().size(), (size_t)0);
}

KC_TEST(p4mcu_status_keys_and_values_skr2) {   // mcu.py:821-823, 1001-1002
  McFixture f(kMcMain); f.identify(); StatusVal s = f.mcu().get_status(0.0); const auto& e = s.entries(); KC_CHECK_EQ(e.size(), (size_t)3);
  KC_CHECK_EQ(e[0].first, std::string("mcu_version")); KC_CHECK_EQ(e[0].second.as_str(), std::string("v0.10.0-1357-g2817b348"));
  KC_CHECK_EQ(e[1].first, std::string("mcu_build_versions")); KC_CHECK_EQ(e[1].second.as_str(), std::string("gcc: (Alpine Linux) 16.2.0 binutils: (GNU Binutils) 2.45.1"));
  KC_CHECK_EQ(e[2].first, std::string("mcu_constants")); const StatusVal& k = e[2].second; KC_CHECK_EQ(k.entries().size(), (size_t)24);
  KC_CHECK_EQ(k.entries().front().first, std::string("ADC_MAX")); CHECK(k.entries().front().second.kind() == StatusVal::Kind::Int); KC_CHECK_EQ(k.entries().front().second.as_int(), (int64_t)4095);
  CHECK(k.find("MCU") && k.find("MCU")->kind() == StatusVal::Kind::Str); KC_CHECK_EQ(k.find("MCU")->as_str(), std::string("stm32f429xx"));
  for (const auto& kv : k.entries()) CHECK(kv.second.kind() == StatusVal::Kind::Int || kv.second.kind() == StatusVal::Kind::Str);   // no real in the dictionary
}
