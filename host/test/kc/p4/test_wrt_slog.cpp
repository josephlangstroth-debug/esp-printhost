// SPDX-License-Identifier: GPL-3.0-only
// SLog, the S record line (contract 4.5, 5.1): key order i, cmd, status, pt, cpos, cfg; cmd upper-cased; one row plus a newline per record on write.
#include "../kctest.h"
#include "p4_testenv.h"
#include "wrt_testenv.h"
#include <cstdio>
#include <string>
#include <ph/kc/chan_s.h>
#include <ph/kc/status.h>
using namespace ph::kc;

namespace { StatusVal st() { StatusVal t = StatusVal::dict(); t.set("print_time", StatusVal::real(0.25)).set("stalls", StatusVal::integer(0)); StatusVal d = StatusVal::dict(); d.set("toolhead", t); return d; }
  const char* const kCfg = "f9d9555b2a2aca14771aa1f499577273be9b308a586d13a1c23954a98ef29577"; }
// lines() returns a copy, so a line is taken as a std::string value before KC_CHECK_EQ binds it (a reference into the temporary vector would dangle)
KC_TEST(p4wrt_s_record_line_shape) { chan::SLog s; s.record(2, "G1", st(), StatusVal::real(0.25), StatusVal::coord(50, 0, 0, 0), kCfg);
  KC_CHECK_EQ(std::string(s.lines().at(0)), wr_S("{\"i\":2,\"cmd\":\"G1\",\"status\":{\"toolhead\":{\"print_time\":{\"f\":\"0x1.0000000000000p-2\"},\"stalls\":0}},\"pt\":{\"f\":\"0x1.0000000000000p-2\"},\"cpos\":[{\"f\":\"0x1.9000000000000p+5\"},{\"f\":\"0x0.0p+0\"},{\"f\":\"0x0.0p+0\"},{\"f\":\"0x0.0p+0\"}],\"cfg\":\"f9d9555b2a2aca14771aa1f499577273be9b308a586d13a1c23954a98ef29577\"}")); KC_CHECK_EQ(s.size(), size_t{1}); }
KC_TEST(p4wrt_s_record_null_toolhead_and_cmd_upper) { chan::SLog s; s.record(0, "g90", StatusVal::dict(), StatusVal::none(), StatusVal::none(), kCfg); s.record(3, "", StatusVal::dict(), StatusVal::none(), StatusVal::none(), kCfg);
  KC_CHECK_EQ(std::string(s.lines().at(0)), wr_S("{\"i\":0,\"cmd\":\"G90\",\"status\":{},\"pt\":null,\"cpos\":null,\"cfg\":\"f9d9555b2a2aca14771aa1f499577273be9b308a586d13a1c23954a98ef29577\"}"));   // hooks.py _write_s: cmd.upper()
  KC_CHECK_EQ(s.lines().at(1).substr(0, 22), wr_S("{\"i\":3,\"cmd\":\"\",\"statu")); }
KC_TEST(p4wrt_s_enable_default_off) { chan::SLog s; KC_CHECK_EQ(s.enabled(), false); s.enable(true); KC_CHECK_EQ(s.enabled(), true); s.enable(false); KC_CHECK_EQ(s.enabled(), false); }
KC_TEST(p4wrt_s_record_write_jsonl) { chan::SLog s; s.record(0, "G90", StatusVal::dict(), StatusVal::none(), StatusVal::none(), kCfg); s.record(1, "G1", st(), StatusVal::none(), StatusVal::none(), kCfg);
  std::FILE* f = std::tmpfile(); s.write_jsonl(f); std::rewind(f); char b[4096]; size_t n = std::fread(b, 1, sizeof b, f); std::fclose(f);
  KC_CHECK_EQ(std::string(b, n), s.lines().at(0) + "\n" + s.lines().at(1) + "\n"); }   // each row then a newline, like KLog
