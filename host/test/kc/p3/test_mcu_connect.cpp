// SPDX-License-Identifier: GPL-3.0-only
// U.6 (contract 4.12): the config API and the klippy:connect body of McuModel; unit prefix mcu_connect_. Values: F1 0 item 3, F1 5.3, F1 5.5, F1 7, F5 C10
// (the rpi pair), mcu.py:678-679 (live callback list), 717-722, 761-768 (file-mode get_config, move slots), serialhdl.py:256-258 (send).
#include "../kctest.h"
#include "mcu_testenv.h"
#include <ph/kc/errors.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/printer.h>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

const std::string kDigitalOut = "config_digital_out oid=0 pin=PA1 value=0 default_value=0 max_duration=0";

// What connect() throws for one config line on a fresh main MCU (oid 0 created, the line added): "" when nothing, else the class and what(). An
// EnumerationError also gives its two fields; the catches go from the most derived class to the least.
std::string connect_error(const std::string& cmd) {
    McuFixture f(kMain);
    f.identify();
    McuModel& m = f.mcu();
    m.create_oid();
    m.add_config_cmd(cmd);
    try { f.connect(); }
    catch (const EnumerationError& e) { return "enumeration: " + std::string(e.what()) + " [" + e.enum_name + "][" + e.enum_value + "]"; }
    catch (const ProtocolError& e) { return std::string("protocol: ") + e.what(); }
    catch (const ConfigError& e) { return std::string("config: ") + e.what(); }
    catch (const PinError& e) { return std::string("pin: ") + e.what(); }
    catch (const McuError& e) { return std::string("mcu: ") + e.what(); }
    catch (const std::exception& e) { return std::string("other: ") + e.what(); }
    return std::string();
}

// the class and text that f throws, "" when it throws nothing
std::string connect_thrown(const std::function<void()>& f) {
    try { f(); }
    catch (const ProtocolError& e) { return std::string("protocol: ") + e.what(); }
    catch (const McuError& e) { return std::string("mcu: ") + e.what(); }
    catch (const std::exception& e) { return std::string("other: ") + e.what(); }
    return std::string();
}

}  // namespace

KC_TEST(mcu_connect_config_api_oids_and_callbacks) {
    McuFixture f(kMain);
    f.identify();
    McuModel& m = f.mcu();
    KC_CHECK_EQ(m.create_oid(), 0);
    KC_CHECK_EQ(m.create_oid(), 1);
    KC_CHECK_EQ(m.create_oid(), 2);
    m.register_config_callback([&m] { m.add_config_cmd("config_trsync oid=0"); });
    m.add_config_cmd("queue_digital_out oid=0 clock=0 on_ticks=0", true, true);   // is_init wins over on_restart: the init list
    m.add_config_cmd("update_digital_out oid=0 value=1", false, true);            // the restart list: resolved, never sent
    KC_CHECK_EQ(m.sink().records().size(), (size_t)0);
    f.connect();
    const std::vector<std::string> body = {"allocate_oids count=3", "config_trsync oid=0"};
    CHECK(sent_equals(m, {body[0], body[1], "finalize_config crc=" + std::to_string(crc_of(body)), "queue_digital_out oid=0 clock=0 on_ticks=0"}));
}

KC_TEST(mcu_connect_rpi_stream) {
    McuFixture f(kTwo, skr2_json(), linux_json());
    f.identify();
    f.connect();
    McuModel& r = f.mcu("mcu rpi");
    const auto& recs = r.sink().records();
    KC_CHECK_EQ(recs.size(), (size_t)2);
    if (recs.size() == 2) {
        KC_CHECK_EQ(hex_bytes(recs[0].msg.bytes), std::string("0800"));
        KC_CHECK_EQ(hex_bytes(recs[1].msg.bytes), std::string("068ec9cdef14"));
        for (const auto& rec : recs) {
            KC_CHECK_EQ(rec.msg.cq, 0u);
            KC_CHECK_EQ(rec.msg.min_clock, (uint64_t)0);
            KC_CHECK_EQ(rec.msg.req_clock, (uint64_t)0);
            KC_CHECK_EQ(rec.msg.notify_id, (uint64_t)0);
            CHECK(rec.msg.from_python);
            CHECK(rec.phase == 'C');
        }
    }
    CHECK(sent_equals(r, {"allocate_oids count=0", "finalize_config crc=3912464276"}));
    // the main MCU holds a pair of its own on its own sink (D30)
    KC_CHECK_EQ(f.mcu().sink().records().size(), (size_t)2);
    CHECK(&f.mcu().sink() != &r.sink());
}

