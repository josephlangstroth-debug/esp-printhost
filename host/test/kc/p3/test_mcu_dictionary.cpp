// SPDX-License-Identifier: GPL-3.0-only
// U.1 (contract 4.12, C8): the Dictionary amendment, unit prefix mcu_dictionary_. The values come from the SKR2 dictionary text and F5 C7, F1 7.
#include "../kctest.h"
#include "../golden/skr2_dict.h"
#include <ph/kc/cmdenc.h>
#include <ph/kc/dictionary.h>
#include <cctype>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

using namespace ph::kc;

namespace {

const Dictionary& skr2() {
    static Dictionary d;
    static bool ok = [] { std::string e; return d.load_json(testdata::kSkr2DictJson, &e); }();
    if (!ok) { g_fail++; printf("FAIL %s:%d  the SKR2 dictionary does not load\n", __FILE__, __LINE__); }
    return d;
}

std::string str_of(const Dictionary& d, const char* name) {
    std::string s;
    return d.config_str(name, s) ? "=" + s : std::string("(absent)");
}

bool all_digits(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    return true;
}

std::string hex_of(const std::vector<uint8_t>& b) {
    static const char* h = "0123456789abcdef";
    std::string s;
    for (uint8_t c : b) { s += h[c >> 4]; s += h[c & 15]; }
    return s;
}

}  // namespace

KC_TEST(mcu_dictionary_config_str_skr2) {
    const Dictionary& d = skr2();
    KC_CHECK_EQ(str_of(d, "MCU"), std::string("=stm32f429xx"));
    KC_CHECK_EQ(str_of(d, "CLOCK_FREQ"), std::string("=168000000"));   // a JSON number as integer text
    KC_CHECK_EQ(str_of(d, "STEPPER_BOTH_EDGE"), std::string("=1"));
    KC_CHECK_EQ(str_of(d, "RESERVE_PINS_crystal"), std::string("=PH0,PH1"));
    KC_CHECK_EQ(str_of(d, "RESERVE_PINS_serial"), std::string("=PA10,PA9"));
    KC_CHECK_EQ(str_of(d, "BUS_PINS_spi2"), std::string("=PB14,PB15,PB13"));
    KC_CHECK_EQ(str_of(d, "NO_SUCH"), std::string("(absent)"));
}

KC_TEST(mcu_dictionary_constants_sorted_and_counted) {
    const auto& c = skr2().constants();
    KC_CHECK_EQ(c.size(), (size_t)24);
    bool ascending = true;
    for (size_t i = 1; i < c.size(); i++) if (!(c[i - 1].first < c[i].first)) ascending = false;   // std::string compares bytewise
    CHECK(ascending);
    int texts = 0, bus = 0, reserve = 0, mcu = 0;
    for (const auto& kv : c) {
        if (all_digits(kv.second)) continue;
        texts++;
        if (kv.first.rfind("BUS_PINS_", 0) == 0) bus++;
        else if (kv.first.rfind("RESERVE_PINS_", 0) == 0) reserve++;
        else if (kv.first == "MCU") mcu++;
    }
    KC_CHECK_EQ(texts, 17);
    KC_CHECK_EQ(bus, 14);
    KC_CHECK_EQ(reserve, 2);
    KC_CHECK_EQ(mcu, 1);
}

KC_TEST(mcu_dictionary_numeric_constants_unchanged) {
    const Dictionary& d = skr2();
    double v = -1;
    CHECK(d.config_num("CLOCK_FREQ", v)); KC_CHECK_BITS_EQ(v, 168000000.0);
    CHECK(d.config_num("ADC_MAX", v)); KC_CHECK_BITS_EQ(v, 4095.0);
    CHECK(d.config_num("PWM_MAX", v)); KC_CHECK_BITS_EQ(v, 255.0);
    CHECK(d.config_num("STEPPER_BOTH_EDGE", v)); KC_CHECK_BITS_EQ(v, 1.0);
    CHECK(d.config_num("STATS_SUMSQ_BASE", v)); KC_CHECK_BITS_EQ(v, 256.0);
    CHECK(d.config_num("SERIAL_BAUD", v)); KC_CHECK_BITS_EQ(v, 250000.0);
    CHECK(!d.config_num("MCU", v));
}

