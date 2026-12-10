// SPDX-License-Identifier: GPL-3.0-only
// TapeLog (contract 4.5, 5.2, D23): the header line, the event rows (n counts written rows, t is the hex text of the clock), Mute, write_jsonl;
// the Arg encodings, the handle table (per kind, in order of first appearance) and the call rows with their return forms.
#include "../kctest.h"
#include "p4_testenv.h"
#include "wrt_testenv.h"
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>
#include <ph/kc/chan_t.h>
using namespace ph::kc;
namespace {
using Arg = chan::TapeLog::Arg;
}  // namespace

// lines() returns a copy, so a line is taken as a std::string value before KC_CHECK_EQ binds it (a reference into the temporary vector would dangle)
// header: contract 5.2 / TAPE/m01 line 1; event rows: TAPE/m01 rows 88, 89, 180; 0x1.4000000000000p+2 is 5.0
KC_TEST(p4wrt_tape_header_and_disabled) { chan::TapeLog t; double now = 0.0; t.event("READY"); t.gline(0);
  KC_CHECK_EQ(t.size(), size_t{0}); KC_CHECK_EQ(t.enabled(), false); KC_CHECK_EQ(t.lines().size(), size_t{0});
  t.begin("m01", "bce533cf2f7164a325407871c56ebced0b14c6c608361dc3adc3177959cc967a", [&] { return now; }); KC_CHECK_EQ(t.enabled(), true); KC_CHECK_EQ(t.size(), size_t{0});
  KC_CHECK_EQ(std::string(t.lines().at(0)), wr_S("{\"tape\":1,\"klipper\":\"2817b348e23c779b68ae5f27f2b9b9af8cfcf0da\",\"scenario\":\"m01\",\"python\":\"3.12.3\",\"dict_sha256\":\"bce533cf2f7164a325407871c56ebced0b14c6c608361dc3adc3177959cc967a\"}"));
  bool a = false, b = false; try { t.begin("m01", "x", [&] { return now; }); } catch (const std::logic_error&) { a = true; }                                  // a second begin
  chan::TapeLog u; try { u.begin("bad id\"", "x", [&] { return now; }); } catch (const std::invalid_argument&) { b = true; } KC_CHECK_EQ(a, true); KC_CHECK_EQ(b, true); }   // a scenario id is [A-Za-z0-9_.-]+
KC_TEST(p4wrt_tape_event_rows) { chan::TapeLog t; double now = 0.0; t.begin("m01", "x", [&] { return now; }); t.event("READY"); now = 5.0; t.gline(0); t.gline(1); t.event("DRAIN");
  KC_CHECK_EQ(t.lines(), (std::vector<std::string>{t.lines().at(0), wr_row(0, "0x0.0p+0", "\"ev\":\"READY\""), wr_row(1, "0x1.4000000000000p+2", "\"ev\":\"GLINE\",\"i\":0"), wr_row(2, "0x1.4000000000000p+2", "\"ev\":\"GLINE\",\"i\":1"), wr_row(3, "0x1.4000000000000p+2", "\"ev\":\"DRAIN\"")}));
  KC_CHECK_EQ(t.size(), size_t{4}); }
KC_TEST(p4wrt_tape_mute_counts_only_written_rows) { chan::TapeLog t; double now = 0.0; t.begin("m01", "x", [&] { return now; }); t.event("READY");
  { chan::TapeLog::Mute m1(t); t.event("A"); { chan::TapeLog::Mute m2(t); t.gline(0); } t.event("B"); KC_CHECK_EQ(t.size(), size_t{1}); }
  t.event("DRAIN"); KC_CHECK_EQ(std::string(t.lines().at(2)), wr_row(1, "0x0.0p+0", "\"ev\":\"DRAIN\"")); }   // no gap in n
