// SPDX-License-Identifier: GPL-3.0-only
// The JSON, E and K channel writers of the core track (contract 4.13 and 5.3): json_str, json_real, json_pyval, one row of every E kind,
// the index shift of EventLog::drop, and the K rows, in memory and in the written file.
#include "../kctest.h"
#include <ph/kc/chan_e.h>
#include <ph/kc/chan_json.h>
#include <ph/kc/chan_k.h>
#include <ph/kc/clock.h>
#include <ph/kc/pyval.h>
#include <cstdio>
#include <string>
#include <vector>

using namespace ph::kc;
using namespace ph::kc::chan;

namespace {

// everything written into f since it was opened (f is rewound first)
std::string slurp(std::FILE* f) {
    std::string s; char b[256]; std::rewind(f);
    for (size_t n; (n = std::fread(b, 1, sizeof b, f)) > 0;) s.append(b, n);
    return s;
}

}  // namespace

KC_TEST(core_chan_json_str_escapes) { std::string o; json_str(o, "a\"b\\c\n\r\t\b\f"); KC_CHECK_EQ(o, std::string("\"a\\\"b\\\\c\\n\\r\\t\\b\\f\""));
  o.clear(); json_str(o, std::string("\x01") + "\x7f" + "\xc3\xa9" + "\xf0\x9f\x98\x80"); KC_CHECK_EQ(o, std::string("\"\\u0001\\u007f\\u00e9\\ud83d\\ude00\""));   // json.dumps ensure_ascii escapes every code point outside 0x20-0x7e: lower-case hex, DEL as \u007f, UTF-16 surrogate pair
  o.clear(); json_str(o, " ~"); KC_CHECK_EQ(o, std::string("\" ~\"")); }   // the two ends of the literal range stay unescaped
KC_TEST(core_chan_json_real_hex) { auto j = [](double v) { std::string o; json_real(o, v); return o; };
  KC_CHECK_EQ(j(3.0), std::string("{\"f\":\"0x1.8000000000000p+1\"}")); KC_CHECK_EQ(j(0.0), std::string("{\"f\":\"0x0.0p+0\"}")); KC_CHECK_EQ(j(-0.0), std::string("{\"f\":\"-0x0.0p+0\"}"));
  KC_CHECK_EQ(j(kNever), std::string("{\"f\":\"0x1.1c37937e08000p+53\"}")); }   // contract 5.3 NEVER
KC_TEST(core_chan_json_pyval_encoding) { auto j = [](const PyVal& v) { std::string o; json_pyval(o, v); return o; };
  KC_CHECK_EQ(j(PyVal::none()), std::string("null")); KC_CHECK_EQ(j(PyVal::boolean(true)), std::string("true")); KC_CHECK_EQ(j(PyVal::integer(-42)), std::string("-42")); KC_CHECK_EQ(j(PyVal::str("x")), std::string("\"x\""));
  KC_CHECK_EQ(j(PyVal::tuple({PyVal::integer(1), PyVal::real(0.5), PyVal::tuple({})})), std::string("[1,{\"f\":\"0x1.0000000000000p-1\"},[]]")); }