KC_TEST(mcu_dictionary_enum_exact_and_fallback) {
    const Dictionary& d = skr2();
    CHECK(d.enum_exists("pin")); CHECK(d.enum_exists("spi_bus")); CHECK(!d.enum_exists("nope"));
    std::string s;
    CHECK(d.enum_key_exact("pin", 21, s)); KC_CHECK_EQ(s, "PB5");
    CHECK(d.enum_key_exact("pin", 254, s)); KC_CHECK_EQ(s, "ADC_TEMPERATURE");
    CHECK(d.enum_key_exact("spi_bus", 0, s)); KC_CHECK_EQ(s, "spi2");   // the value 0 has a key
    s = "unchanged";
    CHECK(!d.enum_key_exact("pin", 9999, s));
    CHECK(d.enum_key("pin", 9999, s)); KC_CHECK_EQ(s, "?9999");
    CHECK(!d.enum_key_exact("spi_bus", 7, s));
    CHECK(d.enum_key("spi_bus", 7, s)); KC_CHECK_EQ(s, "?7");
    CHECK(!d.enum_key_exact("nope", 0, s));
}

KC_TEST(mcu_dictionary_enumeration_view) {
    const Dictionary& d = skr2();
    const auto* spi = d.enumeration("spi_bus");
    CHECK(spi != nullptr);
    if (spi) {
        KC_CHECK_EQ(spi->size(), (size_t)7);
        const std::pair<const char*, int64_t> want[] = {{"spi1", 1}, {"spi1a", 2}, {"spi2", 0}, {"spi2a", 3}, {"spi3", 4}, {"spi3a", 5}, {"spi4", 6}};
        for (const auto& w : want) {
            auto it = spi->find(w.first);
            CHECK(it != spi->end());
            if (it != spi->end()) KC_CHECK_EQ(it->second, w.second);
        }
    }
    const auto* pin = d.enumeration("pin");
    CHECK(pin != nullptr);
    if (pin) KC_CHECK_EQ(pin->size(), (size_t)145);
    CHECK(d.enumeration("nope") == nullptr);
}

KC_TEST(mcu_dictionary_two_loaded_independent) {
    Dictionary d2;
    std::string err;
    CHECK(d2.load_json(R"({"commands":{"allocate_oids count=%c":8,"finalize_config crc=%u":6},"responses":{},"config":{"ADC_MAX":4095,"CLOCK_FREQ":50000000,"E":"","MCU":"linux","PWM_MAX":32768,"STATS_SUMSQ_BASE":256,"X":"1"}})", &err));
    KC_CHECK_EQ(str_of(d2, "MCU"), std::string("=linux"));
    KC_CHECK_EQ(str_of(d2, "E"), std::string("="));
    KC_CHECK_EQ(str_of(d2, "X"), std::string("=1"));
    double v = -1;
    CHECK(d2.config_num("X", v)); KC_CHECK_BITS_EQ(v, 1.0);
    CHECK(d2.config_num("PWM_MAX", v)); KC_CHECK_BITS_EQ(v, 32768.0);
    CHECK(skr2().config_num("PWM_MAX", v)); KC_CHECK_BITS_EQ(v, 255.0);   // the first dictionary is untouched
    KC_CHECK_EQ(str_of(d2, "STEPPER_BOTH_EDGE"), std::string("(absent)"));
    CHECK(!d2.enum_exists("pin"));
    CHECK(d2.enumeration("pin") == nullptr);
    KC_CHECK_EQ(d2.constants().size(), (size_t)7);
    KC_CHECK_EQ(skr2().constants().size(), (size_t)24);

    CommandEncoder enc(d2);
    std::vector<uint8_t> out;
    CHECK(enc.create_command("allocate_oids count=0", out, &err));
    KC_CHECK_EQ(hex_of(out), std::string("0800"));
    CHECK(enc.create_command("finalize_config crc=3912464276", out, &err));
    KC_CHECK_EQ(hex_of(out), std::string("068ec9cdef14"));
}

KC_TEST(mcu_dictionary_failed_load_clears) {
    Dictionary d;
    std::string err;
    CHECK(d.load_json(testdata::kSkr2DictJson, &err));
    KC_CHECK_EQ(d.constants().size(), (size_t)24);
    CHECK(!d.load_json("{\"commands\":", &err));
    CHECK(d.constants().empty());
    KC_CHECK_EQ(str_of(d, "MCU"), std::string("(absent)"));
    CHECK(d.load_json(testdata::kSkr2DictJson, &err));
    KC_CHECK_EQ(d.constants().size(), (size_t)24);
}
