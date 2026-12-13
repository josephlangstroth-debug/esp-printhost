// SPDX-License-Identifier: GPL-3.0-only
// U.5 (contract 4.12): CommandWrapper, QueryCommand and the three McuModel lookups; unit prefixes mcu_command_ and mcu_query_. Values: F1 5.3, 5.5 item 1,
// F1 7 ([p2]), the cmdenc vector of plan 1 (1c079ac6df877f), serialhdl.py:82-96 and msgproto.py:309-318.
#include "../kctest.h"
#include "mcu_testenv.h"
#include <ph/kc/cmdenc.h>
#include <ph/kc/errors.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/mcu_msg.h>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

// the class and text that f throws: "" when it throws nothing, "protocol: <what>" for a ProtocolError, "not ported: <what>" for a NotPortedError, "other: <what>" otherwise
std::string thrown_text(const std::function<void()>& f) {
    try { f(); }
    catch (const ProtocolError& e) { return std::string("protocol: ") + e.what(); }
    catch (const NotPortedError& e) { return std::string("not ported: ") + e.what(); }
    catch (const std::exception& e) { return std::string("other: ") + e.what(); }
    return std::string();
}

// the payload that create_command makes of a text, in the dictionary of m
std::vector<uint8_t> payload_of(McuModel& m, const std::string& text) {
    std::vector<uint8_t> out;
    std::string err;
    CommandEncoder enc(m.dictionary());
    if (!enc.create_command(text, out, &err)) std::printf("payload_of: \"%s\": %s\n", text.c_str(), err.c_str());
    return out;
}

}  // namespace

KC_TEST(mcu_command_lookup_texts) {
    McuFixture f(kTwo, skr2_json(), linux_json());
    f.identify();
    McuModel& m = f.mcu();
    McuModel& rpi = f.mcu("mcu rpi");
    KC_CHECK_EQ(thrown_text([&] { m.lookup_command("no_such_cmd oid=%c"); }), std::string("protocol: mcu 'mcu': Unknown command: no_such_cmd"));
    KC_CHECK_EQ(thrown_text([&] { rpi.lookup_command("no_such_cmd oid=%c"); }), std::string("protocol: mcu 'rpi': Unknown command: no_such_cmd"));
    KC_CHECK_EQ(thrown_text([&] { m.lookup_command("queue_digital_out oid=%c clock=%u on_ticks=%hu"); }),
                std::string("protocol: mcu 'mcu': Command format mismatch: queue_digital_out oid=%c clock=%u on_ticks=%hu vs queue_digital_out oid=%c clock=%u on_ticks=%u"));
    KC_CHECK_EQ(thrown_text([&] { m.lookup_command("queue_digital_out oid=%c clock=%u on_ticks=%u"); }), std::string());
    // before identify the dictionary is empty: every command is unknown
    McuFixture g(kMain);
    KC_CHECK_EQ(thrown_text([&] { g.mcu().lookup_command("emergency_stop"); }), std::string("protocol: mcu 'mcu': Unknown command: emergency_stop"));
}

KC_TEST(mcu_command_tags) {
    McuFixture f(kMain);
    f.identify();
    McuModel& m = f.mcu();
    CommandWrapper out = m.lookup_command("queue_digital_out oid=%c clock=%u on_ticks=%u");
    KC_CHECK_EQ(out.msgtag(), (uint32_t)15);
    KC_CHECK_EQ(m.lookup_command("trsync_set_timeout oid=%c clock=%u").msgtag(), (uint32_t)28);
    KC_CHECK_EQ(m.lookup_command("trsync_trigger oid=%c reason=%c").msgtag(), (uint32_t)27);
    // the id of trsync_state is -17: masked to 32 bits (F1 5.3 and 10.9)
    KC_CHECK_EQ(m.lookup_command("trsync_state oid=%c can_trigger=%c trigger_reason=%c clock=%u").msgtag(), (uint32_t)4294967279u);
    KC_CHECK_EQ(out.command_queue(), (uint32_t)0);
    KC_CHECK_EQ(m.lookup_command("trsync_trigger oid=%c reason=%c", 5).command_queue(), (uint32_t)5);
}

