// SPDX-License-Identifier: GPL-3.0-only
// TapeLog, the writer core (contract 4.5, 5.2, D23): the header line, the event rows (n counts written rows, t is the hex text of the clock), Mute, write_jsonl.
#include "../kctest.h"
#include "p4_testenv.h"
#include "wrt_testenv.h"
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>
#include <ph/kc/chan_t.h>
using namespace ph::kc;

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
