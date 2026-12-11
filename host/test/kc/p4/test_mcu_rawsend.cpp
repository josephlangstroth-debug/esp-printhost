// SPDX-License-Identifier: GPL-3.0-only
// Plan 3 U.5 (contract 4.12, 4.5, 5.2): McuModel::raw_send, the one funnel of serialhdl.SerialReader.send (serialhdl.py:256-258): the tape row
// serialqueue_send with the pre-clamp clocks, then the sink. Its two callers are CommandWrapper::send and the config and init lines of the connect handler.
#include "../kctest.h"
#include "mcu_testenv.h"
#include <cstddef>
#include <cstdint>
#include <string>

using namespace ph::kc;

namespace {
McuMsg mc_msg(McuModel& m, const char* text, uint64_t mn, uint64_t rq) { McuMsg g; std::string err; CommandEncoder(m.dictionary()).create_command(text, g.bytes, &err); g.cq = 0; g.min_clock = mn; g.req_clock = rq; return g; }
const std::string kRow = "\"fn\":\"serialqueue_send\",\"a\":[\"serialqueue:0\",\"command_queue:0\",";
}

KC_TEST(p4mcu_rawsend_reaches_sink_unchanged) {   // the sink takes the pre-clamp clocks and from_python (mcu_msg.h)
  McFixture f(kMcMain); f.identify(); McuModel& m = f.mcu(); McuMsg g = mc_msg(m, "allocate_oids count=3", 5, 9); m.raw_send(g);
  KC_CHECK_EQ(m.sink().records().size(), (size_t)1); CHECK(mc_msg_is(m, m.sink().records()[0], "allocate_oids count=3", 5, 9, 0));
}
KC_TEST(p4mcu_rawsend_tape_row_values) {
  McFixture f(kMcMain, true); f.identify(); McuModel& m = f.mcu(); McuMsg g = mc_msg(m, "allocate_oids count=3", 5, 9); m.raw_send(g);
  const auto rows = f.tape(); CHECK(!rows.empty()); if (rows.empty()) return;
  KC_CHECK_EQ(mc_body(rows.back()), kRow + "[8,3],2,5,9,0]}");
}
KC_TEST(p4mcu_rawsend_command_wrapper_clocks) {   // CommandWrapper::send reaches the funnel with its own minclock and reqclock
  McFixture f(kMcMain, true); f.identify(); McuModel& m = f.mcu(); CommandWrapper w = m.lookup_command("queue_digital_out oid=%c clock=%u on_ticks=%u");
  w.send({CmdValue::Int(1), CmdValue::Int(50), CmdValue::Int(0)}, 7, 50);
  CHECK(mc_msg_is(m, m.sink().records().back(), "queue_digital_out oid=1 clock=50 on_ticks=0", 7, 50, 0));
  const auto rows = f.tape(); CHECK(!rows.empty()); if (rows.empty()) return;
  KC_CHECK_EQ(mc_body(rows.back()), kRow + "[15,1,50,0],4,7,50,0]}");
}
KC_TEST(p4mcu_rawsend_connect_rows_match_sink) {   // F7 3.10: m01's 21 serialqueue_send rows are its 21 C messages; one row per message, the first is allocate_oids
  McFixture f(kMcMain, true); f.identify(); f.connect(); size_t sends = 0; std::string first;
  for (const std::string& r : f.tape()) if (r.find("\"fn\":\"serialqueue_send\"") != std::string::npos) { if (!sends) first = mc_body(r); sends++; }
  KC_CHECK_EQ(sends, f.mcu().sink().records().size()); CHECK(sends > 0); KC_CHECK_EQ(first, kRow + "[8,0],2,0,0,0]}");
}
