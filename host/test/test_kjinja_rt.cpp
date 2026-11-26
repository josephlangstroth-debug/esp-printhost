// SPDX-License-Identifier: GPL-3.0-only
// Tests for kjinja_rt: compile once / render many and the step and depth limits (engine addition 1).
#include <kjinja/kjinja_rt.h>

#include <limits>
#include <stdexcept>
#include <vector>
#include <string>

#include "check.h"

namespace {

std::string nested_ifs(int n) {
    std::string s;
    for (int i = 0; i < n; i++) s += "{% if true %}";
    s += "x";
    for (int i = 0; i < n; i++) s += "{% endif %}";
    return s;
}

const char* kLoop = "{% for i in range(100000) %}{i}{% endfor %}";

void compile_once_render_many() {
    auto t = KjTemplate::compile("t", "G1 X{x}");
    CHECK(t.name() == "t");
    CHECK(t.source() == "G1 X{x}");
    KjResult a = kj_render(t, kj_obj({{"x", kj_int(1)}}));
    KjResult b = kj_render(t, kj_obj({{"x", kj_int(2)}}));
    CHECK(a.ok && a.out == "G1 X1");
    CHECK(b.ok && b.out == "G1 X2");
    bool threw = false;
    std::string what;
    try {
        KjTemplate::compile("bad", "{% if %}");
    } catch (const std::runtime_error& e) {
        threw = true;
        what = e.what();
    }
    CHECK(threw);
    CHECK(!what.empty());
}

void limits_steps() {
    auto t = KjTemplate::compile("loop", kLoop);
    KjLimits lim;
    lim.max_steps = 1000;
    KjResult r = kj_render(t, kj_obj(), &lim);
    CHECK(!r.ok);
    CHECK(r.error.find(kKjStepLimitMsg) != std::string::npos);
    CHECK(lim.tripped == KjLimits::Steps);
    CHECK(lim.steps == 1001);
}

void limits_steps_deterministic() {
    auto t = KjTemplate::compile("loop", kLoop);
    KjLimits a, b;
    a.max_steps = 1000;
    b.max_steps = 1000;
    kj_render(t, kj_obj(), &a);
    kj_render(t, kj_obj(), &b);
    CHECK(a.steps == b.steps);
    CHECK(a.steps == 1001);
}

void limits_depth() {
    {
        auto t = KjTemplate::compile("deep", nested_ifs(100));
        KjLimits lim;
        lim.max_depth = 64;
        KjResult r = kj_render(t, kj_obj(), &lim);
        CHECK(!r.ok);
        CHECK(r.error.find(kKjDepthLimitMsg) != std::string::npos);
        CHECK(lim.tripped == KjLimits::Depth);
    }
    KjLimits l10, l20;
    KjResult r10 = kj_render(KjTemplate::compile("d10", nested_ifs(10)), kj_obj(), &l10);
    KjResult r20 = kj_render(KjTemplate::compile("d20", nested_ifs(20)), kj_obj(), &l20);
    CHECK(r10.ok && r10.out == "x");
    CHECK(r20.ok && r20.out == "x");
    CHECK(l20.max_depth_seen - l10.max_depth_seen == 10);
    CHECK(l10.depth == 0);
    CHECK(l20.depth == 0);
}

void limits_abort() {
    auto t = KjTemplate::compile("loop", kLoop);
    KjLimits lim;
    lim.should_abort = [] { return true; };
    KjResult r = kj_render(t, kj_obj(), &lim);
    CHECK(!r.ok);
    CHECK(r.error.find(kKjAbortMsg) != std::string::npos);
    CHECK(lim.tripped == KjLimits::Abort);
    CHECK(lim.steps < 600);
}

void limits_off_by_default_and_native_abort_still_flagged() {
    KjResult r = kj_render(KjTemplate::compile("loop", kLoop), kj_obj());
    CHECK(r.ok);
    CHECK(r.out.size() == 488890);
    auto g = kj_obj({{"boom", kj_func("boom", [](const jinja::func_args&) -> jinja::value {
                          throw std::runtime_error("boom");
                      })}});
    KjResult e = kj_render(KjTemplate::compile("b", "{boom()}"), g);
    CHECK(!e.ok);
    CHECK(e.error.find("boom") != std::string::npos);
}

jinja::value kj_tuple(const std::vector<jinja::value>& items) { return jinja::mk_val<jinja::value_tuple>(items); }

void repr_matches_python() {
    CHECK(kj_repr(kj_tuple({kj_int(1), kj_int(2)})) == "(1, 2)");
    CHECK(kj_repr(kj_tuple({kj_int(1)})) == "(1,)");
    CHECK(kj_repr(kj_arr({kj_int(1), kj_arr({kj_int(2), kj_tuple({kj_int(3)})})})) == "[1, [2, (3,)]]");
    CHECK(kj_repr(kj_obj({{"k", kj_arr({kj_int(1), kj_obj({{"z", kj_none()}})})}})) == "{'k': [1, {'z': None}]}");
    CHECK(kj_repr(kj_float(1.0)) == "1.0");
    CHECK(kj_repr(kj_str("a b")) == "'a b'");
    CHECK(kj_repr(kj_str("it's")) == "\"it's\"");
    CHECK(kj_repr(kj_str("say \"x\"")) == "'say \"x\"'");
    CHECK(kj_repr(kj_bool(true)) == "True");
    CHECK(kj_repr(kj_none()) == "None");
    {
        auto o = jinja::mk_val<jinja::value_object>();
        o->insert(kj_int(1), kj_str("a"));
        o->insert(kj_none(), kj_int(2));
        CHECK(kj_repr(o) == "{1: 'a', None: 2}");
    }
    CHECK(kj_repr(kj_float(1e16)) == "1e+16");
    CHECK(kj_repr(kj_float(1e-5)) == "1e-05");
    CHECK(kj_repr(kj_float(0.1 + 0.2)) == "0.30000000000000004");
    CHECK(kj_repr(kj_float(-0.0)) == "-0.0");
    CHECK(kj_repr(kj_float(std::numeric_limits<double>::infinity())) == "inf");
    CHECK(kj_repr(kj_str("tab\there")) == "'tab\\there'");
    CHECK(kj_repr(kj_obj()) == "{}");
    CHECK(kj_repr(kj_tuple({})) == "()");
    CHECK(kj_repr(kj_arr({})) == "[]");
    CHECK(kj_repr(kj_str("a\\b")) == "'a\\\\b'");
}

void deepcopy_independent() {
    auto inner = kj_arr({kj_int(2)});
    auto src = kj_obj({{"l", kj_arr({kj_int(1), inner})}, {"t", kj_tuple({kj_int(3)})}});
    jinja::value cp = kj_deepcopy(src);
    inner->push_back(kj_int(9));
    CHECK(kj_repr(cp) == "{'l': [1, [2]], 't': (3,)}");
    CHECK(kj_repr(src) == "{'l': [1, [2, 9]], 't': (3,)}");
}

void deepcopy_keeps_key_order_and_kinds() {
    auto o = jinja::mk_val<jinja::value_object>();
    o->insert(kj_str("z"), kj_int(1));
    o->insert(kj_int(1), kj_int(2));
    o->insert(kj_none(), kj_int(3));
    jinja::value cp = kj_deepcopy(o);
    CHECK(cp.get() != static_cast<jinja::value_t*>(o.get()));
    CHECK(kj_repr(cp) == "{'z': 1, 1: 2, None: 3}");
    CHECK(kj_repr(cp) == kj_repr(o));
    jinja::value five = kj_int(5);
    CHECK(kj_deepcopy(five).get() == five.get());
    jinja::value null;
    CHECK(!kj_deepcopy(null));
    auto t = kj_tuple({kj_arr({kj_int(1)})});
    jinja::value tc = kj_deepcopy(t);
    CHECK(tc->kind == jinja::value_kind::TUPLE);
    CHECK(tc->as_array()[0].get() != t->as_array()[0].get());
}

}  // namespace

void test_kjinja_rt() {
    compile_once_render_many();
    limits_steps();
    limits_steps_deterministic();
    limits_depth();
    limits_abort();
    limits_off_by_default_and_native_abort_still_flagged();
    repr_matches_python();
    deepcopy_independent();
    deepcopy_keeps_key_order_and_kinds();
}
