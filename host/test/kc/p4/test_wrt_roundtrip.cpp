// SPDX-License-Identifier: GPL-3.0-only
// The tape round trip (contract 5.2): the rows that TapeLog and the chelper seam write for plan 1's inline scene (3 mm at 0.0125 mm per step,
// 240 steps), with the explicit serialqueue_alloc row of mcu, READY, GLINE and DRAIN, replay through replay_tape with ok and the digest of the
// replayed class S messages equal to the digest of the same sequence run directly. No source edit: this proves W.3-W.7 together.
#include "../kctest.h"
#include "p4_testenv.h"
#include "wrt_testenv.h"
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>
#include <ph/kc/chan_t.h>
#include <ph/kc/chelper.h>
#include <ph/kc/digest.h>
#include <ph/kc/mcu_msg.h>
#include <ph/kc/replay.h>
using namespace ph::kc;

// replay_tape resets the Digest it is passed at the end of each case (finish_case), so the replayed digest is the copy taken in on_case_done
// (contract Changes 150); a tape without CASE rows is case 0, reported once at its end
KC_TEST(p4wrt_tape_roundtrip_replay) { RecordingSink sink; std::string text; size_t rows = 0; using namespace ph::kc::chelper; using Arg = chan::TapeLog::Arg;
  { chan::TapeLog tape; double now = 0.0; tape.begin("inline", "x", [&] { return now; }); set_tape_log(&tape);
    { SinkQueue q(sink); tape.call_new("serialqueue_alloc", {Arg::i(7), Arg::ch('f'), Arg::i(0)}, "serialqueue", q.raw()); Trapq tq; StepCompress sc(7); sc.fill(4200, 22, 21); sc.set_invert_sdir(0); StepperKinematics sk = StepperKinematics::cartesian('x'); sk.set_trapq(&tq); sk.set_stepcompress(&sc, 0.0125);
      StepperSync ss(q.raw(), {&sc}, 64); ss.set_time(0.0, 168e6); tape.event("READY"); sink.mark_ready(); now = 5.0; tape.gline(0); tq.append(1.0, 0.1, 0.2, 0.1, 0, 0, 0, 1, 0, 0, 0, 10, 100); sk.generate_steps(2.0); ss.flush(336000000, 0); tape.event("DRAIN"); }
    set_tape_log(nullptr); for (const std::string& l : tape.lines()) text += l + "\n"; rows = tape.size(); }
  Digest da; da.set_tags(22, 21); for (const auto& r : sink.records()) if (!r.msg.from_python) da.add(r.msg);   // the direct run's class S messages
  std::istringstream in(text); RecordingSink sink_b; Digest db; Digest dr; ReplayOptions o; o.on_case_done = [&](int64_t, const Digest& d) { db = d; };
  ReplayResult res = replay_tape(in, sink_b, &dr, o);
  KC_CHECK_EQ(res.ok, true); KC_CHECK_EQ(res.error, wr_S("")); KC_CHECK_EQ(res.exit_code, 0); KC_CHECK_EQ(res.rows, static_cast<uint64_t>(rows)); KC_CHECK_EQ(res.errorf_count, 0u);
  KC_CHECK_EQ(db.steps, uint64_t{240}); KC_CHECK_EQ(db.msgs, da.msgs); KC_CHECK_EQ(db.d_pay_hex(), da.d_pay_hex()); KC_CHECK_EQ(db.d_full_hex(), da.d_full_hex()); }
