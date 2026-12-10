// SPDX-License-Identifier: GPL-3.0-only
// Plan 3 U.3 (contract 4.12, 7.1): McuDigitalOut::set_digital (mcu.py:392-396). Values: the M records i=25 and i=1108 of the f3h1 probe (an inverted enable
// pin: value 1 gives on_ticks 0, value 0 gives on_ticks 1, min_clock is the previous clock of the pin, req_clock the clock) and Review Focus 3 (a clock
// beyond 2^35 encodes as PT_uint32.encode does, msgproto.py:42-47). The pin's own queue is ordinal 1, the default queue 0.
#include "../kctest.h"
#include "mcu_testenv.h"
#include <ph/kc/chips.h>
#include <ph/kc/mcu_model.h>
#include <ph/kc/printer.h>
#include <cstddef>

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