KC_TEST(p4wrt_tape_write_jsonl) { chan::TapeLog t; double now = 0.0; t.begin("m01", "x", [&] { return now; }); t.event("READY");
  std::FILE* f = std::tmpfile(); t.write_jsonl(f); std::rewind(f); char b[1024]; size_t n = std::fread(b, 1, sizeof b, f); std::fclose(f); KC_CHECK_EQ(std::string(b, n), t.lines().at(0) + "\n" + t.lines().at(1) + "\n"); }
// call rows (TAPE/m01 rows 1, 37, 43, 53, 178 with n and the handle numbers as each test makes them); each line is taken as a std::string value, as above
KC_TEST(p4wrt_tape_call_serialqueue_send_row) { chan::TapeLog t; double now = 0.0; t.begin("m01", "x", [&] { return now; }); for (int k = 0; k < 53; k++) t.event("X");
  int sq = 0, cq = 0; const uint8_t m[2] = {8, 16}; t.call("serialqueue_send", {Arg::h("serialqueue", &sq), Arg::h("command_queue", &cq), Arg::bytes(m, 2), Arg::i(2), Arg::u(0), Arg::u(0), Arg::u(0)});
  KC_CHECK_EQ(std::string(t.lines().at(54)), wr_S("{\"n\":53,\"t\":\"0x0.0p+0\",\"fn\":\"serialqueue_send\",\"a\":[\"serialqueue:0\",\"command_queue:0\",[8,16],2,0,0,0]}")); }   // TAPE/m01 row 53
KC_TEST(p4wrt_tape_arg_encodings) { chan::TapeLog t; double now = 0.0; t.begin("x", "x", [&] { return now; }); const uint8_t b[2] = {8, 16}; const uint32_t w[2] = {1, 4294967295u}; const double d[2] = {0.5, 2.0}; const double inf = std::numeric_limits<double>::infinity();
  t.call("f", {Arg::i(-1), Arg::u(18446744073709551615ull), Arg::ch('x'), Arg::d(3.0), Arg::d(0.0), Arg::d(-0.0), Arg::d(inf), Arg::d(-inf), Arg::d(std::numeric_limits<double>::quiet_NaN()), Arg::bytes(b, 2), Arg::bytes(b, 0), Arg::u32s(w, 2), Arg::dbls(d, 2), Arg::buf(64), Arg::h("trapq", nullptr)});
  KC_CHECK_EQ(std::string(t.lines().at(1)), wr_row(0, "0x0.0p+0", "\"fn\":\"f\",\"a\":[-1,18446744073709551615,120,\"0x1.8000000000000p+1\",\"0x0.0p+0\",\"-0x0.0p+0\",\"inf\",\"-inf\",\"nan\",[8,16],[],[1,4294967295],[\"0x1.0000000000000p-1\",\"0x1.0000000000000p+1\"],{\"buf\":64},null]")); }
KC_TEST(p4wrt_tape_handles_first_appearance) { chan::TapeLog t; double now = 0.0; t.begin("x", "x", [&] { return now; }); int x0 = 0, x1 = 0, x2 = 0; const void* hs[2] = {&x2, &x0};
  t.call("f", {Arg::h("trapq", &x0), Arg::h("trapq", &x1), Arg::h("stepcompress", &x2), Arg::h("trapq", &x0), Arg::h("stepcompress", &x0)}); t.call("g", {Arg::handles("stepcompress", hs, 2)});
  KC_CHECK_EQ(std::string(t.lines().at(1)), wr_row(0, "0x0.0p+0", "\"fn\":\"f\",\"a\":[\"trapq:0\",\"trapq:1\",\"stepcompress:0\",\"trapq:0\",\"stepcompress:1\"]")); KC_CHECK_EQ(std::string(t.lines().at(2)), wr_row(1, "0x0.0p+0", "\"fn\":\"g\",\"a\":[[\"stepcompress:0\",\"stepcompress:1\"]]")); }