KC_TEST(mcu_command_send_record) {
    McuFixture f(kMain);
    f.identify();
    McuModel& m = f.mcu();
    CommandWrapper w = m.lookup_command("queue_digital_out oid=%c clock=%u on_ticks=%u", 2);
    CHECK(m.sink().records().empty());
    w.send({CmdValue::Int(17), CmdValue::Int(33600000), CmdValue::Int(1)}, 5, 33600000);
    KC_CHECK_EQ(m.sink().records().size(), (size_t)1);
    if (m.sink().records().size() != 1) return;
    const auto& r = m.sink().records().back();
    KC_CHECK_EQ(r.msg.cq, (uint32_t)2);
    KC_CHECK_EQ(r.msg.min_clock, (uint64_t)5);
    KC_CHECK_EQ(r.msg.req_clock, (uint64_t)33600000);
    KC_CHECK_EQ(r.msg.notify_id, (uint64_t)0);
    CHECK(r.msg.from_python);
    KC_CHECK_EQ(r.phase, 'C');
    CHECK(r.msg.bytes == payload_of(m, "queue_digital_out oid=17 clock=33600000 on_ticks=1"));
    // the defaults: minclock and reqclock 0, the default queue
    CommandWrapper d = m.lookup_command("trsync_trigger oid=%c reason=%c");
    d.send({CmdValue::Int(3), CmdValue::Int(4)});
    KC_CHECK_EQ(m.sink().records().size(), (size_t)2);
    if (m.sink().records().size() != 2) return;
    const auto& r2 = m.sink().records().back();
    KC_CHECK_EQ(r2.msg.cq, (uint32_t)0);
    KC_CHECK_EQ(r2.msg.min_clock, (uint64_t)0);
    KC_CHECK_EQ(r2.msg.req_clock, (uint64_t)0);
    CHECK(r2.msg.bytes == payload_of(m, "trsync_trigger oid=3 reason=4"));
    // a value that does not encode is msgproto's error behind the MCU prefix, and nothing is sent
    KC_CHECK_EQ(thrown_text([&] { d.send({CmdValue::Int(3)}); }), std::string("protocol: mcu 'mcu': Unable to encode: trsync_trigger"));
    KC_CHECK_EQ(m.sink().records().size(), (size_t)2);
}

KC_TEST(mcu_command_send_large_clock) {
    McuFixture f(kMain);
    f.identify();
    McuModel& m = f.mcu();
    CommandWrapper w = m.lookup_command("trsync_set_timeout oid=%c clock=%u");
    w.send({CmdValue::Int(7), CmdValue::Int(7127679999LL)}, 0, 7127679999ULL);
    KC_CHECK_EQ(m.sink().records().size(), (size_t)1);
    if (m.sink().records().size() != 1) return;
    const auto& r = m.sink().records().back();
    KC_CHECK_EQ(hex_bytes(r.msg.bytes), std::string("1c079ac6df877f"));
    KC_CHECK_EQ(r.msg.req_clock, (uint64_t)7127679999ULL);   // as given, before the clamp (P1C amendment 31)
    KC_CHECK_EQ(r.msg.min_clock, (uint64_t)0);
}

KC_TEST(mcu_command_try_lookup) {
    McuFixture f(kTwo, skr2_json(), linux_json());
    f.identify();
    McuModel& m = f.mcu();
    std::optional<CommandWrapper> stop = m.try_lookup_command("emergency_stop");
    CHECK(stop.has_value());
    CHECK(!m.try_lookup_command("no_such_cmd").has_value());
    CHECK(!m.try_lookup_command("queue_digital_out oid=%c clock=%u on_ticks=%hu").has_value());   // a mismatch is a ProtocolError too
    CHECK(m.try_lookup_command("reset").has_value());
    CHECK(!f.mcu("mcu rpi").try_lookup_command("reset").has_value());                                  // the linux dictionary has none
    if (!stop) return;
    KC_CHECK_EQ(thrown_text([&] { stop->send_wait_ack({}); }), std::string("not ported: CommandWrapper.send_wait_ack: plan 5"));
    CHECK(m.sink().records().empty());
}

KC_TEST(mcu_query_lookup_both) {
    McuFixture f(kTwo, skr2_json(), linux_json());
    f.identify();
    McuModel& m = f.mcu();
    const std::string resp = "config is_config=%c crc=%u is_shutdown=%c move_count=%hu";
    KC_CHECK_EQ(thrown_text([&] { m.lookup_query_command("get_config", resp); }), std::string());
    KC_CHECK_EQ(thrown_text([&] { m.lookup_query_command("get_config", resp, 4, 1, true); }), std::string());
    KC_CHECK_EQ(thrown_text([&] { m.lookup_query_command("get_config", "no_such_resp x=%c"); }), std::string("protocol: mcu 'mcu': Unknown command: no_such_resp"));
    KC_CHECK_EQ(thrown_text([&] { m.lookup_query_command("get_config", "config is_config=%c crc=%u"); }),
                std::string("protocol: mcu 'mcu': Command format mismatch: config is_config=%c crc=%u vs " + resp));
    KC_CHECK_EQ(thrown_text([&] { f.mcu("mcu rpi").lookup_query_command("no_such_cmd", resp); }), std::string("protocol: mcu 'rpi': Unknown command: no_such_cmd"));
    KC_CHECK_EQ(thrown_text([&] { m.lookup_query_command("get_config oid=%c", resp); }),
                std::string("protocol: mcu 'mcu': Command format mismatch: get_config oid=%c vs get_config"));
    QueryCommand q = m.lookup_query_command("get_config", resp);
    KC_CHECK_EQ(thrown_text([&] { q.send({}); }), std::string("not ported: QueryCommand.send: plan 5"));
    CHECK(m.sink().records().empty());
}
