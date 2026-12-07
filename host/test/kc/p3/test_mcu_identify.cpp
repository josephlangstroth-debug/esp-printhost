// SPDX-License-Identifier: GPL-3.0-only
// U.4 (contract 4.12): the klippy:mcu_identify body, the firmware constants and the clock arithmetic of McuModel; unit prefixes mcu_identify_ and
// mcu_constants_. Values: F1 5.2, 5.4, F5 C7 and dict_check_output.txt (skr2 and linux dictionaries), mcu.py:592, 656-675, 799-826, 862-867.
#include "../kctest.h"
#include "mcu_testenv.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_mcu.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/printer.h>
#include <map>
#include <optional>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

std::string bridge_row() {
    return "{\"ev\":\"event_handler\",\"event\":\"klippy:firmware_restart\",\"owner\":\"MCU._firmware_restart_bridge\"}";
}

size_t count_rows(const std::vector<std::string>& rows, const std::string& row) {
    size_t n = 0;
    for (const std::string& r : rows) if (r == row) n++;
    return n;
}

// "<pin>:<owner>" of every reserved pin of a chip, in the order of the resolver's map
std::string reserved_text(McuFixture& f, const std::string& chip) {
    std::string out;
    for (const auto& kv : f.printer->pins().get_pin_resolver(chip).reserved()) out += (out.empty() ? "" : ",") + kv.first + ":" + kv.second;
    return out;
}

// the class that f throws: 0 none, 1 ConfigError, 2 ProtocolError, 3 another KcError, 4 a std::exception that is no KcError
int thrown_class(const std::function<void()>& f) {
    try { f(); }
    catch (const ConfigError&) { return 1; }
    catch (const ProtocolError&) { return 2; }
    catch (const KcError&) { return 3; }
    catch (const std::exception&) { return 4; }
    return 0;
}

}  // namespace

KC_TEST(mcu_identify_main_state) {
    McuFixture f(kMain);
    McuModel& m = f.mcu();
    CHECK(m.dictionary().by_name("allocate_oids") == nullptr);
    KC_CHECK_EQ(m.seconds_to_clock(1.0), (int64_t)0);                    // MCU._mcu_freq is 0. until identify (mcu.py:592)
    KC_CHECK_EQ(m.clock().print_time_to_clock(0.2), (int64_t)0);         // the clock's own frequency is 1.0 until connect_file (clocksync.py:19)
    f.identify();
    CHECK(m.dictionary().by_name("allocate_oids") != nullptr);
    KC_CHECK_BITS_EQ(m.get_constant_float("CLOCK_FREQ"), 168000000.0);
    KC_CHECK_EQ(m.seconds_to_clock(0.5), (int64_t)84000000);
    KC_CHECK_EQ(m.seconds_to_clock(2.5e-05), (int64_t)4200);
    KC_CHECK_EQ(m.print_time_to_clock(0.2), (int64_t)33600000);
    KC_CHECK_EQ(m.print_time_to_clock(33.3333333), (int64_t)5599999994);
    KC_CHECK_EQ(m.get_query_slot(16), (int64_t)194880000);
    KC_CHECK_EQ(m.get_query_slot(18), (int64_t)198240000);
    KC_CHECK_EQ(m.get_query_slot(26), (int64_t)211680000);
    KC_CHECK_EQ(m.get_query_slot(13), (int64_t)189840000);
    KC_CHECK_BITS_EQ(m.clock_to_print_time(168000000), 1.0);
    KC_CHECK_BITS_EQ(m.estimated_print_time(123.0), 0.0);
}

KC_TEST(mcu_identify_reserved_pins) {
    McuFixture f(kTwo, skr2_json(), linux_json());
    KC_CHECK_EQ(reserved_text(f, "mcu"), std::string());       // nothing is reserved before identify
    f.identify();
    KC_CHECK_EQ(reserved_text(f, "mcu"), std::string("PA10:serial,PA9:serial,PH0:crystal,PH1:crystal"));
    KC_CHECK_EQ(reserved_text(f, "rpi"), std::string());
}

KC_TEST(mcu_identify_clock_estimate) {
    McuFixture f(kMain);
    CHECK(f.mcu().sink().clock_est() == nullptr);
    f.clock.advance(12.5);
    f.identify();
    const RecordingSink::ClockEst* est = f.mcu().sink().clock_est();
    CHECK(est != nullptr);
    if (!est) return;
    KC_CHECK_BITS_EQ(est->est_freq, 1e12);
    KC_CHECK_BITS_EQ(est->conv_time, 12.5);
    KC_CHECK_EQ(est->conv_clock, (uint64_t)0);
    KC_CHECK_EQ(est->last_clock, (uint64_t)0);
}

KC_TEST(mcu_identify_rpi_linux) {
    McuFixture f(kTwo, skr2_json(), linux_json());
    f.identify();
    McuModel& rpi = f.mcu("mcu rpi");
    KC_CHECK_BITS_EQ(rpi.get_constant_float("CLOCK_FREQ"), 50000000.0);
    CHECK(rpi.get_constant("MCU") == std::optional<std::string>("linux"));
    KC_CHECK_EQ(rpi.seconds_to_clock(0.5), (int64_t)25000000);
    KC_CHECK_EQ(rpi.print_time_to_clock(0.2), (int64_t)10000000);
    KC_CHECK_EQ(rpi.get_query_slot(0), (int64_t)50000000);
    McuModel& primary = f.mcu();
    CHECK(primary.get_constant("MCU") == std::optional<std::string>("stm32f429xx"));
    KC_CHECK_BITS_EQ(primary.get_constant_float("CLOCK_FREQ"), 168000000.0);
}