KC_TEST(p4wrt_tape_return_forms) { chan::TapeLog t; double now = 0.0; t.begin("x", "x", [&] { return now; }); int ss = 0, sk = 0, td = 0, cq0 = 0, cq1 = 0, sq = 0, tdm = 0, y = 0;
  t.call_i("steppersync_flush", {Arg::h("steppersync", &ss), Arg::u(322000000), Arg::u(0)}, 0); t.call_d("itersolve_get_commanded_pos", {Arg::h("stepper_kinematics", &sk)}, 0.0); t.call("trdispatch_stop", {Arg::h("trdispatch", &td)});
  t.call_new("serialqueue_alloc_commandqueue", {}, "command_queue", &cq0); t.call_new("serialqueue_alloc_commandqueue", {}, "command_queue", &cq1);
  t.call_new("trdispatch_mcu_alloc", {Arg::h("trdispatch", &td), Arg::h("serialqueue", &sq), Arg::h("command_queue", &cq1), Arg::u(2), Arg::u(28), Arg::u(27), Arg::u(4294967279u)}, "trdispatch_mcu", &tdm);
  t.call_new("trapq_alloc", {}, "trapq", nullptr); const auto L = t.lines();
  KC_CHECK_EQ(L.at(1), wr_row(0, "0x0.0p+0", "\"fn\":\"steppersync_flush\",\"a\":[\"steppersync:0\",322000000,0],\"r\":0")); KC_CHECK_EQ(L.at(2), wr_row(1, "0x0.0p+0", "\"fn\":\"itersolve_get_commanded_pos\",\"a\":[\"stepper_kinematics:0\"],\"r\":\"0x0.0p+0\""));
  KC_CHECK_EQ(L.at(3), wr_row(2, "0x0.0p+0", "\"fn\":\"trdispatch_stop\",\"a\":[\"trdispatch:0\"]")); KC_CHECK_EQ(L.at(4), wr_row(3, "0x0.0p+0", "\"fn\":\"serialqueue_alloc_commandqueue\",\"a\":[],\"r\":\"command_queue:0\""));
  KC_CHECK_EQ(L.at(6), wr_row(5, "0x0.0p+0", "\"fn\":\"trdispatch_mcu_alloc\",\"a\":[\"trdispatch:0\",\"serialqueue:0\",\"command_queue:1\",2,28,27,4294967279],\"r\":\"trdispatch_mcu:0\""));   // TAPE/m01 row 43
  KC_CHECK_EQ(L.at(7), wr_row(6, "0x0.0p+0", "\"fn\":\"trapq_alloc\",\"a\":[],\"r\":null"));   // a null return enters no handle
  bool threw = false; t.call_new("trapq_alloc", {}, "trapq", &y); try { t.call_new("trapq_alloc", {}, "trapq", &y); } catch (const std::logic_error&) { threw = true; } KC_CHECK_EQ(threw, true); KC_CHECK_EQ(t.size(), size_t{8}); }   // an address returned twice aliases two handles
KC_TEST(p4wrt_tape_mute_and_disabled_skip_handles) { chan::TapeLog off; int z = 0; off.call("f", {Arg::h("trapq", &z)}); off.call_new("trapq_alloc", {}, "trapq", &z); KC_CHECK_EQ(off.size(), size_t{0});   // a log that was never begun ignores every call
  chan::TapeLog t; double now = 0.0; t.begin("x", "x", [&] { return now; }); int p = 0; { chan::TapeLog::Mute m(t); t.call("f", {Arg::h("trapq", &p)}); t.call_new("trapq_alloc", {}, "trapq", &p); }
  KC_CHECK_EQ(t.size(), size_t{0}); t.call("g", {Arg::h("trapq", &p)}); KC_CHECK_EQ(std::string(t.lines().at(1)), wr_row(0, "0x0.0p+0", "\"fn\":\"g\",\"a\":[\"trapq:0\"]")); }   // a muted call creates no handle and uses no n
