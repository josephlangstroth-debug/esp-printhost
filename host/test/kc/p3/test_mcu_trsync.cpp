// SPDX-License-Identifier: GPL-3.0-only
// U.10 (contract 4.12): McuTrsync and TriggerDispatch; unit prefixes mcu_trsync_ and mcu_trigger_dispatch_. Values: F1 5.3, [c00] line 20 (config_trsync with the
// oid renumbered), F2a 4.7, K6, mcu.py:105-285.
#include "../kctest.h"
#include "mcu_testenv.h"
#include <ph/kc/chelper.h>
#include <ph/kc/errors.h>
#include <ph/kc/labels_mcu.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/printer.h>
#include <ph/kc/units/stepper.h>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

using namespace ph::kc;

// the registered callbacks capture `this`: none of these objects may be copied or moved
static_assert(!std::is_copy_constructible_v<McuTrsync> && !std::is_move_constructible_v<McuTrsync>, "McuTrsync must not be copied or moved");
static_assert(!std::is_copy_assignable_v<McuTrsync> && !std::is_move_assignable_v<McuTrsync>, "McuTrsync must not be assigned");
static_assert(!std::is_copy_constructible_v<TriggerDispatch> && !std::is_move_constructible_v<TriggerDispatch>, "TriggerDispatch must not be copied or moved");
static_assert(!std::is_copy_assignable_v<TriggerDispatch> && !std::is_move_assignable_v<TriggerDispatch>, "TriggerDispatch must not be assigned");

namespace {

// the class and text that f throws: "" when it throws nothing, "config: <what>" for a ConfigError, "protocol: <what>" for a ProtocolError, "not ported:
// <what>" for a NotPortedError, "other: <what>" otherwise
std::string trsync_thrown(const std::function<void()>& f) {
    try { f(); }
    catch (const ConfigError& e) { return std::string("config: ") + e.what(); }
    catch (const ProtocolError& e) { return std::string("protocol: ") + e.what(); }
    catch (const NotPortedError& e) { return std::string("not ported: ") + e.what(); }
    catch (const std::exception& e) { return std::string("other: ") + e.what(); }
    return std::string();
}

// the klippy:shutdown row of one MCU_trsync._shutdown registration (F2a 4.7)
const std::string kTrsyncShutdownRow = "{\"ev\":\"event_handler\",\"event\":\"klippy:shutdown\",\"owner\":\"MCU_trsync._shutdown\"}";

size_t trsync_rows(McuFixture& f) {
    size_t n = 0;
    for (const std::string& r : f.rows()) if (r == kTrsyncShutdownRow) n++;
    return n;
}

// the lines of a one-trsync config: allocate_oids, config_trsync and the checksum line
std::vector<std::string> one_trsync_stream() {
    const std::vector<std::string> body = {"allocate_oids count=1", "config_trsync oid=0"};
    return {body[0], body[1], "finalize_config crc=" + std::to_string(crc_of(body))};
}

}  // namespace

KC_TEST(mcu_trsync_oid_queue_handler) {
    McuFixture f(kMain);
    f.identify();
    McuModel& m = f.mcu();
    const std::vector<std::string> before = f.rows();
    TriggerDispatch td(m);
    KC_CHECK_EQ(td.get_oid(), 0);
    KC_CHECK_EQ(td.get_command_queue(), 1u);   // the default queue is 0
    KC_CHECK_EQ(m.create_oid(), 1);
    KC_CHECK_EQ(m.alloc_command_queue(), 2u);
    const std::vector<std::string> after = f.rows();
    CHECK(after.size() == before.size() + 1);
    if (after.size() == before.size() + 1) KC_CHECK_EQ(after.back(), kTrsyncShutdownRow);
    KC_CHECK_EQ(std::string(lbl::MCUTrsyncShutdown), std::string("MCU_trsync._shutdown"));
}

KC_TEST(mcu_trsync_config_lines) {
    {   // [c00] line 20: one trsync, oid 0; the restart line trsync_start is not sent at connect
        McuFixture f(kMain);
        f.identify();
        McuModel& m = f.mcu();
        TriggerDispatch td(m);
        f.connect();
        CHECK(sent_equals(m, one_trsync_stream()));
    }
    {   // the fourth lookup is the query: its response format must exist (mcu.py:168-171)
        McuFixture f(kMain, edit_dict(skr2_json(), [](nlohmann::json& j) { j["responses"].erase("trsync_state oid=%c can_trigger=%c trigger_reason=%c clock=%u"); }));
        f.identify();
        TriggerDispatch td(f.mcu());
        KC_CHECK_EQ(trsync_thrown([&] { f.connect(); }), std::string("protocol: mcu 'mcu': Unknown command: trsync_state"));
    }
}

