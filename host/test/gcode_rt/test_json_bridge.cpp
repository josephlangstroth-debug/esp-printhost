// SPDX-License-Identifier: GPL-3.0-only
// The JSON bridge of the test kit. The expected repr is CPython's repr of the same data.
#include "tests.h"

#include "json_bridge.h"

namespace gcrt {

void test_json_bridge_roundtrip() {
    using nlohmann::ordered_json;
    const ordered_json j = ordered_json::parse(
        R"({"a": 21.0, "b": 21, "c": [1, 2.5, "s", null, true], "d": {"z": 1, "a": 2}, "e": {"__tuple__": [0.0, 1.0, 1.0]}})");
    jinja::value v = json_to_value(j);
    CHECK(kj_repr(v) == "{'a': 21.0, 'b': 21, 'c': [1, 2.5, 's', None, True], 'd': {'z': 1, 'a': 2}, 'e': (0.0, 1.0, 1.0)}");
    ordered_json back = ::value_to_json(v);
    CHECK(back == j);
    CHECK(back.dump() == j.dump());                       // key order and the float 21.0 are kept byte for byte
    CHECK(back["a"].is_number_float());
    CHECK(back["b"].is_number_integer());
    CHECK(back["e"].is_object() && back["e"].contains("__tuple__"));
    // a tuple built by the engine is written tagged; other dict keys become their text
    auto d = jinja::mk_val<jinja::value_object>();
    d->insert(kj_int(1), kj_str("x"));
    d->insert(kj_str("k"), jinja::mk_val<jinja::value_tuple>(std::vector<jinja::value>{kj_int(1), kj_str("t")}));
    CHECK(::value_to_json(d).dump() == R"({"1":"x","k":{"__tuple__":[1,"t"]}})");
    // json.dumps maps a None key to "null", booleans to "true"/"false" and a float by repr (not the Python str of the key)
    auto e = jinja::mk_val<jinja::value_object>();
    e->insert(kj_none(), kj_str("n"));
    e->insert(kj_bool(true), kj_str("t"));
    e->insert(kj_bool(false), kj_str("f"));
    e->insert(kj_float(2.5), kj_str("x"));
    CHECK(::value_to_json(e).dump() == R"({"null":"n","true":"t","false":"f","2.5":"x"})");
    // a non-finite float is the tagged object in both directions (JSON has no token for it)
    ordered_json nf = ordered_json::parse(R"([{"__nonfinite__":"inf"},{"__nonfinite__":"-inf"},{"__nonfinite__":"nan"}])");
    jinja::value nv = json_to_value(nf);
    CHECK(kj_repr(nv) == "[inf, -inf, nan]");
    CHECK(::value_to_json(nv).dump() == nf.dump());
}

}  // namespace gcrt