KC_TEST(core_chan_e_row_shapes) { EventLog l;   // one row of every kind, in this order; i = 0..11
  l.timer("register", "ReactorCallback.invoke", 0.0); l.load_object("error_mcu", "error_mcu", "MCU.__init__"); l.load_hit("mcu", "Printer._read_config"); l.add_object("pins", "add_printer_objects");
  l.timer("unregister", "ReactorCallback.invoke", kNever); l.event_handler("klippy:connect", "MCU._connect"); l.send_event("klippy:mcu_identify", {"MCU._mcu_identify", "MCU._mcu_identify"});
  l.invoke("klippy:connect", "MCU._connect"); l.gcode_cmd("register", "M110", "GCodeDispatch.cmd_M110"); l.gcode_cmd("unregister", "M84", nullptr); l.shutdown("x"); l.config_end(1);
  auto r = l.lines(); KC_CHECK_EQ(r.size(), (size_t)12); KC_CHECK_EQ(l.size(), (size_t)12);
  KC_CHECK_EQ(r[0], std::string("{\"i\":0,\"ev\":\"timer\",\"op\":\"register\",\"owner\":\"ReactorCallback.invoke\",\"wake\":{\"f\":\"0x0.0p+0\"}}"));
  KC_CHECK_EQ(r[1], std::string("{\"i\":1,\"ev\":\"load_object\",\"name\":\"error_mcu\",\"module\":\"error_mcu\",\"by\":\"MCU.__init__\"}")); KC_CHECK_EQ(r[2], std::string("{\"i\":2,\"ev\":\"load_hit\",\"name\":\"mcu\",\"by\":\"Printer._read_config\"}"));
  KC_CHECK_EQ(r[3], std::string("{\"i\":3,\"ev\":\"add_object\",\"name\":\"pins\",\"by\":\"add_printer_objects\"}")); KC_CHECK_EQ(r[4], std::string("{\"i\":4,\"ev\":\"timer\",\"op\":\"unregister\",\"owner\":\"ReactorCallback.invoke\",\"wake\":{\"f\":\"0x1.1c37937e08000p+53\"}}"));
  KC_CHECK_EQ(r[5], std::string("{\"i\":5,\"ev\":\"event_handler\",\"event\":\"klippy:connect\",\"owner\":\"MCU._connect\"}")); KC_CHECK_EQ(r[6], std::string("{\"i\":6,\"ev\":\"send_event\",\"event\":\"klippy:mcu_identify\",\"handlers\":[\"MCU._mcu_identify\",\"MCU._mcu_identify\"]}"));
  KC_CHECK_EQ(r[7], std::string("{\"i\":7,\"ev\":\"invoke\",\"event\":\"klippy:connect\",\"owner\":\"MCU._connect\"}")); KC_CHECK_EQ(r[8], std::string("{\"i\":8,\"ev\":\"gcode_cmd\",\"op\":\"register\",\"cmd\":\"M110\",\"owner\":\"GCodeDispatch.cmd_M110\"}"));
  KC_CHECK_EQ(r[9], std::string("{\"i\":9,\"ev\":\"gcode_cmd\",\"op\":\"unregister\",\"cmd\":\"M84\",\"owner\":null}")); KC_CHECK_EQ(r[10], std::string("{\"i\":10,\"ev\":\"shutdown\",\"msg\":\"x\"}")); KC_CHECK_EQ(r[11], std::string("{\"i\":11,\"ev\":\"config_end\",\"k\":1}"));
  std::FILE* f = std::tmpfile(); CHECK(f != nullptr); if (!f) return; l.write_jsonl(f); std::string want; for (const std::string& line : r) want += line + "\n"; KC_CHECK_EQ(slurp(f), want); std::fclose(f); }
KC_TEST(core_chan_e_drop_shifts_rows) { EventLog l; l.timer("register", "A", 0.0); size_t h = l.load_object("x", "x", "S.s"); l.event_handler("e", "O.o"); l.drop(h);   // hooks.py `del events[k]`
  auto r = l.lines(); KC_CHECK_EQ(r.size(), (size_t)2); KC_CHECK_EQ(r[1], std::string("{\"i\":1,\"ev\":\"event_handler\",\"event\":\"e\",\"owner\":\"O.o\"}")); }
KC_TEST(core_chan_k_rows_and_file) { KLog k; k.write("// Klipper state: Ready", -1); k.write("x\"y", 3); KC_CHECK_EQ(k.size(), (size_t)2); auto kl = k.lines();
  KC_CHECK_EQ(kl[0], std::string("{\"i\":0,\"g\":-1,\"text\":\"// Klipper state: Ready\"}")); KC_CHECK_EQ(kl[1], std::string("{\"i\":1,\"g\":3,\"text\":\"x\\\"y\"}"));
  std::FILE* f = std::tmpfile(); CHECK(f != nullptr); if (!f) return; k.write_jsonl(f); KC_CHECK_EQ(slurp(f), kl[0] + "\n" + kl[1] + "\n"); std::fclose(f); }
