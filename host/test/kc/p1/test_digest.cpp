// SPDX-License-Identifier: GPL-3.0-only
// Task P1.14: Digest (D_pay, D_full, D_batch), unit prefix digest_ (contract sections 3.6 and 4.8).
#include "../kctest.h"
#include <ph/kc/digest.h>
#include <ph/kc/mcu_msg.h>
#include <ph/kc/sha256.h>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

using namespace ph::kc;
using bytes = std::vector<uint8_t>;

namespace {

const char* const kEmptySha = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";

std::string sha_of(const bytes& b) { return sha256_hex(b.data(), b.size()); }

McuMsg make(const bytes& payload, uint64_t min_clock = 0, uint64_t req_clock = 0) {
    McuMsg m;
    m.bytes = payload;
    m.min_clock = min_clock;
    m.req_clock = req_clock;
    m.from_python = false;
    return m;
}

// queue_step interval=12345 with the given count and add bytes (msgid 22, oid 3)
const bytes kQueueStepCount4 = {0x16, 0x03, 0x80, 0xe0, 0x39, 0x04, 0x00};   // count 4, add 0
const bytes kQueueStepCount3 = {0x16, 0x03, 0x80, 0xe0, 0x39, 0x03, 0x7d};   // count 3, add -3
const bytes kSetDir = {0x15, 0x03, 0x01};                                    // set_next_step_dir oid=3 dir=1

}  // namespace

KC_TEST(digest_record_layout) {
    Digest d;
    McuMsg m;
    m.bytes = {0x16, 0x03, 0x80, 0xe0, 0x39, 0x04, 0x00};
    m.min_clock = 1;
    m.req_clock = 2;
    d.add(m);
    KC_CHECK_EQ(d.d_pay_hex(), sha_of(bytes{7, 0x16, 0x03, 0x80, 0xe0, 0x39, 0x04, 0x00}));
    KC_CHECK_EQ(d.d_full_hex(), sha_of(bytes{7, 0x16, 0x03, 0x80, 0xe0, 0x39, 0x04, 0x00, 1, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0}));
    KC_CHECK_EQ(d.d_batch_hex(), d.d_pay_hex());   // no end_batch yet: D_batch is the D_pay stream
    KC_CHECK_EQ(d.msgs, 1u);
}

KC_TEST(digest_full_clocks_little_endian_64_bit) {
    Digest d;
    d.add(make({0x01, 0x02}, 0x0102030405060708ull, 0xfffffffffffffff1ull));   // clocks above 2^32 use all eight bytes
    KC_CHECK_EQ(d.d_pay_hex(), sha_of(bytes{2, 0x01, 0x02}));
    KC_CHECK_EQ(d.d_full_hex(), sha_of(bytes{2, 0x01, 0x02, 8, 7, 6, 5, 4, 3, 2, 1, 0xf1, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}));
}

KC_TEST(digest_empty_stream) {
    Digest d;
    KC_CHECK_EQ(d.d_pay_hex(), kEmptySha);
    KC_CHECK_EQ(d.d_full_hex(), kEmptySha);
    KC_CHECK_EQ(d.d_batch_hex(), kEmptySha);
    KC_CHECK_EQ(d.msgs, 0u);
}

KC_TEST(digest_batch_marker) {
    const bytes a = {0x16, 0x03, 0x04}, b = {0x15, 0x03, 0x01, 0x09};
    Digest d;
    d.add(make(a, 5, 6));
    d.end_batch();
    d.add(make(b, 7, 8));
    d.end_batch();
    KC_CHECK_EQ(d.d_batch_hex(), sha_of(bytes{3, 0x16, 0x03, 0x04, 0xFF, 4, 0x15, 0x03, 0x01, 0x09, 0xFF}));
    KC_CHECK_EQ(d.d_pay_hex(), sha_of(bytes{3, 0x16, 0x03, 0x04, 4, 0x15, 0x03, 0x01, 0x09}));   // D_pay ignores the batch marker
    KC_CHECK_EQ(d.d_full_hex(), sha_of(bytes{3, 0x16, 0x03, 0x04, 5, 0, 0, 0, 0, 0, 0, 0, 6, 0, 0, 0, 0, 0, 0, 0,
                                             4, 0x15, 0x03, 0x01, 0x09, 7, 0, 0, 0, 0, 0, 0, 0, 8, 0, 0, 0, 0, 0, 0, 0}));   // and so does D_full
    KC_CHECK_EQ(d.msgs, 2u);
}

KC_TEST(digest_batch_with_several_messages_marks_the_end_only) {
    Digest d;
    d.add(make({0x01}));
    d.add(make({0x02}));
    d.end_batch();
    KC_CHECK_EQ(d.d_batch_hex(), sha_of(bytes{1, 0x01, 1, 0x02, 0xFF}));
}

