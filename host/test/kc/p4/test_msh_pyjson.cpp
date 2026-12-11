// SPDX-License-Identifier: GPL-3.0-only
// msh: py_json (contract 4.18, K4): json.loads as CPython's json.decoder parses it, into a StatusVal (contract 4.1). B.1 pins loads; B.2 adds dumps; the
// final review adds the nesting cap of 32 (Changes 158) and, in its round 1, the writer's cap of 34 (kMaxNesting + 2).
#include "../kctest.h"
#include "msh_testenv.h"
#include "../../../src/kc/motion/py_json.h"
#include <string>
#include <ph/kc/status.h>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>

namespace {
using namespace ph::kc;
// what f throws: "command" for a CommandError of kc or of the library, "shell" for a NotPortedError, "other" for any other std::exception, "" for none
std::string ms_error_class(const std::function<void()>& f) {
  try { f(); } catch (const ph::gc::CommandError&) { return "command"; } catch (const CommandError&) { return "command"; } catch (const NotPortedError&) { return "shell"; } catch (const std::exception&) { return "other"; }
  return std::string();
}
}  // namespace

KC_TEST(p4msh_pyjson_int_float_kinds) {   // contract 4.18: 1 and 1.0 stay apart (value encoding V)
  auto k = [](const char* t) { return py_json_loads(t).kind(); };
  CHECK(k("1") == StatusVal::Kind::Int); CHECK(k("-0") == StatusVal::Kind::Int); CHECK(k("1.0") == StatusVal::Kind::Float); CHECK(k("1e0") == StatusVal::Kind::Float);
  StatusVal v = py_json_loads("[100,100.5]"); CHECK(v.items()[0].kind() == StatusVal::Kind::Int); KC_CHECK_EQ(v.items()[0].as_int(), (int64_t)100); KC_CHECK_BITS_EQ(v.items()[1].as_real(), 100.5);
  KC_CHECK_BITS_EQ(py_json_loads("0.1").as_real(), 0.1); KC_CHECK_BITS_EQ(py_json_loads("1E-2").as_real(), 0.01);
}
KC_TEST(p4msh_pyjson_strings_and_nonfinite) {   // CPython json.decoder: escapes, NaN and the infinities, whitespace, duplicate keys
  StatusVal v = py_json_loads(" {\"a\": [true, false, null, \"x\\u00e9\\n\"], \"b\": NaN, \"c\": -Infinity, \"a\": 7} ");
  KC_CHECK_EQ(v.entries().size(), (size_t)3); KC_CHECK_EQ(v.entries()[0].first, std::string("a")); KC_CHECK_EQ(v.find("a")->as_int(), (int64_t)7); CHECK(std::isnan(v.find("b")->as_real())); CHECK(v.find("c")->as_real() < 0 && std::isinf(v.find("c")->as_real()));
  StatusVal w = py_json_loads("[true, false, null, \"x\\u00e9\\n\"]"); CHECK(w.items()[0].as_bool()); CHECK(w.items()[2].kind() == StatusVal::Kind::None); KC_CHECK_EQ(w.items()[3].as_str(), std::string("x\xc3\xa9\n"));
}
KC_TEST(p4msh_pyjson_malformed_text) {   // each is a KcError starting "json: "; the last token exceeds int64 (contract 4.18)
  for (const char* t : {"", "[1,", "{\"a\" 1}", "01", "1.", ".5", "+1", "[1] x", "tru", "\"\\q\"", "\"a\nb\"", "12345678901234567890"}) KC_CHECK_EQ(ms_what_of([&] { py_json_loads(t); }).rfind("json: ", 0), (size_t)0);
}
KC_TEST(p4msh_pyjson_dumps_separators_and_repr) {   // contract 4.18
  KC_CHECK_EQ(py_json_dumps(py_json_loads("{\"a\":1.5,\"b\":[1,2.0]}")), std::string("{\"a\": 1.5, \"b\": [1, 2.0]}")); KC_CHECK_EQ(py_json_dumps(StatusVal::real(0.1 + 0.2)), std::string("0.30000000000000004"));
  KC_CHECK_EQ(py_json_dumps(StatusVal::list()), std::string("[]")); KC_CHECK_EQ(py_json_dumps(StatusVal::dict()), std::string("{}"));
}
KC_TEST(p4msh_pyjson_dumps_ascii_nonfinite_order) {   // CPython json.encoder defaults
  KC_CHECK_EQ(py_json_dumps(StatusVal::str("x\xc3\xa9\"\n")), std::string("\"x\\u00e9\\\"\\n\""));
  KC_CHECK_EQ(py_json_dumps(StatusVal::real(INFINITY)), std::string("Infinity")); KC_CHECK_EQ(py_json_dumps(StatusVal::real(-INFINITY)), std::string("-Infinity"));
  StatusVal d = StatusVal::dict(); d.set("z", StatusVal::integer(1)); d.set("a", StatusVal::boolean(true)); d.set("m", StatusVal::none()); KC_CHECK_EQ(py_json_dumps(d), std::string("{\"z\": 1, \"a\": true, \"m\": null}"));
}
KC_TEST(p4msh_pyjson_nesting_cap_32) {   // Changes 158: 32 levels of '[' and '{' load and dump as before; the 33rd level of a text is a std::exception that is no CommandError and no shell (gcode_loop's bare except, as CPython's RecursionError takes it); the writer stops at 34 instead (kMaxNesting + 2: list_objects writes a parsed tree inside objects > object), so 33 and 34 levels dump and the 35th is that error
  const std::string l32 = std::string(32, '[') + std::string(32, ']'); KC_CHECK_EQ(py_json_dumps(py_json_loads(l32)), l32);
  std::string d32; for (int i = 0; i < 31; i++) d32 += "{\"a\": "; d32 += "{}"; for (int i = 0; i < 31; i++) d32 += "}"; KC_CHECK_EQ(py_json_dumps(py_json_loads(d32)), d32);
  for (const std::string& t : {std::string(33, '[') + std::string(33, ']'), "{\"a\": " + d32 + "}", "[" + d32 + "]", "[" + l32 + ", 1]"}) KC_CHECK_EQ(ms_error_class([&] { py_json_loads(t); }), std::string("other"));
  StatusVal v = StatusVal::list(); for (int i = 1; i < 32; i++) { StatusVal w = StatusVal::list(); w.push(std::move(v)); v = std::move(w); } KC_CHECK_EQ(py_json_dumps(v), l32);
  StatusVal v34 = v; for (int i = 0; i < 2; i++) { StatusVal w = StatusVal::list(); w.push(std::move(v34)); v34 = std::move(w); } KC_CHECK_EQ(py_json_dumps(v34), std::string(34, '[') + std::string(34, ']'));
  StatusVal v35 = StatusVal::list(); v35.push(v34); KC_CHECK_EQ(ms_error_class([&] { py_json_dumps(v35); }), std::string("other"));
  StatusVal d33 = StatusVal::dict(); d33.set("a", py_json_loads(d32)); KC_CHECK_EQ(py_json_dumps(d33), "{\"a\": " + d32 + "}");
  StatusVal d34 = StatusVal::list(); d34.push(d33); KC_CHECK_EQ(py_json_dumps(d34), "[{\"a\": " + d32 + "}]");
  StatusVal d35 = StatusVal::dict(); d35.set("a", d34); KC_CHECK_EQ(ms_error_class([&] { py_json_dumps(d35); }), std::string("other"));
}
