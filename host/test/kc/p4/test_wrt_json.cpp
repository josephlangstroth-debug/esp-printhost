// SPDX-License-Identifier: GPL-3.0-only
// json_status, the status encoder (contract 4.8, 5): value encoding V of a StatusVal tree, insertion order by default, code point key order with sort_keys.
#include "../kctest.h"
#include "p4_testenv.h"
#include "wrt_testenv.h"
#include <limits>
#include <string>
#include <ph/kc/chan_json.h>
#include <ph/kc/status.h>
using namespace ph::kc;

namespace { std::string js(const StatusVal& v, bool sorted = false) { std::string o; chan::json_status(o, v, sorted); return o; } }

KC_TEST(p4wrt_json_kinds) {
  KC_CHECK_EQ(js(StatusVal::none()), wr_S("null")); KC_CHECK_EQ(js(StatusVal::boolean(true)), wr_S("true")); KC_CHECK_EQ(js(StatusVal::integer(-7)), wr_S("-7"));
  KC_CHECK_EQ(js(StatusVal::integer(0)), wr_S("0")); KC_CHECK_EQ(js(StatusVal::real(0.0)), wr_S("{\"f\":\"0x0.0p+0\"}"));   // an Int 0 and a real 0.0 differ
  KC_CHECK_EQ(js(StatusVal::real(3.0)), wr_S("{\"f\":\"0x1.8000000000000p+1\"}")); KC_CHECK_EQ(js(StatusVal::real(-0.0)), wr_S("{\"f\":\"-0x0.0p+0\"}"));
  KC_CHECK_EQ(js(StatusVal::real(std::numeric_limits<double>::infinity())), wr_S("{\"f\":\"inf\"}")); KC_CHECK_EQ(js(StatusVal::str("a\"b\n\xc3\xa9")), wr_S("\"a\\\"b\\n\\u00e9\""));
}
KC_TEST(p4wrt_json_containers) {
  StatusVal d = StatusVal::dict(); d.set("b", StatusVal::integer(1)).set("a", StatusVal::list().push(StatusVal::str("x")).push(StatusVal::none()));
  KC_CHECK_EQ(js(d), wr_S("{\"b\":1,\"a\":[\"x\",null]}")); KC_CHECK_EQ(js(StatusVal::dict()), wr_S("{}")); KC_CHECK_EQ(js(StatusVal::list()), wr_S("[]"));
  KC_CHECK_EQ(js(StatusVal::coord(50, 0, 0, 0)), wr_S("[{\"f\":\"0x1.9000000000000p+5\"},{\"f\":\"0x0.0p+0\"},{\"f\":\"0x0.0p+0\"},{\"f\":\"0x0.0p+0\"}]"));
}
KC_TEST(p4wrt_json_sort_keys) {   // json.dumps(sort_keys=True): code point order B (0x42) < _ (0x5f) < a (0x61) < e-acute (0xe9); lists keep their order
  StatusVal in = StatusVal::dict(); in.set("z", StatusVal::integer(1)).set("a", StatusVal::integer(2));
  StatusVal d = StatusVal::dict(); d.set("a", StatusVal::integer(1)).set("\xc3\xa9", StatusVal::integer(2)).set("_", StatusVal::integer(3)).set("B", StatusVal::integer(4)).set("l", StatusVal::list().push(in));
  KC_CHECK_EQ(js(d, true), wr_S("{\"B\":4,\"_\":3,\"a\":1,\"l\":[{\"a\":2,\"z\":1}],\"\\u00e9\":2}")); KC_CHECK_EQ(js(d), wr_S("{\"a\":1,\"\\u00e9\":2,\"_\":3,\"B\":4,\"l\":[{\"z\":1,\"a\":2}]}"));
}
