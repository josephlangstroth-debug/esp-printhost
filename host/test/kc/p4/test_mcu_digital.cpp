// SPDX-License-Identifier: GPL-3.0-only
// Plan 3 U.3 (contract 4.12, 7.1): McuDigitalOut::set_digital (mcu.py:392-396). Values: the M records i=25 and i=1108 of the f3h1 probe (an inverted enable
// pin: value 1 gives on_ticks 0, value 0 gives on_ticks 1, min_clock is the previous clock of the pin, req_clock the clock) and Review Focus 3 (a clock
// beyond 2^35 encodes as PT_uint32.encode does, msgproto.py:42-47). The pin's own queue is ordinal 1, the default queue 0.
#include "../kctest.h"
#include "mcu_testenv.h"
#include <ph/kc/chan_m.h>
#include <ph/kc/chips.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/printer.h>
#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>

using namespace ph::kc;

KC_TEST(p4mcu_digital_set_digital_inverted_pin) {   // f3h1 i=25 (clock 48888000, on_ticks 0, min 0) then i=1108 (on_ticks 1, min = 48888000)
  McFixture f(kMcMain); f.identify(); McuModel& m = f.mcu();
  KcPinParams p = f.printer->pins().parse_pin("!PC13", true); McuDigitalOut d(m, p); f.connect();
  const size_t n0 = m.sink().records().size(); d.set_digital(48888000.5 / 168000000.0, 1); d.set_digital(2.5, 0);
  const auto& r = m.sink().records(); KC_CHECK_EQ(r.size(), n0 + 2);
  CHECK(mc_msg_is(m, r[n0], "queue_digital_out oid=0 clock=48888000 on_ticks=0", 0, 48888000, 1));
  CHECK(mc_msg_is(m, r[n0 + 1], "queue_digital_out oid=0 clock=420000000 on_ticks=1", 48888000, 420000000, 1));   // 2.5 * 168e6 is exact
}

KC_TEST(p4mcu_digital_set_digital_plain_pin_value_is_bool) {   // mcu.py:394 (not not value) ^ invert: 5 gives 1 on a plain pin
  McFixture f(kMcMain); f.identify(); McuModel& m = f.mcu();
  KcPinParams p = f.printer->pins().parse_pin("PC14", true); McuDigitalOut d(m, p); f.connect();
  const size_t n0 = m.sink().records().size(); d.set_digital(0.5, 5); d.set_digital(1.0, 0);
  const auto& r = m.sink().records(); KC_CHECK_EQ(r.size(), n0 + 2);
  CHECK(mc_msg_is(m, r[n0], "queue_digital_out oid=0 clock=84000000 on_ticks=1", 0, 84000000, 1));
  CHECK(mc_msg_is(m, r[n0 + 1], "queue_digital_out oid=0 clock=168000000 on_ticks=0", 84000000, 168000000, 1));
}

KC_TEST(p4mcu_digital_set_digital_clock_beyond_35_bits) {   // Review Focus 3: 1000.0 s is clock 168000000000, above 2^35; PT_uint32.encode (msgproto.py:42-47) keeps bits 28-34 in its first byte; min/req clocks stay exact 64-bit
  McFixture f(kMcMain); f.identify(); McuModel& m = f.mcu();
  KcPinParams p = f.printer->pins().parse_pin("PC14", true); McuDigitalOut d(m, p); f.connect();
  const size_t n0 = m.sink().records().size(); d.set_digital(1000.0, 1); d.set_digital(3000.0, 0);   // both products are exact doubles
  const auto& r = m.sink().records(); KC_CHECK_EQ(r.size(), n0 + 2);
  CHECK(mc_msg_is(m, r[n0], "queue_digital_out oid=0 clock=168000000000 on_ticks=1", 0, 168000000000, 1));
  CHECK(mc_msg_is(m, r[n0 + 1], "queue_digital_out oid=0 clock=504000000000 on_ticks=0", 168000000000, 504000000000, 1));
  CHECK(mc_payload_has(r[n0], {0xf1, 0xec, 0xd2, 0xa0, 0x00}));   // the clock VLQ of 168000000000: (v>>28)&0x7f|0x80 = 0xf1, then 0xec, 0xd2, 0xa0, and v&0x7f = 0x00
}

namespace {
// the M lines (contract 4.2) that write_m_jsonl makes of m's sink, one string per record
std::vector<std::string> mc_m_lines(McuModel& m) {
  std::vector<std::string> out;
  std::FILE* f = std::tmpfile();
  if (!f) return out;
  write_m_jsonl(f, m.sink(), m.dictionary());
  std::fflush(f);
  std::rewind(f);
  std::string text;
  char buf[4096];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
  std::fclose(f);
  for (size_t at = 0, nl; (nl = text.find('\n', at)) != std::string::npos; at = nl + 1) out.push_back(text.substr(at, nl - at));
  return out;
}
}  // namespace

KC_TEST(p4mcu_digital_m_record_keeps_64_bit_clock) {   // fuzz fm0001 D10 index 1: the reference M record of a Python send holds the Python int that
  // hooks.py captured at MessageFormat.encode (contract 4.2, 64-bit exact), 9435770708, not the 32-bit masked decode 845836116; the bytes are the reference's
  McFixture f(kMcMain); f.identify(); McuModel& m = f.mcu();
  KcPinParams p = f.printer->pins().parse_pin("!PC13", true); McuDigitalOut d(m, p); f.connect();
  const size_t n0 = m.sink().records().size(); d.set_digital(kMcPt, 1); d.set_digital(9435770708.5 / 168000000.0, 0);
  const auto& r = m.sink().records(); KC_CHECK_EQ(r.size(), n0 + 2);
  CHECK(mc_msg_is(m, r[n0 + 1], "queue_digital_out oid=0 clock=9435770708 on_ticks=1", 45360000, 9435770708, 1));
  CHECK(mc_payload_has(r[n0 + 1], {0xa3, 0x93, 0xa9, 0xde, 0x54}));   // the clock VLQ of fm0001's bytes 0f0aa393a9de5401
  const std::vector<std::string> lines = mc_m_lines(m); KC_CHECK_EQ(lines.size(), n0 + 2);
  if (lines.size() != n0 + 2) return;
  KC_CHECK_EQ(lines[n0].find("\"args\":[[\"oid\",0],[\"clock\",45360000],[\"on_ticks\",0]]") != std::string::npos, true);
  KC_CHECK_EQ(lines[n0 + 1].find("\"args\":[[\"oid\",0],[\"clock\",9435770708],[\"on_ticks\",1]]") != std::string::npos, true);
  KC_CHECK_EQ(lines[n0 + 1].find("\"min_clock\":45360000,\"req_clock\":9435770708") != std::string::npos, true);
  if (lines[n0 + 1].find("9435770708],") == std::string::npos) std::printf("p4mcu_digital_m_record_keeps_64_bit_clock: %s\n", lines[n0 + 1].c_str());
}
