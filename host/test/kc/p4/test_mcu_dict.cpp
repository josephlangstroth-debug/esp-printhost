// SPDX-License-Identifier: GPL-3.0-only
// Plan 3 U.1 (contract 4.13): Dictionary::typed_constants and Dictionary::build_versions over the SKR2 dictionary (msgproto.py:407-409, 423-424).
#include "../kctest.h"
#include <ph/kc/dictionary.h>
#include <ph/kc/errors.h>
#include "../golden/skr2_dict.h"
#include <cstddef>
#include <cstdint>
#include <string>

using namespace ph::kc;

// the 24 constants of the SKR2 text in sorted-key order (= file order)
KC_TEST(p4mcu_dict_typed_constants_skr2) {
  Dictionary d; std::string e; CHECK(d.load_json(testdata::kSkr2DictJson, &e));
  const auto& c = d.typed_constants(); KC_CHECK_EQ(c.size(), (size_t)24);
  KC_CHECK_EQ(c.front().name, std::string("ADC_MAX")); CHECK(c.front().is_int); KC_CHECK_EQ(c.front().int_value, (int64_t)4095);
  KC_CHECK_EQ(c.back().name, std::string("STEPPER_BOTH_EDGE")); CHECK(c.back().is_int); KC_CHECK_EQ(c.back().int_value, (int64_t)1);
  for (const auto& k : c) {
    if (k.name == "MCU") { CHECK(!k.is_int); KC_CHECK_EQ(k.str_value, std::string("stm32f429xx")); }
    if (k.name == "CLOCK_FREQ") { CHECK(k.is_int); KC_CHECK_EQ(k.int_value, (int64_t)168000000); }
    if (k.name == "BUS_PINS_i2c1") { CHECK(!k.is_int); KC_CHECK_EQ(k.str_value, std::string("PB6,PB7")); }
  }
}

KC_TEST(p4mcu_dict_build_versions) {   // msgproto.py:409 get('build_versions', '')
  Dictionary d; std::string e; CHECK(d.load_json(testdata::kSkr2DictJson, &e));
  KC_CHECK_EQ(d.build_versions(), std::string("gcc: (Alpine Linux) 16.2.0 binutils: (GNU Binutils) 2.45.1"));
  std::string t = testdata::kSkr2DictJson; size_t at = t.find("\"build_versions\""); CHECK(at != std::string::npos);
  t.replace(at, 16, "\"build_versionz\"");   // same length: the key is now absent
  Dictionary g; CHECK(g.load_json(t, &e)); KC_CHECK_EQ(g.build_versions(), std::string());
}

KC_TEST(p4mcu_dict_typed_real_is_kc_error) {   // contract 4.13: a real number is a KcError at the accessor; load_json and constants() are unchanged
  std::string t = testdata::kSkr2DictJson; size_t at = t.find("\"ADC_MAX\":4095"); CHECK(at != std::string::npos);
  t.replace(at, 14, "\"ADC_MAX\":4095.5");
  Dictionary d; std::string e; CHECK(d.load_json(t, &e)); KC_CHECK_EQ(d.constants().size(), (size_t)24);
  std::string what; try { d.typed_constants(); } catch (const KcError& x) { what = x.what(); }
  KC_CHECK_EQ(what, std::string("Dictionary.typed_constants: constant ADC_MAX is a real number"));
}