KC_TEST(mcu_identify_bridge_handler) {
    std::string bridged = edit_dict(skr2_json(), [](nlohmann::json& j) { j["config"]["CANBUS_BRIDGE"] = 1; });
    McuFixture f(kMain, bridged);
    KC_CHECK_EQ(count_rows(f.rows(), bridge_row()), (size_t)0);
    f.identify();
    KC_CHECK_EQ(count_rows(f.rows(), bridge_row()), (size_t)1);
    McuFixture plain(kMain);
    plain.identify();
    KC_CHECK_EQ(count_rows(plain.rows(), bridge_row()), (size_t)0);
}

KC_TEST(mcu_identify_missing_dictionary) {
    McuFixture f(kMain, "");
    int cls = thrown_class([&] { f.identify(); });
    CHECK(cls != 0);
    CHECK(cls != 1);      // not a ConfigError
    CHECK(cls != 2);      // not a ProtocolError: Python raises a TypeError from open(None)
    KC_CHECK_EQ(cls, 3);
}

KC_TEST(mcu_identify_bad_dictionary_text) {
    McuFixture f(kMain, "{\"commands\":");
    KC_CHECK_EQ(thrown_class([&] { f.identify(); }), 2);
    std::string what = what_of([&] { f.identify(); });
    const std::string prefix = "mcu 'mcu': Error during identify: ";
    KC_CHECK_EQ(what.compare(0, prefix.size(), prefix), 0);
    CHECK(what.size() > prefix.size());
    CHECK(f.mcu().dictionary().by_name("emergency_stop") == nullptr);      // a failed load leaves the dictionary empty
}

KC_TEST(mcu_identify_missing_emergency_stop) {
    std::string cut = edit_dict(skr2_json(), [](nlohmann::json& j) { j["commands"].erase("emergency_stop"); });
    McuFixture f(kMain, cut);
    KC_CHECK_EQ(thrown_class([&] { f.identify(); }), 2);
    KC_CHECK_EQ(what_of([&] { f.identify(); }), std::string("mcu 'mcu': Unknown command: emergency_stop"));
}

KC_TEST(mcu_constants_text_and_numbers) {
    std::string extra = edit_dict(skr2_json(), [](nlohmann::json& j) {
        j["config"]["X_PADDED"] = " 12 ";
        j["config"]["X_PLUS"] = "+7";
        j["config"]["X_UNDERSCORE"] = "1_0";
        j["config"]["X_EXPONENT"] = "1e3";
        j["config"]["X_FRACTION"] = "2.5";
    });
    McuFixture f(kMain, extra);
    f.identify();
    McuModel& m = f.mcu();
    CHECK(m.get_constant("MCU") == std::optional<std::string>("stm32f429xx"));
    CHECK(m.get_constant("SERIAL_BAUD") == std::optional<std::string>("250000"));       // text, as Python str(int) (F1 5.4)
    CHECK(!m.get_constant("NOPE").has_value());
    KC_CHECK_EQ(m.get_constant_int("CLOCK_FREQ"), (int64_t)168000000);
    KC_CHECK_BITS_EQ(m.get_constant_float("PWM_MAX"), 255.0);
    // the whole text is parsed as Python parses it: surrounding blanks, a sign, a single underscore between digits; a real text is no integer
    KC_CHECK_EQ(m.get_constant_int("X_PADDED"), (int64_t)12);
    KC_CHECK_BITS_EQ(m.get_constant_float("X_PADDED"), 12.0);
    KC_CHECK_EQ(m.get_constant_int("X_PLUS"), (int64_t)7);
    KC_CHECK_EQ(m.get_constant_int("X_UNDERSCORE"), (int64_t)10);
    KC_CHECK_BITS_EQ(m.get_constant_float("X_EXPONENT"), 1000.0);
    KC_CHECK_BITS_EQ(m.get_constant_float("X_FRACTION"), 2.5);
    KC_CHECK_EQ(what_of([&] { m.get_constant_int("X_FRACTION"); }), std::string("mcu 'mcu': Unable to parse firmware constant X_FRACTION: 2.5"));
    KC_CHECK_EQ(what_of([&] { m.get_constant_int("X_EXPONENT"); }), std::string("mcu 'mcu': Unable to parse firmware constant X_EXPONENT: 1e3"));
}

KC_TEST(mcu_constants_errors) {
    McuFixture f(kMain);
    f.identify();
    McuModel& m = f.mcu();
    KC_CHECK_EQ(thrown_class([&] { m.get_constant_float("NOPE"); }), 2);
    KC_CHECK_EQ(what_of([&] { m.get_constant_float("NOPE"); }), std::string("mcu 'mcu': Firmware constant 'NOPE' not found"));
    KC_CHECK_EQ(what_of([&] { m.get_constant_int("NOPE"); }), std::string("mcu 'mcu': Firmware constant 'NOPE' not found"));
    KC_CHECK_EQ(what_of([&] { m.get_constant_float("MCU"); }), std::string("mcu 'mcu': Unable to parse firmware constant MCU: stm32f429xx"));
    KC_CHECK_EQ(what_of([&] { m.get_constant_int("BUS_PINS_spi2"); }),
                std::string("mcu 'mcu': Unable to parse firmware constant BUS_PINS_spi2: PB14,PB15,PB13"));
}
