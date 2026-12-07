// SPDX-License-Identifier: GPL-3.0-only
// U.2 (contract 4.12): ClockFile and the two clock labels, unit prefix mcu_clockfile_. Values: clocksync.py:19, 167, F1 5.4 item 3, F1 6 and [p2].
#include "../kctest.h"
#include "p3_testenv.h"
#include <ph/kc/errors.h>
#include <ph/kc/labels_mcu.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/mcu_msg.h>
#include <ph/kc/printer.h>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

// removes the `"i":N,` prefix of an E row (U.3 replaces this by the strip_i of mcu_testenv.h)
std::string strip_row_index(const std::string& row) {
    size_t at = row.find("\"i\":");
    if (at == std::string::npos) return row;
    size_t end = row.find(',', at);
    return end == std::string::npos ? row : row.substr(0, at) + row.substr(end + 1);
}

std::vector<std::string> rows_since(const TestPrinter& tp, size_t n0) {
    std::vector<std::string> all = tp.e_rows(), out;
    for (size_t i = n0; i < all.size(); i++) out.push_back(strip_row_index(all[i]));
    return out;
}

const char* kCfg = "[mcu]\nserial: /dev/null\n";

}  // namespace

KC_TEST(mcu_clockfile_timer_rows) {
    TestPrinter tp(kCfg);
    size_t n0 = tp.e_rows().size();
    ClockFile main(*tp.printer, nullptr);
    KC_CHECK_EQ(rows_since(tp, n0), (std::vector<std::string>{
        "{\"ev\":\"timer\",\"op\":\"register\",\"owner\":\"ClockSync._get_clock_event\",\"wake\":{\"f\":\"0x1.1c37937e08000p+53\"}}"}));
    n0 = tp.e_rows().size();
    ClockFile sec(*tp.printer, &main);
    KC_CHECK_EQ(rows_since(tp, n0), (std::vector<std::string>{
        "{\"ev\":\"timer\",\"op\":\"register\",\"owner\":\"SecondarySync._get_clock_event\",\"wake\":{\"f\":\"0x1.1c37937e08000p+53\"}}"}));
    KC_CHECK_EQ(std::string(lbl::ClockSyncGetClockEvent), std::string("ClockSync._get_clock_event"));
    KC_CHECK_EQ(std::string(lbl::SecondarySyncGetClockEvent), std::string("SecondarySync._get_clock_event"));
    int found = 0;
    for (const char* l : lbl::kLabelsMcu)
        if (std::string(l) == lbl::ClockSyncGetClockEvent || std::string(l) == lbl::SecondarySyncGetClockEvent) found++;
    KC_CHECK_EQ(found, 2);
}

KC_TEST(mcu_clockfile_main_before_and_after_connect) {
    TestPrinter tp(kCfg);
    ClockFile main(*tp.printer, nullptr);
    KC_CHECK_BITS_EQ(main.mcu_freq(), 1.0);
    KC_CHECK_EQ(main.print_time_to_clock(0.2), (int64_t)0);
    KC_CHECK_EQ(main.print_time_to_clock(5.7), (int64_t)5);
    KC_CHECK_BITS_EQ(main.clock_to_print_time(3), 3.0);
    RecordingSink sink;
    main.connect_file(sink, 168000000.0, 0.0);
    KC_CHECK_EQ(main.print_time_to_clock(0.2), (int64_t)33600000);
    KC_CHECK_EQ(main.print_time_to_clock(1.0), (int64_t)168000000);
    KC_CHECK_EQ(main.print_time_to_clock(0.25), (int64_t)42000000);
    KC_CHECK_EQ(main.print_time_to_clock(33.3333333), (int64_t)5599999994LL);
    KC_CHECK_EQ(main.print_time_to_clock(2.5e-05), (int64_t)4200);
    KC_CHECK_EQ(main.print_time_to_clock(-0.5), (int64_t)-84000000);
    KC_CHECK_BITS_EQ(main.clock_to_print_time(168000000), 1.0);
    KC_CHECK_BITS_EQ(main.mcu_freq(), 168000000.0);
    KC_CHECK_BITS_EQ(main.estimated_print_time(123.0), 0.0);
}

KC_TEST(mcu_clockfile_secondary_adjusted) {
    TestPrinter tp(kCfg);
    ClockFile main(*tp.printer, nullptr);
    ClockFile sec(*tp.printer, &main);
    KC_CHECK_EQ(sec.print_time_to_clock(0.2), (int64_t)0);
    RecordingSink sink2;
    sec.connect_file(sink2, 50000000.0, 0.0);
    KC_CHECK_EQ(sec.print_time_to_clock(0.2), (int64_t)10000000);
    KC_CHECK_EQ(sec.print_time_to_clock(1.0), (int64_t)50000000);
    KC_CHECK_BITS_EQ(sec.clock_to_print_time(50000000), 1.0);
    KC_CHECK_BITS_EQ(sec.estimated_print_time(9.0), 0.0);
}

KC_TEST(mcu_clockfile_connect_sets_sink_estimate) {
    TestPrinter tp(kCfg);
    ClockFile main(*tp.printer, nullptr);
    RecordingSink s;
    CHECK(s.clock_est() == nullptr);
    main.connect_file(s, 168000000.0, 12.5);
    const RecordingSink::ClockEst* est = s.clock_est();
    CHECK(est != nullptr);
    if (!est) return;
    KC_CHECK_BITS_EQ(est->est_freq, 1e12);
    KC_CHECK_BITS_EQ(est->conv_time, 12.5);
    KC_CHECK_EQ(est->conv_clock, (uint64_t)0);
    KC_CHECK_EQ(est->last_clock, (uint64_t)0);
}

KC_TEST(mcu_clockfile_calibrate_not_ported) {
    TestPrinter tp(kCfg);
    ClockFile main(*tp.printer, nullptr);
    ClockFile sec(*tp.printer, &main);
    std::string what;
    bool threw = false;
    try { sec.calibrate_clock(0., 0.); }
    catch (const NotPortedError& e) { threw = true; what = e.what(); }
    CHECK(threw);
    KC_CHECK_EQ(what, std::string("SecondarySync.calibrate_clock: plan 5"));
}
