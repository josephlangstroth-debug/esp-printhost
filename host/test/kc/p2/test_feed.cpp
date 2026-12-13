// SPDX-License-Identifier: GPL-3.0-only
// P2.2: Feed, the scripted pipe (unit prefix feed_).
#include "../kctest.h"
#include <ph/kc/clock.h>
#include <ph/kc/feed.h>
using namespace ph::kc;

KC_TEST(feed_pipe_semantics) {                 // Feed(t0=10, chunks, eof_at=2.0)
  Feed f(10.0, {{0.0, "ab"}, {0.5, "cd"}, {0.5, "ef"}, {2.0, "g"}}, 2.0); uint8_t b[16];
  CHECK(!f.readable(9.99)); CHECK(f.readable(10.0)); KC_CHECK_EQ(f.read(10.0, b, 16), (size_t)2); CHECK(!f.readable(10.0));
  KC_CHECK_BITS_EQ(f.next_arrival(10.0), 10.5); KC_CHECK_EQ(f.read(10.5, b, 3), (size_t)3); KC_CHECK_EQ(std::string((char*)b, 3), "cde");   // chunks concatenate like a pipe
  KC_CHECK_EQ(f.read(10.5, b, 16), (size_t)1); CHECK(!f.at_eof(11.0)); KC_CHECK_BITS_EQ(f.next_arrival(10.5), 12.0);
  KC_CHECK_EQ(f.read(12.0, b, 16), (size_t)1); CHECK(f.at_eof(12.0)); KC_CHECK_EQ(f.read(12.0, b, 16), (size_t)0); KC_CHECK_BITS_EQ(f.next_arrival(12.0), kNever);
}
KC_TEST(feed_eof_only_and_no_eof) {
  Feed e(1.0, {}, 0.25); KC_CHECK_BITS_EQ(e.next_arrival(1.0), 1.25); CHECK(!e.readable(1.0)); CHECK(e.readable(1.25) && e.at_eof(1.25));   // EOF counts as readable
  Feed n(0.0, {}, kNever); CHECK(!n.readable(1e9) && !n.at_eof(1e9)); KC_CHECK_BITS_EQ(n.next_arrival(0.0), kNever);
}
KC_TEST(feed_empty_chunk_is_an_arrival_stop) {
  Feed f(0.0, {{0.2, ""}, {0.5, "x"}}, kNever); uint8_t b[4];
  KC_CHECK_BITS_EQ(f.next_arrival(0.0), 0.2); CHECK(!f.readable(0.2)); KC_CHECK_BITS_EQ(f.next_arrival(0.2), 0.5); CHECK(f.readable(0.5)); KC_CHECK_EQ(f.read(0.5, b, 4), (size_t)1);
}
KC_TEST(feed_only_empty_chunks_then_eof) {
  Feed f(1.0, {{0.0, ""}, {0.3, ""}}, 0.3);
  CHECK(!f.readable(1.0)); KC_CHECK_BITS_EQ(f.next_arrival(1.0), 1.3); CHECK(f.readable(1.3) && f.at_eof(1.3));
}
