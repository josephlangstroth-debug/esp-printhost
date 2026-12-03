// SPDX-License-Identifier: GPL-3.0-only
// Task P1.11: McuMsg, McuSink and RecordingSink (contract section 3.4), unit prefix mcusink_.
#include "../kctest.h"
#include <ph/kc/mcu_msg.h>
#include <cstdint>
#include <string>
#include <vector>

using namespace ph::kc;

namespace {

McuMsg msg(const char* text, uint32_t cq = 0) {
    McuMsg m;
    m.cq = cq;
    m.bytes.assign(text, text + std::string(text).size());
    return m;
}

std::string bytes_of(const McuMsg& m) { return std::string(m.bytes.begin(), m.bytes.end()); }

}  // namespace

KC_TEST(mcusink_alloc_ids_dense) {
    RecordingSink s;
    KC_CHECK_EQ(s.alloc_command_queue(), 0u);
    KC_CHECK_EQ(s.alloc_command_queue(), 1u);
    KC_CHECK_EQ(s.alloc_command_queue(), 2u);
}

KC_TEST(mcusink_arrival_order_and_phase) {
    RecordingSink s;
    s.send(msg("a", 1));
    s.send(msg("b", 0));
    s.mark_ready();
    const McuMsg batch[2] = {msg("c", 0), msg("d", 0)};   // the batch call's cq names the queue of every member
    s.send_batch(2, batch, 2);
    s.send_one(0, msg("e", 0));
    const auto& r = s.records();
    KC_CHECK_EQ(r.size(), 5u);
    if (r.size() != 5) return;
    const char* want = "abcde";
    const char* phases = "CCRRR";
    const uint32_t cqs[5] = {1, 0, 2, 2, 0};
    for (size_t i = 0; i < 5; i++) {
        KC_CHECK_EQ(bytes_of(r[i].msg), std::string(1, want[i]));
        KC_CHECK_EQ(r[i].phase, phases[i]);
        KC_CHECK_EQ(r[i].msg.cq, cqs[i]);
    }
}

KC_TEST(mcusink_batch_marks_c_originated) {
    RecordingSink s;
    McuMsg py = msg("p");
    py.min_clock = 11; py.req_clock = 0x123456789abcdefULL; py.notify_id = 77; py.text = "txt";
    McuMsg c = msg("c");
    c.from_python = false; c.min_clock = 5; c.req_clock = 6; c.notify_id = 8;
    s.send(py);                 // from_python stays true
    s.send_one(0, py);          // stays true
    s.send_one(0, c);           // stays false
    McuMsg b1 = py, b2 = c;     // from_python true and false: both stored false
    b1.cq = 3; b2.cq = 3;
    const McuMsg batch[2] = {b1, b2};
    s.send_batch(3, batch, 2);
    const auto& r = s.records();
    KC_CHECK_EQ(r.size(), 5u);
    if (r.size() != 5) return;
    KC_CHECK_EQ(r[0].msg.from_python, true);
    KC_CHECK_EQ(r[1].msg.from_python, true);
    KC_CHECK_EQ(r[2].msg.from_python, false);
    KC_CHECK_EQ(r[3].msg.from_python, false);
    KC_CHECK_EQ(r[4].msg.from_python, false);
    KC_CHECK_EQ(r[3].msg.min_clock, 11ULL);
    KC_CHECK_EQ(r[3].msg.req_clock, 0x123456789abcdefULL);
    KC_CHECK_EQ(r[3].msg.notify_id, 77ULL);
    KC_CHECK_EQ(r[3].msg.text, std::string("txt"));
    KC_CHECK_EQ(bytes_of(r[3].msg), std::string("p"));
    KC_CHECK_EQ(r[4].msg.min_clock, 5ULL);
    KC_CHECK_EQ(r[4].msg.req_clock, 6ULL);
    KC_CHECK_EQ(r[4].msg.notify_id, 8ULL);
    KC_CHECK_EQ(r[0].msg.req_clock, 0x123456789abcdefULL);
}

KC_TEST(mcusink_case_stamp) {
    RecordingSink s;
    s.send(msg("a"));
    s.set_case(3);
    s.send(msg("b"));
    const McuMsg batch[1] = {msg("c")};
    s.send_batch(0, batch, 1);
    s.send_one(0, msg("d"));
    s.set_case(4);
    s.send(msg("e"));
    const auto& r = s.records();
    KC_CHECK_EQ(r.size(), 5u);
    if (r.size() != 5) return;
    KC_CHECK_EQ(r[0].case_id, (int64_t)-1);
    KC_CHECK_EQ(r[1].case_id, (int64_t)3);
    KC_CHECK_EQ(r[2].case_id, (int64_t)3);
    KC_CHECK_EQ(r[3].case_id, (int64_t)3);
    KC_CHECK_EQ(r[4].case_id, (int64_t)4);
}

KC_TEST(mcusink_fileoutput_flag) {
    KC_CHECK_EQ(RecordingSink().is_fileoutput(), true);
    KC_CHECK_EQ(RecordingSink(false).is_fileoutput(), false);
}

KC_TEST(mcusink_clock_est_stored) {
    RecordingSink s;
    KC_CHECK_EQ(s.clock_est() == nullptr, true);
    s.set_clock_est(16e6, 1.5, 24000000ULL, 0x100000000ULL);
    s.set_clock_est(17e6, 2.5, 25000000ULL, 0x200000000ULL);
    KC_CHECK_EQ(s.clock_est() == nullptr, false);
    if (!s.clock_est()) return;
    KC_CHECK_EQ(s.clock_est()->est_freq, 17e6);
    KC_CHECK_EQ(s.clock_est()->conv_time, 2.5);
    KC_CHECK_EQ(s.clock_est()->conv_clock, 25000000ULL);
    KC_CHECK_EQ(s.clock_est()->last_clock, 0x200000000ULL);
    KC_CHECK_EQ(s.records().empty(), true);
}

KC_TEST(mcusink_send_one_queue_from_call) {
    RecordingSink s;
    s.send_one(2, msg("a", 0));   // the call's cq names the queue, as for send_batch
    s.send(msg("b", 1));          // send has no cq argument: the message's own cq
    const auto& r = s.records();
    KC_CHECK_EQ(r.size(), 2u);
    if (r.size() != 2) return;
    KC_CHECK_EQ(r[0].msg.cq, 2u);
    KC_CHECK_EQ(r[1].msg.cq, 1u);
}