KC_TEST(mcu_trigger_dispatch_second_mcu) {
    {
        McuFixture f(kTwo, skr2_json(), linux_json());
        f.identify();
        McuModel& mm = f.mcu();
        McuModel& rp = f.mcu("mcu rpi");
        TriggerDispatch td(mm);
        KC_CHECK_EQ(td.get_oid(), 0);
        KC_CHECK_EQ(td.get_command_queue(), 1u);
        FakeStepper a("stepper_x", mm);
        FakeStepper b("stepper_y", rp);
        td.add_stepper(a);
        KC_CHECK_EQ(trsync_rows(f), (size_t)1);   // a is on the main MCU: its trsync exists
        td.add_stepper(b);
        KC_CHECK_EQ(trsync_rows(f), (size_t)2);   // b is on the second MCU: a new McuTrsync with its own handler
        CHECK(td.get_steppers() == (std::vector<McuStepper*>{&a, &b}));
        KC_CHECK_EQ(rp.create_oid(), 1);            // the new trsync took oid 0 on the second MCU
        KC_CHECK_EQ(rp.alloc_command_queue(), 2u);   // and its command queue 1
    }
    {   // the config callback of the second trsync ran at connect: its own stream
        McuFixture f(kTwo, skr2_json(), linux_json());
        f.identify();
        McuModel& mm = f.mcu();
        McuModel& rp = f.mcu("mcu rpi");
        TriggerDispatch td(mm);
        FakeStepper a("stepper_x", mm);
        FakeStepper b("stepper_y", rp);
        td.add_stepper(a);
        td.add_stepper(b);
        f.connect();
        CHECK(sent_equals(mm, one_trsync_stream()));
        CHECK(sent_equals(rp, one_trsync_stream()));
    }
}

KC_TEST(mcu_trsync_shared_axis_error) {
    const std::string text = "config: Multi-mcu homing not supported on multi-mcu shared axis";
    {   // the same axis (the first 9 characters of the name) on two MCUs
        McuFixture f(kTwo, skr2_json(), linux_json());
        f.identify();
        TriggerDispatch td(f.mcu());
        FakeStepper a("stepper_x", f.mcu());
        FakeStepper c("stepper_x1", f.mcu("mcu rpi"));
        td.add_stepper(a);
        KC_CHECK_EQ(trsync_thrown([&] { td.add_stepper(c); }), text);
    }
    {   // in the other order too
        McuFixture f(kTwo, skr2_json(), linux_json());
        f.identify();
        TriggerDispatch td(f.mcu());
        FakeStepper c("stepper_x1", f.mcu("mcu rpi"));
        FakeStepper a("stepper_x", f.mcu());
        td.add_stepper(c);
        KC_CHECK_EQ(trsync_thrown([&] { td.add_stepper(a); }), text);
    }
    {   // another axis, or a name without the prefix, raises nothing; nor does the same axis on one MCU
        McuFixture f(kTwo, skr2_json(), linux_json());
        f.identify();
        TriggerDispatch td(f.mcu());
        FakeStepper a("stepper_x", f.mcu());
        FakeStepper y("stepper_y", f.mcu("mcu rpi"));
        FakeStepper e("extruder", f.mcu("mcu rpi"));
        FakeStepper a1("stepper_x1", f.mcu());
        KC_CHECK_EQ(trsync_thrown([&] { td.add_stepper(a); }), std::string());
        KC_CHECK_EQ(trsync_thrown([&] { td.add_stepper(y); }), std::string());
        KC_CHECK_EQ(trsync_thrown([&] { td.add_stepper(e); }), std::string());
        KC_CHECK_EQ(trsync_thrown([&] { td.add_stepper(a1); }), std::string());
    }
}

KC_TEST(mcu_trsync_add_stepper_dedupe) {
    McuFixture f(kTwo, skr2_json(), linux_json());
    f.identify();
    TriggerDispatch td(f.mcu());
    FakeStepper a("stepper_x", f.mcu());
    FakeStepper b("stepper_y", f.mcu("mcu rpi"));
    td.add_stepper(a);
    td.add_stepper(a);
    KC_CHECK_EQ(td.get_steppers().size(), (size_t)1);
    td.add_stepper(b);
    td.add_stepper(b);
    KC_CHECK_EQ(td.get_steppers().size(), (size_t)2);
    CHECK(td.get_steppers() == (std::vector<McuStepper*>{&a, &b}));
}

KC_TEST(mcu_trsync_shells) {
    McuFixture f(kMain);
    f.identify();
    McuModel& m = f.mcu();
    TriggerDispatch td(m);
    KC_CHECK_EQ(trsync_thrown([&] { td.start(0.); }), std::string("not ported: TriggerDispatch.start: plan 3"));
    KC_CHECK_EQ(trsync_thrown([&] { td.wait_end(1.); }), std::string("not ported: TriggerDispatch.wait_end: plan 3"));
    KC_CHECK_EQ(trsync_thrown([&] { td.stop(); }), std::string("not ported: TriggerDispatch.stop: plan 3"));
    chelper::TrDispatch trd;
    McuTrsync t(m, trd);
    KC_CHECK_EQ(trsync_thrown([&] { t.start(0., 0., nullptr, 0.025); }), std::string("not ported: MCU_trsync.start: plan 3"));
    KC_CHECK_EQ(trsync_thrown([&] { t.set_home_end_time(1.); }), std::string("not ported: MCU_trsync.set_home_end_time: plan 3"));
    KC_CHECK_EQ(trsync_thrown([&] { t.stop(); }), std::string("not ported: MCU_trsync.stop: plan 3"));
    CHECK(&t.get_mcu() == &m);
    KC_CHECK_EQ(t.get_oid(), 1);               // the dispatcher's own trsync took oid 0
    KC_CHECK_EQ(t.get_command_queue(), 2u);
}