KC_TEST(digest_hex_is_repeatable_and_does_not_end_the_stream) {
    Digest d;
    d.add(make({0x01, 0x02}));
    const std::string first = d.d_pay_hex();
    KC_CHECK_EQ(d.d_pay_hex(), first);   // finalising a copy leaves the running state alone
    d.add(make({0x03}));
    KC_CHECK_EQ(d.d_pay_hex(), sha_of(bytes{2, 0x01, 0x02, 1, 0x03}));
    CHECK(d.d_pay_hex() != first);
}

KC_TEST(digest_counts_with_tags) {
    Digest d;
    d.set_tags(22, 21);
    d.add(make(kQueueStepCount4, 1, 2));
    d.add(make(kQueueStepCount3));
    d.add(make(kSetDir));
    KC_CHECK_EQ(d.msgs, 3u);
    KC_CHECK_EQ(d.queue_step, 2u);
    KC_CHECK_EQ(d.set_next_step_dir, 1u);
    KC_CHECK_EQ(d.steps, 7u);
}

KC_TEST(digest_counts_nothing_but_msgs_without_tags) {
    Digest d;
    d.add(make(kQueueStepCount4));
    d.add(make(kSetDir));
    KC_CHECK_EQ(d.msgs, 2u);
    KC_CHECK_EQ(d.queue_step, 0u);
    KC_CHECK_EQ(d.set_next_step_dir, 0u);
    KC_CHECK_EQ(d.steps, 0u);
}

KC_TEST(digest_counts_ignore_other_msgids_and_malformed_queue_steps) {
    Digest d;
    d.set_tags(22, 21);
    d.add(make({0x17, 0x03, 0x04, 0x05, 0x06, 0x07}));   // msgid 23: neither tag
    d.add(make({0x16, 0x03, 0x80}));                     // queue_step cut inside the interval: counts as a message, not as a queue_step
    d.add(make({}));                                     // an empty payload has no msgid
    KC_CHECK_EQ(d.msgs, 3u);
    KC_CHECK_EQ(d.queue_step, 0u);
    KC_CHECK_EQ(d.set_next_step_dir, 0u);
    KC_CHECK_EQ(d.steps, 0u);
}

KC_TEST(digest_counts_use_multi_byte_msgid_and_wide_count) {
    Digest d;
    d.set_tags(200, 300);   // msgids above 95 take two VLQ bytes
    d.add(make({0x81, 0x48, 0x03, 0x01, 0xa0, 0x20, 0x00}));   // msgid 200, oid 3, interval 1, count 4128, add 0
    d.add(make({0x82, 0x2c, 0x03, 0x01}));                     // msgid 300 = set_next_step_dir
    KC_CHECK_EQ(d.queue_step, 1u);
    KC_CHECK_EQ(d.steps, 4128u);
    KC_CHECK_EQ(d.set_next_step_dir, 1u);
}

KC_TEST(digest_reset) {
    Digest d;
    d.set_tags(22, 21);
    d.add(make(kQueueStepCount4, 1, 2));
    d.add(make(kSetDir));
    d.end_batch();
    CHECK(d.d_pay_hex() != kEmptySha);
    d.reset();
    KC_CHECK_EQ(d.msgs, 0u);
    KC_CHECK_EQ(d.queue_step, 0u);
    KC_CHECK_EQ(d.set_next_step_dir, 0u);
    KC_CHECK_EQ(d.steps, 0u);
    KC_CHECK_EQ(d.d_pay_hex(), kEmptySha);
    KC_CHECK_EQ(d.d_full_hex(), kEmptySha);
    KC_CHECK_EQ(d.d_batch_hex(), kEmptySha);
    // the next case starts clean and counts again
    d.add(make(kQueueStepCount3));
    KC_CHECK_EQ(d.d_pay_hex(), sha_of(bytes{7, 0x16, 0x03, 0x80, 0xe0, 0x39, 0x03, 0x7d}));
    KC_CHECK_EQ(d.queue_step, 1u);
    KC_CHECK_EQ(d.steps, 3u);
}

KC_TEST(digest_rejects_payload_longer_than_one_length_byte) {
    Digest d;
    bool threw = false;
    try { d.add(make(bytes(256, 0x01))); } catch (const std::length_error&) { threw = true; }
    CHECK(threw);
    KC_CHECK_EQ(d.msgs, 0u);   // nothing was hashed or counted
    KC_CHECK_EQ(d.d_pay_hex(), kEmptySha);
    d.add(make(bytes(255, 0x01)));   // the longest record that fits
    KC_CHECK_EQ(d.msgs, 1u);
}