KC_TEST(mcu_connect_rpi_command_in_stream) {   // review focus 3: the secondary model builds its stream by the same code as the main one (no hard-coded pair of lines)
    McuFixture f(kTwo, skr2_json(), linux_json());
    f.identify();
    McuModel& r = f.mcu("mcu rpi");
    KC_CHECK_EQ(r.create_oid(), 0);
    const std::string cmd = kDigitalOut;
    r.add_config_cmd(cmd);
    f.connect();
    const std::vector<std::string> body = {"allocate_oids count=1", cmd};
    CHECK(sent_equals(r, {body[0], body[1], "finalize_config crc=" + std::to_string(crc_of(body))}));   // the pin is resolved by the rpi resolver
    CHECK(crc_of(body) != 3912464276u);   // not the crc of the empty pair
    const std::vector<std::string> own = {"allocate_oids count=0"};
    CHECK(sent_equals(f.mcu(), {own[0], "finalize_config crc=" + std::to_string(crc_of(own))}));   // the main sink holds only its own pair
}

KC_TEST(mcu_connect_callbacks_live_list) {
    McuFixture f(kMain);
    f.identify();
    McuModel& m = f.mcu();
    std::vector<std::string> order;
    m.register_config_callback([&] {
        order.push_back("A");
        m.register_config_callback([&] { order.push_back("B"); });   // registered while the list is being run: called in the same pass, after C
    });
    m.register_config_callback([&] { order.push_back("C"); });
    f.connect();
    KC_CHECK_EQ(order, (std::vector<std::string>{"A", "C", "B"}));
}

KC_TEST(mcu_connect_pin_alias_crc) {
    McuFixture f(kMain);
    f.identify();
    McuModel& m = f.mcu();
    f.printer->pins().get_pin_resolver("mcu").alias_pin("x_dir_pin", "PE1");
    m.create_oid();
    m.add_config_cmd("config_digital_out oid=0 pin=x_dir_pin value=0 default_value=0 max_duration=0");
    f.connect();
    const std::vector<std::string> body = {"allocate_oids count=1", "config_digital_out oid=0 pin=PE1 value=0 default_value=0 max_duration=0"};
    // finalize_config is added after the rewrite and is not in the crc
    CHECK(sent_equals(m, {body[0], body[1], "finalize_config crc=" + std::to_string(crc_of(body))}));
}

KC_TEST(mcu_connect_error_mapping) {
    KC_CHECK_EQ(connect_error("config_digital_out oid=0 pin=NOPE value=0 default_value=0 max_duration=0"),
                std::string("config: Pin 'NOPE' is not a valid pin name on mcu 'mcu'"));
    KC_CHECK_EQ(connect_error("no_such_cmd oid=1"), std::string("protocol: mcu 'mcu': Unknown command: no_such_cmd"));
    // PH0 is reserved by the identify of the skr2 dictionary: the library's PinError reaches the sender as the kc PinError
    KC_CHECK_EQ(connect_error("config_digital_out oid=0 pin=PH0 value=0 default_value=0 max_duration=0"), std::string("pin: pin PH0 is reserved for crystal"));
    // an enumeration other than pin: the text as it is (no prefix, F1 7), with the two fields
    KC_CHECK_EQ(connect_error("spi_set_bus oid=0 spi_bus=NOSUCH mode=3 rate=5000000"),
                std::string("enumeration: Unknown value 'NOSUCH' in enumeration 'spi_bus' [spi_bus][NOSUCH]"));
}

KC_TEST(mcu_connect_get_config_lookup_first) {
    McuFixture f(kMain, edit_dict(skr2_json(), [](nlohmann::json& j) { j["commands"].erase("get_config"); }));
    f.identify();
    McuModel& m = f.mcu();
    bool ran = false;
    m.register_config_callback([&ran] { ran = true; });
    m.add_config_cmd("config_trsync oid=0");
    KC_CHECK_EQ(connect_thrown([&] { f.connect(); }), std::string("protocol: mcu 'mcu': Unknown command: get_config"));
    CHECK(!ran);
    CHECK(m.sink().records().empty());
}

KC_TEST(mcu_connect_too_few_moves) {
    {
        McuFixture f(kMain);
        f.identify();
        for (int i = 0; i < 499; i++) f.mcu().request_move_queue_slot();
        KC_CHECK_EQ(connect_thrown([&] { f.connect(); }), std::string());
    }
    McuFixture g(kMain);
    g.identify();
    for (int i = 0; i < 501; i++) g.mcu().request_move_queue_slot();   // move_count is 500 in file mode
    KC_CHECK_EQ(connect_thrown([&] { g.connect(); }), std::string("mcu: Too few moves available on MCU 'mcu'"));
}

KC_TEST(mcu_connect_ready_returns) {
    McuFixture f(kMain);
    f.identify();
    f.connect();
    KC_CHECK_EQ(what_of([&] { f.printer->send_event("klippy:ready"); }), std::string());   // MCU._ready returns at once in file mode
}
